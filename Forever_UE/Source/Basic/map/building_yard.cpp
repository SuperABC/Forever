#include "building_yard.h"

#include "building_yard_paths.h"
#include "plant_style.h"
#include "room_furniture_catalog.h"

#include "common/utility.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>


using namespace std;

namespace {
	constexpr float kMeters = 10.f;      // 地图单位1=10米
	constexpr float kScale = 1.5f;       // 整体放大倍数，和家具一致
	constexpr float kWallGap = 0.35f;    // 摆件离墙(米)
	constexpr float kMinStrip = 1.3f;    // 窄于这个宽度的空地不摆(米)
	constexpr float kBlock = 6.f;        // 两边都宽过这个值的空地按一组一组的小景摆，否则沿长边摆一排
	constexpr int kMaxPieces = 70;       // 一栋最多摆这么多件

	struct Box {
		float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
		float W() const { return x1 - x0; }
		float H() const { return y1 - y0; }
		bool Hits(const Box& o) const { return x0 < o.x1 - 0.01f && o.x0 < x1 - 0.01f && y0 < o.y1 - 0.01f && o.y0 < y1 - 0.01f; }
	};

	const RoomFurnitureDims* Dims(const char* name) {
		for (const RoomFurnitureDims& dims : kRoomFurnitureCatalog) if (strcmp(dims.name, name) == 0) return &dims;
		return nullptr;
	}
	bool Chance(int percent) { return GetRandom(100) < percent; }
	float Between(float a, float b) { return a + (b - a) * GetRandom(1000) / 1000.f; }
	const char* Any(initializer_list<const char*> names) { return *(names.begin() + GetRandom(static_cast<int>(names.size()))); }

	// 全部按模板系(朝北)、楼体西北角为原点的真实米数算。yaw(度)：0=正面朝东(+x)，90=朝南(+y)，180=朝西，-90=朝北。
	class Planner {
	public:
		using Emit = function<void(const DecorationSpec&)>;
		using EmitTree = function<void(const PointParams&, float, const std::string&)>; // 种一棵树：地块朝北坐标

		// 园区：整块地减去keep。
		Planner(float width, float depth, const vector<yard::KeepOut>& keep, yard::Style style, float density, Emit emit, EmitTree emitTree)
			: emit(std::move(emit)), emitTree(std::move(emitTree)), style(style), density(density) {
			W = width * kMeters;
			D = depth * kMeters;
			area = { 0.f, 0.f, W, D };
			for (const yard::KeepOut& k : keep) paths.push_back({ k.x0 * kMeters, k.y0 * kMeters, k.x1 * kMeters, k.y1 * kMeters });
		}

		Planner(const BuildingMod& building, const Quad& quad, int direction, const YardTemplate& layout, yard::Style style, float density, float reach, Emit emit, EmitTree emitTree)
			: emit(std::move(emit)), emitTree(std::move(emitTree)), style(style), density(density) {
			// 楼体和地块换到模板系：朝东/西时开间沿quad的Y。
			const BuildingFootprintSpec& f = building.footprint;
			const float qx = quad.GetSizeX() * kMeters, qy = quad.GetSizeY() * kMeters;
			const float bx = f.sizeRatioX * qx, by = f.sizeRatioY * qy;
			const float west = f.centerRatioX * qx - bx * 0.5f, north = f.centerRatioY * qy - by * 0.5f;
			const float east = qx - west - bx, south = qy - north - by;
			const bool side = direction == FACE_WEST || direction == FACE_EAST;
			W = side ? by : bx;
			D = side ? bx : by;
			float gap[4] = {};                           // 模板系西、东、北、南四边的空隙
			switch (direction) {
			case FACE_WEST: gap[0] = south; gap[1] = north; gap[2] = west; gap[3] = east; break;
			case FACE_EAST: gap[0] = north; gap[1] = south; gap[2] = east; gap[3] = west; break;
			case FACE_SOUTH: gap[0] = east; gap[1] = west; gap[2] = south; gap[3] = north; break;
			default: gap[0] = west; gap[1] = east; gap[2] = north; gap[3] = south; break;
			}
			// 树接口的参考系是整块quad(原点在quad西北角)，而装饰摆件是楼体局部坐标。
			// 这两个偏移必须在reach裁剪gap之前记下来；用裁剪后的area当原点会把树整体平移。
			treeQuadWest = gap[0];
			treeQuadNorth = gap[2];
			for (float& g : gap) g = min(g, reach * kMeters);
			if (reach < 100.f) parcel = recycle = bikes = true;   // 田间小屋：不摆快递柜、垃圾站、车架
			area = { -gap[0], -gap[2], W + gap[1], D + gap[3] };
			// 已经摆好的东西(空调外机)：按中心留出两米见方。
			for (const DecorationSpec& spec : building.decorations) {
				const float x = X(spec.position[0], spec.position[1]), y = Y(spec.position[2], spec.position[3]);
				paths.push_back({ x - 1.f, y - 1.f, x + 1.f, y + 1.f });
			}
			for (int i = 0; i < layout.solidCount; i++) {
				const YardRect& r = layout.solid[i];
				solid.push_back({ X(r.x0, r.ox0), Y(r.y0, r.oy0), X(r.x1, r.ox1), Y(r.y1, r.oy1) });
			}
			for (int i = 0; i < layout.pathCount; i++) {
				const YardPath& p = layout.paths[i];
				const float ax = X(p.x0, p.ox0), ay = Y(p.y0, p.oy0), bx2 = X(p.x1, p.ox1), by2 = Y(p.y1, p.oy1), half = p.half * kMeters;
				// 斜的路切成小段，每段一个方块。
				const bool straight = fabsf(ax - bx2) < 0.1f || fabsf(ay - by2) < 0.1f;
				const int steps = straight ? 1 : static_cast<int>(hypotf(bx2 - ax, by2 - ay) / 2.f) + 1;
				for (int k = 0; k < steps; k++) {
					const float sx = ax + (bx2 - ax) * k / steps, sy = ay + (by2 - ay) * k / steps;
					const float ex = ax + (bx2 - ax) * (k + 1) / steps, ey = ay + (by2 - ay) * (k + 1) / steps;
					paths.push_back({ min(sx, ex) - half, min(sy, ey) - half, max(sx, ex) + half, max(sy, ey) + half });
				}
			}
		}

		void Run() {
			// 每次取剩下的最大一块空地来布置，直到剩下的都太窄或太小。
			vector<Box> taken;
			for (int round = 0; round < 24 && count < kMaxPieces; round++) {
				const Box box = LargestFree(taken);
				if (min(box.W(), box.H()) < kMinStrip || box.W() * box.H() < 5.f) break;
				taken.push_back(box);
				if (min(box.W(), box.H()) >= kBlock) Blocks(box);
				else Strip(box);
			}
		}

	private:
		float X(float ratio, float offset) const { return ratio * W + offset * kMeters; }
		float Y(float ratio, float offset) const { return ratio * D + offset * kMeters; }

		// 最大空矩形：把所有边当网格线，逐行向下扩。
		Box LargestFree(const vector<Box>& taken) const {
			vector<Box> walls;
			for (const Box& b : solid) walls.push_back({ b.x0 - kWallGap, b.y0 - kWallGap, b.x1 + kWallGap, b.y1 + kWallGap });
			walls.insert(walls.end(), paths.begin(), paths.end());
			walls.insert(walls.end(), taken.begin(), taken.end());
			const Box inner{ area.x0 + 0.1f, area.y0 + 0.1f, area.x1 - 0.1f, area.y1 - 0.1f };
			vector<float> xs = { inner.x0, inner.x1 }, ys = { inner.y0, inner.y1 };
			for (const Box& b : walls) {
				for (float v : { b.x0, b.x1 }) if (v > inner.x0 && v < inner.x1) xs.push_back(v);
				for (float v : { b.y0, b.y1 }) if (v > inner.y0 && v < inner.y1) ys.push_back(v);
			}
			auto tidy = [](vector<float>& v) {
				sort(v.begin(), v.end());
				v.erase(unique(v.begin(), v.end(), [](float a, float b) { return b - a < 0.02f; }), v.end());
			};
			tidy(xs);
			tidy(ys);
			const int nx = static_cast<int>(xs.size()) - 1, ny = static_cast<int>(ys.size()) - 1;
			if (nx <= 0 || ny <= 0) return {};
			vector<char> full(static_cast<size_t>(nx) * ny, 0);
			for (const Box& b : walls) {
				for (int j = 0; j < ny; j++) {
					const float y = (ys[j] + ys[j + 1]) * 0.5f;
					if (y <= b.y0 || y >= b.y1) continue;
					for (int i = 0; i < nx; i++) {
						const float x = (xs[i] + xs[i + 1]) * 0.5f;
						if (x > b.x0 && x < b.x1) full[j * nx + i] = 1;
					}
				}
			}
			Box best;
			float bestScore = 0.f;
			vector<char> open(nx);
			for (int top = 0; top < ny; top++) {
				fill(open.begin(), open.end(), 1);
				for (int bottom = top; bottom < ny; bottom++) {
					int start = -1;
					for (int i = 0; i <= nx; i++) {
						if (i < nx && full[bottom * nx + i]) open[i] = 0;
						if (i < nx && open[i]) { if (start < 0) start = i; continue; }
						if (start < 0) continue;
						const Box box{ xs[start], ys[top], xs[i], ys[bottom + 1] };
						start = -1;
						if (min(box.W(), box.H()) < kMinStrip) continue;
						const float score = box.W() * box.H();
						if (score > bestScore) { bestScore = score; best = box; }
					}
				}
			}
			return best;
		}

		// 摆一件，(x,y)=中心。和墙、通路、已经摆下的都不重叠才摆。
		bool Put(const char* name, float x, float y, float yaw, float scale = kScale) {
			const RoomFurnitureDims* dims = Dims(name);
			if (!dims || count >= kMaxPieces) return false;
			const float rad = yaw * 3.14159265f / 180.f, c = fabsf(cosf(rad)), s = fabsf(sinf(rad));
			const float hx = (dims->depth * c + dims->width * s) * 0.5f * scale, hy = (dims->depth * s + dims->width * c) * 0.5f * scale;
			const Box box{ x - hx, y - hy, x + hx, y + hy };
			if (box.x0 < area.x0 || box.y0 < area.y0 || box.x1 > area.x1 || box.y1 > area.y1) return false;
			for (const Box& b : solid) if (box.Hits(b)) return false;
			for (const Box& b : paths) if (box.Hits(b)) return false;
			for (const Box& b : placed) if (box.Hits(b)) return false;
			placed.push_back(box);
			count++;
			if (strncmp(name, "TreePit", 7) == 0) {
				// 树不摆静态模型，走种树接口：由植被系统合批、随风摆。整栋楼用同一种观赏树。树的坐标是地块朝北坐标(原点在地块西北角)。
				if (!tree) tree = plant_style::kSmallTrees[GetRandom(plant_style::kSmallTreeCount)];
				emitTree(PointParams{ 0.f, (x + treeQuadWest) / kMeters, 0.f, (y + treeQuadNorth) / kMeters }, 1.f, plant_style::Mesh(tree));
				return true;
			}
			DecorationSpec spec;
			spec.assetPath = std::string("/Game/Asset/Basic/Room/Mesh/") + name + "." + name;
			spec.position = PointParams{ 0.f, x / kMeters, 0.f, y / kMeters };
			spec.yaw = yaw;
			spec.scaleX = spec.scaleY = spec.scaleZ = scale;
			spec.outdoor = true;
			emit(spec);
			// 一栋最多一件的标记只在真的放成功后才置位；否则下一次还会把它当普通候选。
			if (strcmp(name, "ParcelLocker") == 0) parcel = true;
			else if (strcmp(name, "RecycleStation") == 0) recycle = true;
			else if (strcmp(name, "BikeRack") == 0) bikes = true;
			else if (strcmp(name, "SignTotem") == 0) sign = true;
			else if (strcmp(name, "Slide") == 0 || strncmp(name, "Fitness_", 8) == 0) play = true;
			else if (strcmp(name, "Flagpole") == 0) flag = true;
			return true;
		}

		// 某个方向一步之内是不是楼(靠墙的摆件背要朝它)。
		bool WallAt(float x, float y) const {
			for (const Box& b : solid) if (x > b.x0 - 0.6f && x < b.x1 + 0.6f && y > b.y0 - 0.6f && y < b.y1 + 0.6f) return true;
			return false;
		}

		// 窄条：沿长边一件接一件，中间留空。靠楼的那一侧是背面。
		void Strip(const Box& box) {
			const bool alongX = box.W() >= box.H();
			const float length = alongX ? box.W() : box.H(), breadth = alongX ? box.H() : box.W();
			const float cx = (box.x0 + box.x1) * 0.5f, cy = (box.y0 + box.y1) * 0.5f;
			// 正面朝外(背着楼)。两侧都不是楼就朝近的地块边。
			const bool backLow = alongX ? WallAt(cx, box.y0 - 0.4f) : WallAt(box.x0 - 0.4f, cy);
			const bool backHigh = alongX ? WallAt(cx, box.y1 + 0.4f) : WallAt(box.x1 + 0.4f, cy);
			const float yaw = alongX ? (backHigh && !backLow ? -90.f : 90.f) : (backHigh && !backLow ? 180.f : 0.f);
			const bool wall = backLow || backHigh;
			float at = Between(0.4f, 1.6f);
			const char* last = "";
			while (at < length - 0.8f && count < kMaxPieces) {
				const char* name = PickStrip(breadth, wall);
				if (strcmp(name, last) == 0) name = PickStrip(breadth, wall);
				const RoomFurnitureDims* dims = Dims(name);
				if (!dims) break;
				const float wide = dims->width * kScale, deep = dims->depth * kScale;
				if (deep > breadth || at + wide > length - 0.2f) { at += 1.5f; continue; }
				if (Between(0.f, 1.f) <= density) {
					// 靠着楼摆；两边都没有楼就居中。
					const float across = !wall ? breadth * 0.5f : backLow ? deep * 0.5f : breadth - deep * 0.5f;
					const float along = at + wide * 0.5f;
					Put(name, alongX ? box.x0 + along : box.x0 + across, alongX ? box.y0 + across : box.y0 + along, yaw);
					last = name;
				}
				at += wide + (Chance(35) ? 0.4f : Between(1.5f, 5.f));
			}
		}

		const char* PickStrip(float breadth, bool wall) {
			const bool trees = breadth >= 2.2f;
			switch (style) {
			case yard::Style::Garden:
				if (wall && !parcel && breadth >= 0.9f && Chance(30)) return "ParcelLocker";
				if (wall && !recycle && breadth >= 1.3f && Chance(30)) return "RecycleStation";
				if (wall && !bikes && breadth >= 2.8f && Chance(40)) return "BikeRack";
				if (trees && Chance(30)) return Any({ "TreePit_A", "TreePit_A", "TreePit_B" });
				return Any({ "PlanterLong", "Hedge", "Hedge", "BenchWood", "ShrubCluster", "YardLamp" });
			case yard::Style::Plaza:
				if (wall && !recycle && breadth >= 1.3f && Chance(20)) return "RecycleStation";
				if (!sign && Chance(25)) return "SignTotem";
				if (trees && Chance(35)) return "TreePit_A";
				return breadth >= 2.2f ? Any({ "PlanterLong", "BenchStone", "PlanterSquare", "BollardLight", "BenchWood" }) : Any({ "PlanterLong", "BenchStone", "BollardLight" });
			case yard::Style::Office:
				if (wall && !bikes && breadth >= 2.8f && Chance(40)) return "BikeRack";
				if (trees && Chance(30)) return "TreePit_A";
				return breadth >= 2.2f ? Any({ "Hedge", "PlanterSquare", "PlanterLong", "BenchStone", "BollardLight" }) : Any({ "Hedge", "PlanterLong", "BenchStone", "BollardLight" });
			default:
				if (wall && !bikes && breadth >= 2.8f && Chance(40)) return "BikeRack";
				if (wall && !recycle && breadth >= 1.3f && Chance(40)) return "RecycleStation";
				return Any({ "Dumpster", "DrumStack", "CableReel", "DrumStack", "Hedge" });
			}
		}

		// 宽敞的空地：分成一格一格(约9米)，每格一组小景，留几格空着。
		void Blocks(const Box& box) {
			const int nx = max(1, static_cast<int>(box.W() / 9.f)), ny = max(1, static_cast<int>(box.H() / 9.f));
			const float w = box.W() / nx, h = box.H() / ny;
			vector<int> order(static_cast<size_t>(nx) * ny);
			for (size_t i = 0; i < order.size(); i++) order[i] = static_cast<int>(i);
			for (size_t i = order.size(); i > 1; i--) swap(order[i - 1], order[GetRandom(static_cast<int>(i))]);
			for (size_t i = 0; i < order.size() && count < kMaxPieces; i++) {
				if (i > 0 && Between(0.f, 1.f) > density * 0.8f) continue;
				const int cx = order[i] % nx, cy = order[i] / nx;
				const Box cell{ box.x0 + cx * w, box.y0 + cy * h, box.x0 + (cx + 1) * w, box.y0 + (cy + 1) * h };
				Vignette(cell, i == 0);
			}
		}

		// 四面各一条长椅，围着中间的东西，脸朝中间。
		void BenchesAround(float x, float y, float radius, const char* bench) {
			Put(bench, x - radius, y, 0.f);
			Put(bench, x + radius, y, 180.f);
			Put(bench, x, y - radius, 90.f);
			Put(bench, x, y + radius, -90.f);
		}
		void Corners(const Box& cell, const char* name, float inset) {
			Put(name, cell.x0 + inset, cell.y0 + inset, 0.f);
			Put(name, cell.x1 - inset, cell.y1 - inset, 0.f);
			Put(name, cell.x1 - inset, cell.y0 + inset, 0.f);
			Put(name, cell.x0 + inset, cell.y1 - inset, 0.f);
		}

		void Vignette(const Box& cell, bool first) {
			const float x = (cell.x0 + cell.x1) * 0.5f, y = (cell.y0 + cell.y1) * 0.5f;
			const bool wide = cell.W() >= cell.H();
			const float half = min(cell.W(), cell.H()) * 0.5f;
			if (style == yard::Style::Industry) {
				switch (GetRandom(4)) {
				case 0: Put("ContainerSmall", x, y - 1.9f, wide ? 90.f : 0.f); Put("ContainerSmall", x, y + 2.6f, wide ? 90.f : 0.f); break;
				case 1: for (float dx : { -2.f, 0.f, 2.f }) Put("DrumStack", x + dx, y, 90.f * GetRandom(4)); break;
				case 2: Put("CableReel", x - 1.6f, y, 90.f); Put("CableReel", x + 1.6f, y + 0.4f, 90.f); break;
				default: Put("Dumpster", x - 1.8f, y, 90.f); Put("Dumpster", x + 1.8f, y, 90.f); break;
				}
				return;
			}
			// 每栋的第一格摆个主景。
			if (first && half >= 4.f) {
				const char* center = style == yard::Style::Garden ? Any({ "PlanterRound", "Gazebo", "BenchRound" })
					: style == yard::Style::Plaza ? Any({ "Fountain", "PlanterRound", "Sculpture_A" }) : Any({ "Sculpture_A", "Sculpture_B", "Fountain" });
				Put(center, x, y, 90.f * GetRandom(4));
				if (strcmp(center, "Gazebo") != 0) BenchesAround(x, y, min(half - 0.6f, 3.9f), style == yard::Style::Garden ? "BenchWood" : "BenchStone");
				if (half >= 4.4f) Corners(cell, style == yard::Style::Garden ? "YardLamp" : "PlanterSquare", 1.2f);
				return;
			}
			switch (style) {
			case yard::Style::Garden:
				switch (GetRandom(7)) {
				case 0: // 草坪和树
					Put("LawnPatch", x, y, wide ? 90.f : 0.f);
					Corners(cell, Any({ "ShrubCluster", "TreePit_A" }), 1.3f);
					break;
				case 1: Put("Pergola", x, y, wide ? 90.f : 0.f); Corners(cell, "PlanterSquare", 1.2f); break;
				case 2: Put("StoneTable", x, y, 0.f); Put("TreePit_B", cell.x0 + 1.3f, cell.y0 + 1.3f, 0.f); Put("YardLamp", cell.x1 - 0.8f, cell.y1 - 0.8f, 0.f); break;
				case 3: // 儿童和健身角，一栋一处
					if (!play) {
						Put("Slide", x - (wide ? 2.4f : 0.f), y - (wide ? 0.f : 2.8f), wide ? 0.f : 90.f);
						Put(Any({ "Fitness_A", "Fitness_B" }), x + (wide ? 2.4f : 0.f), y + (wide ? 0.f : 2.6f), wide ? 0.f : 90.f);
						break;
					}
					[[fallthrough]];
				case 4: Put("BenchRound", x, y, 0.f); Corners(cell, "ShrubCluster", 1.5f); break;
				case 5: Corners(cell, "TreePit_A", 1.4f); Put("BenchWood", x, y, wide ? 90.f : 0.f); break;
				default: Put("PlanterRound", x, y, 0.f); Put("BenchWood", x, y + min(half - 0.5f, 3.f), -90.f); Put("BenchWood", x, y - min(half - 0.5f, 3.f), 90.f); break;
				}
				break;
			case yard::Style::Plaza:
				switch (GetRandom(5)) {
				case 0: Corners(cell, "TreePit_A", 1.5f); Put("BenchStone", x, y, wide ? 90.f : 0.f); break;
				case 1: Put("BenchRound", x, y, 0.f); break;
				case 2: if (!flag) { Put("Flagpole", x, y, 90.f); Put("PlanterLong", x, y + 1.6f, 90.f); break; } [[fallthrough]];
				case 3: Put("PlanterRound", x, y, 0.f); Put("BenchStone", x - min(half, 3.f), y, 0.f); Put("BenchStone", x + min(half, 3.f), y, 180.f); break;
				default: for (float d : { -2.f, 2.f }) Put("PlanterLong", wide ? x + d * 1.1f : x, wide ? y : y + d * 1.1f, wide ? 90.f : 0.f); Put("YardLamp", cell.x0 + 0.8f, cell.y0 + 0.8f, 0.f); break;
				}
				break;
			default:
				switch (GetRandom(5)) {
				case 0: Put("StoneTable", x, y, 0.f); Put("TreePit_A", cell.x0 + 1.4f, cell.y0 + 1.4f, 0.f); Put("TreePit_A", cell.x1 - 1.4f, cell.y1 - 1.4f, 0.f); break;
				case 1: Put("BenchRound", x, y, 0.f); break;
				case 2: Put("LawnPatch", x, y, wide ? 90.f : 0.f); Corners(cell, "BollardLight", 1.f); break;
				case 3: for (float d : { -1.6f, 1.6f }) Put("Hedge", wide ? x + d : x, wide ? y : y + d, wide ? 90.f : 0.f); Put("BenchStone", wide ? x : x + 1.8f, wide ? y + 1.8f : y, wide ? 90.f : 0.f); break;
				default: Corners(cell, "PlanterSquare", 1.4f); Put("BenchStone", x, y, wide ? 90.f : 0.f); break;
				}
				break;
			}
		}

		const Emit emit;
		const EmitTree emitTree;
		const char* tree = nullptr;   // 这一栋(这个园区)用的观赏树
		const yard::Style style;
		const float density;
		float W = 0.f, D = 0.f;       // 楼体开间、进深(米)
		Box area;                     // 整个地块
		float treeQuadWest = 0.f, treeQuadNorth = 0.f; // 楼体局部原点到整块quad西北角的距离(模板系，米；受reach裁剪前的完整gap)
		vector<Box> solid, paths, placed;
		int count = 0;
		bool parcel = false, recycle = false, bikes = false, sign = false, play = false, flag = false; // 一栋最多一件的
	};
}

void yard::Decorate(BuildingMod& building, const Quad& quad, int direction, const string& groundTemplate, Style style, float density, float reach) {
	for (const YardTemplate& layout : kYardTemplates) {
		if (groundTemplate != layout.name) continue;
		Planner(building, quad, direction, layout, style, density, reach, [&building](const DecorationSpec& spec) { building.AddDecoration(spec); },
			[&building](const PointParams& at, float scale, const std::string& mesh) { building.AddTreeSingle(at, scale, mesh); }).Run();
		return;
	}
}

void yard::Decorate(ZoneMod& zone, float width, float depth, const vector<KeepOut>& keep, Style style, float density) {
	Planner(width, depth, keep, style, density, [&zone](DecorationSpec spec) {
		spec.z = 0.02f;   // 园区铺地的顶面比地块高20厘米(建筑的室外摆件由渲染层统一抬高)
		zone.AddDecoration(spec);
	}, [&zone](const PointParams& at, float scale, const std::string& mesh) { zone.AddTreeSingle(at, scale, mesh); }).Run();
}
