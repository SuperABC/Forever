#pragma once

// 别墅(building_residence_low)的家具布局器，只给building_residence_low.cpp用，设计见building_residence_low.md"家具"。
// 只依赖标准库+两张表(户型表building_residence_low_rooms.h、家具尺寸表room_furniture_catalog.h)，随机数由调用方传进来，
// 所以可以脱离游戏单独编译出图检查(见building_residence_low.md)。

#include "building_residence_low_rooms.h"
#include "room_furniture_catalog.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

// 调参(米，都是"缩小后的空间"里的长度：房间先按1/VILLA_FURNITURE_SCALE缩小，用原尺寸的家具和间距布局，结果再整体放大，
// 和room_flat.cpp的ROOM_FURNITURE_SCALE是同一个做法、同一个倍数，别墅和公寓里的家具一样大)：
#define VILLA_FURNITURE_SCALE 1.5f
#define VILLA_WALL_MARGIN 0.08f      // 家具离墙(墙体本身有厚度，贴太紧家具背面会嵌进墙里)
#define VILLA_DOOR_DEPTH 1.3f        // 门前留空深度
#define VILLA_DOOR_SIDE 0.35f        // 门洞两侧各多留
#define VILLA_WINDOW_DEPTH 0.6f      // 窗前留空深度(任何落地家具和吊柜都不进，地毯除外)
#define VILLA_WINDOW_SIDE 0.2f       // 窗洞两侧各多留
#define VILLA_PATH_HALF 0.45f        // 每扇门到房间中心的直线(市民的导航线)两侧各留这么宽
#define VILLA_CENTER_RATIO 0.2f      // 房间中心留空的半边长=短边*该比例，夹在下面两个值之间(市民站在房间中心)
#define VILLA_CENTER_MIN 0.3f
#define VILLA_CENTER_MAX 0.7f
#define VILLA_TIGHT_SIDE 2.4f        // 短边小于这个值的房间算"很窄的小间"，不留中心和导航线，门前留空也减半
#define VILLA_WALL_CABINET_Z 1.4f    // 吊柜离地
#define VILLA_FILL_SPACING 3.5f      // 楼体拉大后房间很大：按用途摆完之后，再沿墙补一些柜子/绿植，补到平均每这么长的墙有一件为止

namespace villa_furnish {
	// 布局结果里的一件：x/y是房间局部(原点在房间西北角，x向东、y向南，模板原样=face 2)，米，已经放大回真实尺寸；
	// yaw度，模板系里家具正面(+X)的朝向：0东、90南、180西、270北。
	struct Piece {
		std::string name; // 家具名(room_furniture_catalog.h里的name)
		float x = 0.f, y = 0.f, z = 0.f;
		float yaw = 0.f;
		float scale = 1.f;
	};

	typedef int (*RandomFn)(int); // 返回[0, n)

	class Planner {
	public:
		// width/depth：房间真实尺寸(米，x向/y向)。
		Planner(float width, float depth, RandomFn random)
			: W(width / VILLA_FURNITURE_SCALE), D(depth / VILLA_FURNITURE_SCALE), rnd(random) {
			// 很窄的小间(衣帽间、小卫生间)：再留中心和导航线就什么都放不下了，只保留门前的空当。这种小间不是谁的家，
			// 市民不会走进来，只有玩家自己进。
			tight = std::min(W, D) < VILLA_TIGHT_SIDE;
			float half = std::min(std::max(std::min(W, D) * VILLA_CENTER_RATIO, VILLA_CENTER_MIN), VILLA_CENTER_MAX);
			if (!tight) center = { W * 0.5f - half, D * 0.5f - half, W * 0.5f + half, D * 0.5f + half };
		}
		// 门/窗洞：wall=FACE_*(0西1东2北3南)，a0<a1是沿墙的真实位置(米，从西到东/从北到南)。
		void AddDoor(int wall, float a0, float a1) { AddOpening(wall, a0, a1, true); }
		void AddWindow(int wall, float a0, float a1) { AddOpening(wall, a0, a1, false); }

		void Run(VillaRoomKind kind) {
			if (W < 1.1f || D < 1.1f) return; // 太小不装
			switch (kind) {
			case VILLA_ROOM_LIVING: Living(); break;
			case VILLA_ROOM_DINING: DiningRoom(); break;
			case VILLA_ROOM_KITCHEN: Kitchen(false); break;
			case VILLA_ROOM_KITCHEN_DINING: Kitchen(true); break;
			case VILLA_ROOM_STUDY: Study(); break;
			case VILLA_ROOM_MASTER: Bedroom(true); break;
			case VILLA_ROOM_BEDROOM: Bedroom(false); break;
			case VILLA_ROOM_BATH: Bath(false); break;
			case VILLA_ROOM_MASTER_BATH: Bath(true); break;
			case VILLA_ROOM_STORAGE: Storage(); break;
			case VILLA_ROOM_FAMILY: Family(); break;
			case VILLA_ROOM_TEA: Tea(); break;
			case VILLA_ROOM_LAUNDRY: Laundry(); break;
			case VILLA_ROOM_CLOSET: Closet(); break;
			case VILLA_ROOM_STUDIO: Studio(); break;
			case VILLA_ROOM_VIEW: View(); break;
			case VILLA_ROOM_MUDROOM: Mudroom(); break;
			default: return; // 车库：整间是一个车位，不摆
			}
			Fill(kind);
			Decor(kind);
		}

		// 天花板中间一盏吸顶灯，长边超过短边2倍的房间两盏(和公共房间的furnish::Planner::HangLamps同一个规则，别墅没有上千平米的房间)。
		// ceiling=地板面到天花板底面的真实高度(米)。中间有高柜子就往旁边挪，找不到就不挂。
		void HangLamps(float ceiling) {
			const RoomFurnitureDims* lamp = Dims("Lamp_Home");
			if (!lamp) return;
			const bool two = std::max(W, D) > 2.f * std::min(W, D);
			const int nx = two && W >= D ? 2 : 1, ny = two && W < D ? 2 : 1;
			const float reach = std::sqrt(W * W / (nx * nx) + D * D / (ny * ny)) * 0.5f * VILLA_FURNITURE_SCALE;
			const float scale = std::min(2.f, std::max(1.f, reach / 12.f));
			const float z = ceiling / VILLA_FURNITURE_SCALE - lamp->height * scale, half = lamp->width * 0.5f * scale;
			const size_t furniture = out.size();
			auto clear = [&](float x, float y) {
				const Box box{ x - half, y - half, x + half, y + half };
				for (size_t k = 0; k < furniture; k++) {
					const RoomFurnitureDims* other = Dims(out[k].name);
					if (!other || out[k].z + other->height < z) continue;
					const float far = std::max(other->width, other->depth) * 0.5f;
					if (box.Overlaps({ out[k].x - far, out[k].y - far, out[k].x + far, out[k].y + far })) return false;
				}
				return true;
			};
			for (int i = 0; i < nx; i++) {
				for (int j = 0; j < ny; j++) {
					const float cx = W * (i + 0.5f) / nx, cy = D * (j + 0.5f) / ny;
					for (float shift : { 0.f, 0.1f, -0.1f, 0.2f, -0.2f }) {
						const float x = cx + (W >= D ? shift * W / nx : 0.f), y = cy + (W < D ? shift * D / ny : 0.f);
						if (!clear(x, y)) continue;
						Piece piece;
						piece.name = "Lamp_Home"; piece.x = x; piece.y = y; piece.z = z; piece.scale = scale;
						out.push_back(piece);
						break;
					}
				}
			}
		}

		// 放大回真实尺寸的结果。
		std::vector<Piece> Result() const {
			std::vector<Piece> result = out;
			const float S = VILLA_FURNITURE_SCALE;
			for (Piece& piece : result) { piece.x *= S; piece.y *= S; piece.z *= S; piece.scale *= S; }
			return result;
		}

	private:
		enum { WEST = 0, EAST = 1, NORTH = 2, SOUTH = 3 };
		enum { OVERHEAD = 1, FLAT = 2 };
		struct Box {
			float x0, y0, x1, y1;
			bool Overlaps(const Box& o, float eps = 0.005f) const { return x0 < o.x1 - eps && o.x0 < x1 - eps && y0 < o.y1 - eps && o.y0 < y1 - eps; }
		};
		struct Opening { int wall; float a0, a1; };
		struct Mark { size_t occupied, overhead, flats, out; };

		float W, D;
		bool tight = false;
		RandomFn rnd;
		Box center{ 0.f, 0.f, 0.f, 0.f };
		std::vector<Opening> doors, windows;
		std::vector<Box> doorZones, windowZones;
		std::vector<Box> paths; // 门中点->房间中心的线段，存成(x0,y0)-(x1,y1)两个端点
		std::vector<Box> occupied, overhead, flats;
		std::vector<Piece> out;

		// ---- 基础 ----
		bool Chance(int percent) { return rnd(100) < percent; }
		float Rand(float a, float b) { return a + (b - a) * rnd(1000) / 999.f; }
		std::string Variant(const char* base, int count) { return std::string(base) + "_" + std::string(1, static_cast<char>('A' + rnd(count))); }
		static const RoomFurnitureDims* Dims(const std::string& name) {
			for (const RoomFurnitureDims& dims : kRoomFurnitureCatalog) if (name == dims.name) return &dims;
			return nullptr;
		}
		static float WidthOf(const std::string& name) { const RoomFurnitureDims* d = Dims(name); return d ? d->width : 0.f; }
		static float DepthOf(const std::string& name) { const RoomFurnitureDims* d = Dims(name); return d ? d->depth : 0.f; }
		float Area() const { return W * D; }
		float WallLength(int wall) const { return wall <= EAST ? D : W; }
		float WallDepth(int wall) const { return wall <= EAST ? W : D; } // 垂直于这面墙的房间深度
		static int Opposite(int wall) { return wall ^ 1; }
		// 背靠wall墙的家具正面朝向(度)。
		static float FacingYaw(int wall) { static const float kYaw[4] = { 0.f, 180.f, 90.f, 270.f }; return kYaw[wall]; }
		// 离wall墙dist、沿墙along处的点。
		void FrontPoint(int wall, float along, float dist, float& x, float& y) const {
			switch (wall) {
			case WEST: x = dist; y = along; break;
			case EAST: x = W - dist; y = along; break;
			case NORTH: x = along; y = dist; break;
			default: x = along; y = D - dist; break;
			}
		}
		Mark Save() const { return { occupied.size(), overhead.size(), flats.size(), out.size() }; }
		void Rollback(const Mark& mark) { occupied.resize(mark.occupied); overhead.resize(mark.overhead); flats.resize(mark.flats); out.resize(mark.out); }

		void AddOpening(int wall, float a0, float a1, bool door) {
			const float S = VILLA_FURNITURE_SCALE;
			a0 /= S; a1 /= S;
			if (a1 < a0) std::swap(a0, a1);
			(door ? doors : windows).push_back({ wall, a0, a1 });
			const float side = door ? VILLA_DOOR_SIDE : VILLA_WINDOW_SIDE, depth = door ? VILLA_DOOR_DEPTH * (tight ? 0.5f : 1.f) : VILLA_WINDOW_DEPTH;
			Box zone;
			switch (wall) {
			case WEST: zone = { 0.f, a0 - side, depth, a1 + side }; break;
			case EAST: zone = { W - depth, a0 - side, W, a1 + side }; break;
			case NORTH: zone = { a0 - side, 0.f, a1 + side, depth }; break;
			default: zone = { a0 - side, D - depth, a1 + side, D }; break;
			}
			(door ? doorZones : windowZones).push_back(zone);
			if (door && !tight) {
				float x, y;
				FrontPoint(wall, (a0 + a1) * 0.5f, 0.f, x, y);
				paths.push_back({ x, y, W * 0.5f, D * 0.5f });
			}
		}

		// 线段(seg的两个端点)有没有碰到box向外扩r之后的矩形。
		static bool SegmentHits(const Box& seg, const Box& box, float r) {
			float t0 = 0.f, t1 = 1.f;
			const float p[2] = { seg.x0, seg.y0 }, d[2] = { seg.x1 - seg.x0, seg.y1 - seg.y0 };
			const float lo[2] = { box.x0 - r, box.y0 - r }, hi[2] = { box.x1 + r, box.y1 + r };
			for (int i = 0; i < 2; i++) {
				if (std::fabs(d[i]) < 1e-6f) { if (p[i] < lo[i] || p[i] > hi[i]) return false; continue; }
				float a = (lo[i] - p[i]) / d[i], b = (hi[i] - p[i]) / d[i];
				if (a > b) std::swap(a, b);
				t0 = std::max(t0, a); t1 = std::min(t1, b);
				if (t0 > t1) return false;
			}
			return true;
		}

		// 在(cx,cy)放一件(yaw只会是0/90/180/270)：要整件落在房间里、不压别的家具/门前/窗前/导航线/房间中心。
		bool TryPlace(const std::string& name, float cx, float cy, float yaw, int flags = 0, float z = 0.f, float scale = 1.f) {
			const RoomFurnitureDims* dims = Dims(name);
			if (!dims) return false;
			const bool sideways = std::fabs(yaw - 90.f) < 1.f || std::fabs(yaw - 270.f) < 1.f; // 朝南/北：家具的宽边沿x
			const float ex = (sideways ? dims->width : dims->depth) * scale, ey = (sideways ? dims->depth : dims->width) * scale;
			const Box box{ cx - ex * 0.5f, cy - ey * 0.5f, cx + ex * 0.5f, cy + ey * 0.5f };
			const float m = VILLA_WALL_MARGIN - 0.01f;
			if (box.x0 < m || box.y0 < m || box.x1 > W - m || box.y1 > D - m) return false;
			if (flags & FLAT) {
				// 地毯：只要在房间里就行(压在门前、路线上都不挡人)，但地毯之间不能叠(两张薄片叠在一起会闪)。
				for (const Box& other : flats) if (box.Overlaps(other)) return false;
				flats.push_back(box);
			} else if (flags & OVERHEAD) {
				for (const Box& zone : doorZones) if (box.Overlaps(zone)) return false; // 不悬在门洞上方
				for (const Box& zone : windowZones) if (box.Overlaps(zone)) return false;
				for (const Box& other : overhead) if (box.Overlaps(other)) return false;
				overhead.push_back(box);
			} else {
				for (const Box& other : occupied) if (box.Overlaps(other)) return false;
				for (const Box& zone : doorZones) if (box.Overlaps(zone)) return false;
				for (const Box& zone : windowZones) if (box.Overlaps(zone)) return false;
				if (center.x1 > center.x0 && box.Overlaps(center)) return false;
				for (const Box& path : paths) if (SegmentHits(path, box, VILLA_PATH_HALF)) return false;
				occupied.push_back(box);
			}
			Piece piece;
			piece.name = name; piece.x = cx; piece.y = cy; piece.z = z; piece.yaw = yaw; piece.scale = scale;
			out.push_back(piece);
			return true;
		}

		// 背靠wall墙、沿墙中心=along放一件；off=离墙再多退的距离。
		bool Against(int wall, const std::string& name, float along, float off = 0.f, int flags = 0, float z = 0.f) {
			const float depth = DepthOf(name);
			if (depth <= 0.f) return false;
			float x, y;
			FrontPoint(wall, along, VILLA_WALL_MARGIN + off + depth * 0.5f, x, y);
			return TryPlace(name, x, y, FacingYaw(wall), flags, z);
		}

		// 四面墙按"适合放大件"排序：没被门窗占掉的长度越长越靠前，带一点随机。
		std::vector<int> Walls() {
			std::vector<std::pair<float, int>> scored;
			for (int wall = 0; wall < 4; wall++) {
				float free = WallLength(wall);
				for (const Opening& o : doors) if (o.wall == wall) free -= (o.a1 - o.a0) + 2.f * VILLA_DOOR_SIDE;
				for (const Opening& o : windows) if (o.wall == wall) free -= (o.a1 - o.a0) + 2.f * VILLA_WINDOW_SIDE;
				scored.push_back({ free + Rand(0.f, 1.2f), wall });
			}
			std::sort(scored.begin(), scored.end(), [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; });
			std::vector<int> walls;
			for (const auto& item : scored) walls.push_back(item.second);
			return walls;
		}

		// 沿墙可以试的位置：正中，然后把墙均分成若干点、打乱。
		std::vector<float> Alongs(int wall, float halfWidth, bool centerFirst = true) {
			const float L = WallLength(wall), lo = halfWidth + 0.08f, hi = L - halfWidth - 0.08f;
			std::vector<float> alongs;
			if (hi < lo) return alongs;
			const int n = std::max(3, std::min(14, static_cast<int>((hi - lo) / 0.5f)));
			for (int i = 0; i <= n; i++) alongs.push_back(lo + (hi - lo) * i / n);
			for (int i = n; i > 0; i--) std::swap(alongs[i], alongs[rnd(i + 1)]);
			if (centerFirst) alongs.insert(alongs.begin(), (lo + hi) * 0.5f);
			return alongs;
		}

		// 在walls(按顺序)的各个位置上试着把name靠墙放下；extra=沿墙两侧各多留(给床头柜这类)。
		bool WallPlace(const std::string& name, const std::vector<int>& walls, int& outWall, float& outAlong, float extra = 0.f, bool centerFirst = true) {
			const float w = WidthOf(name);
			if (w <= 0.f) return false;
			for (int wall : walls) {
				if (WallDepth(wall) < DepthOf(name) + 0.6f) continue;
				for (float along : Alongs(wall, w * 0.5f + extra, centerFirst)) {
					if (Against(wall, name, along)) { outWall = wall; outAlong = along; return true; }
				}
			}
			return false;
		}
		bool WallPlace(const std::string& name) { int wall; float along; return WallPlace(name, Walls(), wall, along, 0.f, false); }
		// 放count件(款式每件随机)，返回放下了几件。
		int WallPlaceMany(const char* base, int variants, int count) {
			int placed = 0;
			for (int i = 0; i < count; i++) placed += WallPlace(Variant(base, variants)) ? 1 : 0;
			return placed;
		}

		// 沿wall墙从一端起依次摆一排(被门窗挡住就往后挪)，返回放下的件数；cabinets=台面/灶台上方挂吊柜。
		int Row(int wall, const std::vector<std::string>& names, bool fromEnd, bool cabinets = false, float gap = 0.f) {
			const float L = WallLength(wall);
			float pos = 0.1f;
			int placed = 0;
			for (const std::string& name : names) {
				const float w = WidthOf(name);
				if (w <= 0.f) continue;
				for (float p = pos; p + w <= L - 0.1f; p += 0.15f) {
					const float along = fromEnd ? L - p - w * 0.5f : p + w * 0.5f;
					if (!Against(wall, name, along)) continue;
					pos = p + w + gap;
					placed++;
					if (cabinets && (name.find("Counter") != std::string::npos || name.find("Stove") != std::string::npos)) {
						const std::string cabinet = Variant("WallCabinet", 2);
						for (float shift : { 0.f, -0.25f, 0.25f, -0.5f, 0.5f })
							if (Against(wall, cabinet, along + shift, 0.f, OVERHEAD, VILLA_WALL_CABINET_Z)) break;
					}
					break;
				}
			}
			return placed;
		}

		// 墙角放一件小东西(绿植/落地灯)。
		bool Corner(const std::string& name) {
			const float half = WidthOf(name) * 0.5f + VILLA_WALL_MARGIN + 0.06f;
			if (half <= 0.f) return false;
			int order[4] = { 0, 1, 2, 3 };
			for (int i = 3; i > 0; i--) std::swap(order[i], order[rnd(i + 1)]);
			for (int k = 0; k < 4; k++) {
				const float x = (order[k] & 1) ? W - half : half, y = (order[k] & 2) ? D - half : half;
				if (TryPlace(name, x, y, 90.f)) return true;
			}
			return false;
		}
		void Plants(int count) { for (int i = 0; i < count; i++) Corner(Variant("Plant", 2)); }

		// ---- 组合 ----
		// 一组沙发：sofa背靠wall墙(off=离墙距离，>0就是摆在房间中间)，前面茶几+地毯，两侧各一把扶手椅相对。
		// 沙发放不下返回false(什么都不留)。
		bool SofaSet(int wall, float along, float off, const std::string& sofa, int armchairs) {
			const Mark mark = Save();
			if (!Against(wall, sofa, along, off)) { Rollback(mark); return false; }
			const float sofaFront = VILLA_WALL_MARGIN + off + DepthOf(sofa);
			const std::string table = Variant("CoffeeTable", 2);
			const float tableDist = sofaFront + 0.4f + DepthOf(table) * 0.5f;
			float x, y;
			FrontPoint(wall, along, tableDist, x, y);
			const bool hasTable = TryPlace(table, x, y, FacingYaw(wall));
			FrontPoint(wall, along, sofaFront + 0.9f, x, y);
			TryPlace(Variant("Rug", 4), x, y, FacingYaw(wall), FLAT, 0.f, Rand(1.1f, 1.4f));
			if (hasTable) {
				// 扶手椅在茶几两头，面朝茶几：沿墙坐标小的那把朝"沿墙正方向"，大的那把朝反方向。
				const std::string chair = Variant("Armchair", 2);
				const float side = WidthOf(table) * 0.5f + 0.45f + DepthOf(chair) * 0.5f;
				const float yawPlus = wall <= EAST ? 90.f : 0.f, yawMinus = wall <= EAST ? 270.f : 180.f;
				int order[2] = { -1, 1 };
				if (rnd(2)) std::swap(order[0], order[1]);
				for (int i = 0; i < armchairs && i < 2; i++) {
					FrontPoint(wall, along + order[i] * side, tableDist, x, y);
					TryPlace(chair, x, y, order[i] < 0 ? yawPlus : yawMinus);
				}
			}
			return true;
		}

		// 电视墙+沙发：电视柜靠墙，沙发在它正对面——房间够深就摆在离电视VIEW米的地方(房间中间)，否则靠对面墙。
		bool TvGroup(int armchairs) {
			const std::string tv = Variant("TvStand", 2);
			const float tvWidth = WidthOf(tv), tvDepth = DepthOf(tv);
			for (int wall : Walls()) {
				const float depth = WallDepth(wall);
				const std::string sofa = WallLength(wall) >= 3.2f ? Variant("Sofa3", 3) : Variant("Sofa2", 2);
				const float need = tvDepth + 1.6f + DepthOf(sofa) + 2.f * VILLA_WALL_MARGIN;
				if (depth < need) continue;
				const float view = 3.2f; // 电视到沙发前沿
				const float floatOff = depth - 2.f * VILLA_WALL_MARGIN - tvDepth - view - DepthOf(sofa); // 沙发背后离对面墙多远
				// 沙发要摆在房间中间时，沿墙先试1/4、3/4处(避开房间中心和导航线)，再试别的；靠墙摆就先试正中。
				const float L = WallLength(wall);
				const bool floating = floatOff >= 1.0f;
				std::vector<float> alongs = Alongs(wall, std::max(tvWidth, WidthOf(sofa)) * 0.5f + 0.1f, !floating);
				if (floating) std::stable_sort(alongs.begin(), alongs.end(), [L](float a, float b) {
					return std::fabs(std::fabs(a / L - 0.5f) - 0.25f) < std::fabs(std::fabs(b / L - 0.5f) - 0.25f);
				});
				for (float along : alongs) {
					const Mark mark = Save();
					if (!Against(wall, tv, along)) continue;
					// 沙发背后要么贴墙，要么至少留出一条过道(1m)，不留半截缝。
					if (floatOff >= 1.0f && SofaSet(Opposite(wall), along, floatOff, sofa, armchairs)) return true;
					if (floatOff < 2.5f && SofaSet(Opposite(wall), along, 0.f, sofa, armchairs)) return true;
					Rollback(mark);
				}
			}
			return false;
		}

		// 不带电视的一组沙发，靠墙。
		bool LoungeGroup(const std::string& sofa, int armchairs) {
			for (int wall : Walls()) {
				if (WallDepth(wall) < DepthOf(sofa) + 1.5f) continue;
				for (float along : Alongs(wall, WidthOf(sofa) * 0.5f + 0.1f)) if (SofaSet(wall, along, 0.f, sofa, armchairs)) return true;
			}
			return false;
		}

		// 餐桌：长边平行于一面墙、离墙留出一圈椅子的位置，两侧摆椅子；tables=首尾相接的桌子数(长桌)。
		bool DiningSet(int tables) {
			const std::string table = Variant("DiningTable", 2), chair = Variant("DiningChair", 2);
			const RoomFurnitureDims* td = Dims(table);
			const RoomFurnitureDims* cd = Dims(chair);
			if (!td || !cd) return false;
			const float gap = 0.75f; // 墙到桌边(椅子+人)
			for (; tables >= 1; tables--) {
				const float length = td->width * tables;
				for (int wall : Walls()) {
					if (WallDepth(wall) < gap * 2.f + td->depth + 0.2f) continue;
					const float dist = VILLA_WALL_MARGIN + gap + td->depth * 0.5f;
					for (float along : Alongs(wall, length * 0.5f + 0.3f)) {
						const Mark mark = Save();
						bool ok = true;
						float x, y;
						for (int i = 0; i < tables && ok; i++) {
							FrontPoint(wall, along + (i - (tables - 1) * 0.5f) * td->width, dist, x, y);
							ok = TryPlace(table, x, y, FacingYaw(wall)); // 桌子的长边(网格的宽)沿墙
						}
						if (!ok) { Rollback(mark); continue; }
						// 椅子：每张桌子每侧 2~3 把，靠墙一侧面朝房内，另一侧面朝墙。
						const int perTable = td->width >= 1.7f ? 3 : 2, n = perTable * tables;
						for (int sideIndex = 0; sideIndex < 2; sideIndex++) {
							const float chairDist = sideIndex == 0 ? dist - td->depth * 0.5f - 0.28f : dist + td->depth * 0.5f + 0.28f;
							const float yaw = FacingYaw(sideIndex == 0 ? wall : Opposite(wall));
							for (int i = 0; i < n; i++) {
								FrontPoint(wall, along + (i - (n - 1) * 0.5f) * (length / n), chairDist, x, y);
								TryPlace(chair, x, y, yaw);
							}
						}
						return true;
					}
				}
			}
			return false;
		}

		// 书桌+椅子(椅子在桌前，面朝桌子)。
		bool DeskSet() {
			const std::string desk = Variant("Desk", 2);
			int wall; float along;
			if (!WallPlace(desk, Walls(), wall, along, 0.f, false)) return false;
			float x, y;
			FrontPoint(wall, along, VILLA_WALL_MARGIN + DepthOf(desk) + 0.3f, x, y);
			TryPlace(Variant("Chair", 2), x, y, FacingYaw(Opposite(wall)));
			return true;
		}

		// 把items依次沿各面墙排开(一面墙排不下的换下一面)。
		void RowAround(std::vector<std::string> items, float gap) {
			for (int wall : Walls()) {
				if (items.empty()) break;
				std::vector<std::string> left;
				const bool fromEnd = rnd(2) == 1;
				for (const std::string& name : items) if (Row(wall, { name }, fromEnd, false, gap) == 0) left.push_back(name);
				items = left;
			}
		}

		// 大房间沿墙补件：按用途从一个小池子里随机挑，补到落地家具数达到 周长/VILLA_FILL_SPACING 为止。
		void Fill(VillaRoomKind kind) {
			static const char* const kLounge[] = { "Bookshelf", "Dresser", "Armchair", "Plant", "Bookshelf", "Sofa2" };
			static const char* const kDining[] = { "Dresser", "Bookshelf", "Plant" };
			static const char* const kBedroom[] = { "Wardrobe", "Dresser", "Bookshelf", "Armchair", "Plant" };
			static const char* const kWork[] = { "Bookshelf", "Bookshelf", "Dresser", "Armchair", "Plant" };
			static const char* const kKitchen[] = { "Counter", "Dresser", "Plant" };
			static const char* const kStore[] = { "Bookshelf", "Wardrobe", "Dresser" };
			static const char* const kBath[] = { "Plant", "Dresser" };
			const char* const* pool = kLounge; int poolSize = 6;
			switch (kind) {
			case VILLA_ROOM_DINING: pool = kDining; poolSize = 3; break;
			case VILLA_ROOM_MASTER: case VILLA_ROOM_BEDROOM: pool = kBedroom; poolSize = 5; break;
			case VILLA_ROOM_STUDY: case VILLA_ROOM_STUDIO: pool = kWork; poolSize = 5; break;
			case VILLA_ROOM_KITCHEN: case VILLA_ROOM_KITCHEN_DINING: case VILLA_ROOM_LAUNDRY: pool = kKitchen; poolSize = 3; break;
			case VILLA_ROOM_STORAGE: case VILLA_ROOM_CLOSET: case VILLA_ROOM_MUDROOM: pool = kStore; poolSize = 3; break;
			case VILLA_ROOM_BATH: case VILLA_ROOM_MASTER_BATH: pool = kBath; poolSize = 2; break;
			default: break;
			}
			const int target = static_cast<int>(2.f * (W + D) / VILLA_FILL_SPACING);
			for (int tries = 0; tries < 12 && static_cast<int>(occupied.size()) < target; tries++) {
				const std::string base = pool[rnd(poolSize)];
				const int variants = base == "Wardrobe" ? 3 : 2;
				WallPlace(Variant(base.c_str(), variants));
			}
		}

		// 墙上的东西：空调挂机、挂画、窗帘。不占地，只要不盖住门窗、不和别的挂件重叠、背后没有比它高的家具。
		bool HangOnWall(int wall, const std::string& name, float along, float z, bool curtain = false) {
			const RoomFurnitureDims* dims = Dims(name);
			if (!dims) return false;
			float x, y;
			FrontPoint(wall, along, 0.055f + dims->depth * 0.5f, x, y);
			const bool sideways = wall == NORTH || wall == SOUTH;
			const float ex = (sideways ? dims->width : dims->depth) * 0.5f, ey = (sideways ? dims->depth : dims->width) * 0.5f;
			const Box box{ x - ex, y - ey, x + ex, y + ey };
			if (box.x0 < 0.02f || box.y0 < 0.02f || box.x1 > W - 0.02f || box.y1 > D - 0.02f) return false;
			for (const Box& zone : doorZones) if (box.Overlaps(zone)) return false;
			if (!curtain) for (const Box& zone : windowZones) if (box.Overlaps(zone)) return false;
			for (const Box& other : overhead) if (box.Overlaps(other)) return false;
			for (const Piece& piece : out) {
				const RoomFurnitureDims* other = Dims(piece.name);
				if (!other || piece.z + other->height * piece.scale < z) continue;
				const bool side = std::fabs(piece.yaw - 90.f) < 1.f || std::fabs(piece.yaw - 270.f) < 1.f;
				const float px = (side ? other->width : other->depth) * 0.5f, py = (side ? other->depth : other->width) * 0.5f;
				if (other->height > 0.05f && box.Overlaps({ piece.x - px, piece.y - py, piece.x + px, piece.y + py })) return false;
			}
			overhead.push_back(box);
			Piece piece;
			piece.name = name; piece.x = x; piece.y = y; piece.z = z; piece.yaw = FacingYaw(wall);
			out.push_back(piece);
			return true;
		}
		void HangSomewhere(const std::string& name, float z) {
			const float w = WidthOf(name);
			for (int wall : Walls()) for (float along : Alongs(wall, w * 0.5f)) if (HangOnWall(wall, name, along, z)) return;
		}
		void Decor(VillaRoomKind kind) {
			const bool lived = kind == VILLA_ROOM_LIVING || kind == VILLA_ROOM_FAMILY || kind == VILLA_ROOM_MASTER || kind == VILLA_ROOM_BEDROOM || kind == VILLA_ROOM_STUDY
				|| kind == VILLA_ROOM_TEA || kind == VILLA_ROOM_STUDIO || kind == VILLA_ROOM_VIEW || kind == VILLA_ROOM_DINING || kind == VILLA_ROOM_KITCHEN_DINING;
			if (!lived) return;
			HangSomewhere("AcWall", 1.85f);
			const std::string curtain = Variant("Curtain", 2);
			for (const Opening& window : windows) {
				HangOnWall(window.wall, curtain, window.a0 - WidthOf(curtain) * 0.5f - 0.02f, 0.02f, true);
				HangOnWall(window.wall, curtain, window.a1 + WidthOf(curtain) * 0.5f + 0.02f, 0.02f, true);
			}
			const int pictures = Area() < 12.f ? 1 : Area() < 40.f ? 2 : 3;
			for (int i = 0; i < pictures; i++) HangSomewhere(Variant("WallArt", 4), 0.95f);
		}

		// ---- 各种房间 ----
		void Living() {
			const float area = Area();
			if (!TvGroup(area >= 30.f ? 2 : 1)) LoungeGroup(Variant("Sofa3", 3), 1);
			for (float left = area; left >= 55.f; left -= 55.f) LoungeGroup(left >= 110.f ? Variant("Sofa3", 3) : Variant("Sofa2", 2), 2); // 大客厅再来一两组会客的
			WallPlaceMany("Bookshelf", 2, area >= 40.f ? 2 : 1);
			if (area >= 45.f) WallPlace(Variant("Dresser", 2));
			Corner("FloorLamp");
			Plants(area >= 40.f ? 3 : 2);
		}

		void Family() {
			const float area = Area();
			if (!TvGroup(area >= 30.f ? 2 : 1)) LoungeGroup(Variant("Sofa2", 2), 1);
			WallPlaceMany("Bookshelf", 2, area >= 30.f ? 2 : 1);
			if (area >= 25.f && Chance(60)) DeskSet();
			if (Chance(60)) Corner("FloorLamp");
			Plants(area >= 30.f ? 2 : 1);
		}

		void DiningRoom() {
			const float area = Area();
			DiningSet(area >= 60.f ? 3 : area >= 30.f ? 2 : 1);
			WallPlaceMany("Dresser", 2, area >= 40.f ? 2 : 1); // 当餐边柜
			if (area >= 35.f) WallPlace(Variant("Bookshelf", 2));
			Plants(area >= 40.f ? 2 : 1);
		}

		void Kitchen(bool withDining) {
			const float area = Area();
			const std::string counter = Variant("Counter", 2);
			std::vector<int> walls = Walls();
			// 主操作台：冰箱-台面-水槽-台面-灶台，墙够长就接着排台面。
			std::vector<std::string> run = { Variant("Fridge", 2), counter, Variant("SinkCounter", 2), counter, Variant("Stove", 2), counter };
			const float mainLength = WallLength(walls[0]);
			for (float used = 6.2f; used + 1.01f < mainLength - 0.5f && run.size() < 10; used += 1.01f) run.push_back(counter);
			Row(walls[0], run, rnd(2) == 1, true);
			// 大厨房在另一面墙再排一排台面。
			if (area >= 28.f) {
				std::vector<std::string> second(area >= 45.f ? 4 : 3, counter);
				if (area >= 45.f) second.insert(second.begin(), Variant("Fridge", 2));
				Row(walls[1], second, rnd(2) == 1, true);
			}
			if (withDining || area >= 22.f) DiningSet(withDining && area >= 50.f ? 2 : 1);
			if (area >= 30.f) WallPlace(Variant("Dresser", 2));
			Plants(1);
		}

		void Bedroom(bool master) {
			const float area = Area();
			const bool twin = !master && area >= 16.f && Chance(25); // 两张单人床
			const std::string bed = master ? Variant("Bed_Double", 2) : twin ? Variant("Bed_Single", 2)
				: (area >= 11.f && std::min(W, D) >= 2.9f) ? Variant("Bed_Double", 3) : Variant("Bed_Single", 2);
			const std::string stand = Variant("Nightstand", 2);
			const float bedWidth = WidthOf(bed), standWidth = WidthOf(stand);
			int bedWall = -1; float bedAlong = 0.f;
			if (twin) {
				// 两张床夹一个床头柜，当成一个整体找位置。
				const float pitch = bedWidth + standWidth + 0.06f;
				for (int wall : Walls()) {
					if (bedWall >= 0) break;
					if (WallDepth(wall) < DepthOf(bed) + 0.8f) continue;
					for (float along : Alongs(wall, pitch * 0.5f + bedWidth * 0.5f)) {
						const Mark mark = Save();
						if (Against(wall, bed, along - pitch * 0.5f) && Against(wall, bed, along + pitch * 0.5f)) {
							Against(wall, stand, along);
							bedWall = wall; bedAlong = along;
							break;
						}
						Rollback(mark);
					}
				}
			}
			if (bedWall < 0) {
				if (WallPlace(bed, Walls(), bedWall, bedAlong, standWidth + 0.08f) || WallPlace(bed, Walls(), bedWall, bedAlong)) {
					const float side = bedWidth * 0.5f + standWidth * 0.5f + 0.03f;
					const bool both = bedWidth > 1.2f;
					const int first = rnd(2) ? 1 : -1;
					Against(bedWall, stand, bedAlong + first * side);
					if (both) Against(bedWall, stand, bedAlong - first * side);
				} else {
					bedWall = -1;
				}
			}
			if (bedWall >= 0) {
				// 床尾地毯；主卧床对面放电视柜。
				float x, y;
				FrontPoint(bedWall, bedAlong, VILLA_WALL_MARGIN + DepthOf(bed) + 0.3f, x, y);
				if (master || Chance(60)) TryPlace(Variant("Rug", 4), x, y, FacingYaw(bedWall), FLAT, 0.f, Rand(1.0f, 1.3f));
				if (master && WallDepth(bedWall) >= DepthOf(bed) + 2.2f) Against(Opposite(bedWall), Variant("TvStand", 2), bedAlong);
			}
			WallPlaceMany("Wardrobe", 3, master ? (area >= 30.f ? 3 : 2) : (area >= 22.f ? 2 : 1));
			if (master || area >= 14.f) WallPlace(Variant("Dresser", 2));
			if (area >= 13.f && (master ? area >= 24.f : Chance(70))) DeskSet();
			if (master && area >= 26.f) { WallPlace(Variant("Armchair", 2)); Corner("FloorLamp"); }
			if (area >= 20.f) WallPlace(Variant("Bookshelf", 2));
			Plants(master || area >= 18.f ? 1 : 0);
		}

		void Bath(bool master) {
			const float area = Area();
			std::vector<std::string> items = { "Toilet", "Washbasin" };
			if (master || area >= 12.f) items.push_back("Washbasin");
			if (area >= 9.f) { items.push_back("Bathtub"); items.push_back("Shower"); }
			else items.push_back(Chance(50) && std::min(W, D) >= 1.9f ? "Bathtub" : "Shower");
			if (!master && Chance(50)) items.push_back("WashingMachine");
			RowAround(items, area >= 9.f ? 0.35f : 0.08f);
			if (area >= 10.f) WallPlace(Variant("Dresser", 2));
			if (area >= 12.f) Plants(1);
		}

		void Study() {
			const float area = Area();
			DeskSet();
			if (area >= 30.f) DeskSet();
			WallPlaceMany("Bookshelf", 2, std::min(6, 2 + static_cast<int>(area / 10.f)));
			if (area >= 16.f) {
				if (area < 28.f || !LoungeGroup(Variant("Sofa2", 2), 1)) WallPlace(Variant("Armchair", 2));
				Corner("FloorLamp");
			}
			Plants(area >= 25.f ? 2 : 1);
		}

		void Storage() {
			const float perimeter = 2.f * (W + D);
			WallPlaceMany("Bookshelf", 2, std::min(8, std::max(2, static_cast<int>(perimeter / 3.f)))); // 当置物架
			WallPlaceMany("Wardrobe", 3, Area() >= 14.f ? 2 : 1);
			WallPlace(Variant("Dresser", 2));
		}

		void Tea() {
			const float area = Area();
			LoungeGroup(Variant("Sofa2", 2), 2);
			WallPlaceMany("Bookshelf", 2, area >= 25.f ? 2 : 1);
			WallPlace(Variant("Dresser", 2));
			if (Chance(70)) Corner("FloorLamp");
			Plants(area >= 20.f ? 3 : 2);
		}

		void Laundry() {
			std::vector<int> walls = Walls();
			const std::string counter = Variant("Counter", 2);
			Row(walls[0], { "WashingMachine", "WashingMachine", Variant("SinkCounter", 2), counter, counter }, rnd(2) == 1, true);
			WallPlace(Variant("Wardrobe", 3));
			if (Area() >= 12.f) WallPlace(Variant("Dresser", 2));
		}

		void Closet() {
			const float perimeter = 2.f * (W + D);
			WallPlaceMany("Wardrobe", 3, std::min(6, std::max(2, static_cast<int>(perimeter / 3.5f))));
			WallPlaceMany("Dresser", 2, Area() >= 10.f ? 2 : 1);
			float x = W * 0.5f, y = D * 0.5f;
			TryPlace(Variant("Rug", 4), x, y, W >= D ? 90.f : 0.f, FLAT);
		}

		void Studio() {
			const float area = Area();
			DeskSet();
			if (area >= 14.f) DeskSet();
			WallPlaceMany("Bookshelf", 2, area >= 20.f ? 3 : 2);
			WallPlace(Variant("Dresser", 2));
			if (area >= 16.f) { WallPlace(Variant("Armchair", 2)); Corner("FloorLamp"); }
			Plants(2);
		}

		void View() {
			const float area = Area();
			if (!LoungeGroup(Variant("Sofa2", 2), 2)) { WallPlace(Variant("Armchair", 2)); WallPlace(Variant("Armchair", 2)); }
			if (area >= 20.f) WallPlace(Variant("Bookshelf", 2));
			Corner("FloorLamp");
			Plants(area >= 15.f ? 3 : 2);
		}

		void Mudroom() {
			WallPlaceMany("ShoeCabinet", 2, 2);
			WallPlace(Variant("Wardrobe", 3)); // 挂外套
			if (Area() >= 10.f) WallPlace(Variant("Dresser", 2));
			Plants(1);
		}
	};

	// 一件摆好的家具：属于第level层第slot个single，piece.x/y是楼体局部坐标(模板原样=face 2，原点在楼体西北角，米)。
	struct Placed {
		int level = 0, slot = 0;
		Piece piece;
	};

	// 给villa('a'~'h')这套别墅的所有房间摆家具。bodyWidth/bodyDepth是楼体在模板系里的真实尺寸(米，x向/y向)，
	// 房间的矩形和门窗洞按户型表里的比例+偏移换算。
	inline std::vector<Placed> FurnishVilla(char villa, float bodyWidth, float bodyDepth, float ceiling, RandomFn random) {
		const float kMetersPerUnit = 10.f; // 地图单位1=10米
		std::vector<Placed> result;
		for (const VillaRoomDef& room : kVillaRooms) {
			if (room.villa != villa) continue;
			const float x0 = room.rect[0] * bodyWidth + room.rect[1] * kMetersPerUnit, y0 = room.rect[2] * bodyDepth + room.rect[3] * kMetersPerUnit;
			const float x1 = room.rect[4] * bodyWidth + room.rect[5] * kMetersPerUnit, y1 = room.rect[6] * bodyDepth + room.rect[7] * kMetersPerUnit;
			const float width = x1 - x0, depth = y1 - y0;
			if (width <= 0.f || depth <= 0.f) continue;
			Planner planner(width, depth, random);
			auto span = [&](const VillaOpeningDef& o, float& a0, float& a1) {
				const float length = o.wall <= 1 ? depth : width; // 西/东墙沿y，北/南墙沿x
				a0 = o.beginRatio * length + o.beginOffset * kMetersPerUnit;
				a1 = o.endRatio * length + o.endOffset * kMetersPerUnit;
			};
			float a0, a1;
			for (int i = 0; i < room.doorCount; i++) { const VillaOpeningDef& o = kVillaDoors[room.doorBegin + i]; span(o, a0, a1); planner.AddDoor(o.wall, a0, a1); }
			for (int i = 0; i < room.windowCount; i++) { const VillaOpeningDef& o = kVillaWindows[room.windowBegin + i]; span(o, a0, a1); planner.AddWindow(o.wall, a0, a1); }
			planner.Run(room.kind);
			planner.HangLamps(ceiling);
			for (Piece piece : planner.Result()) {
				piece.x += x0; piece.y += y0;
				result.push_back({ room.level, room.slot, piece });
			}
		}
		return result;
	}
}
