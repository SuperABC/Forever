#include "room_furnish.h"

#include "common/utility.h"
#include "room_furniture_catalog.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace std;

// 调参(真实米)：
#define FURNISH_WALL_GAP 0.12f     // 家具背面离房间边：墙体占7.5cm，再留一点缝
#define FURNISH_DOOR_DEPTH 2.45f   // 门前留空深度(和ModTest的检查一致，略多一点)
#define FURNISH_DOOR_SIDE 0.92f    // 门洞两侧各多留
#define FURNISH_WINDOW_DEPTH 1.1f  // 窗前留空深度(只拦高过窗台的)
#define FURNISH_WINDOW_SIDE 0.4f
#define FURNISH_BLOCK_MARGIN 0.6f  // 楼梯口/电梯/坡道/车位四周留空
#define FURNISH_PATH_HALF 0.75f    // 门到房间中心的通道半宽

namespace furnish {
	namespace {
		const RoomFurnitureDims* Dims(const string& name) {
			static const unordered_map<string, const RoomFurnitureDims*> table = [] {
				unordered_map<string, const RoomFurnitureDims*> result;
				for (const RoomFurnitureDims& dims : kRoomFurnitureCatalog) result[dims.name] = &dims;
				return result;
				}();
			auto it = table.find(name);
			return it != table.end() ? it->second : nullptr;
		}
	}

	bool Chance(int percent) { return GetRandom(100) < percent; }
	float Uniform(float a, float b) { return a + (b - a) * GetRandom(1000) / 999.f; }
	string Pick(const vector<string>& names) { return names[GetRandom(static_cast<int>(names.size()))]; }

	// ---------------------------------------------------------------- 坐标
	// 房间局部系(u,v)：yaw θ的朝向=(-sinθ, cosθ)。门朝向坐标系(x,y)用同一套yaw约定，整体转了base*90度：
	// 主门在BACK(v=0)时base=0(x=u,y=v)；FRONT转180；U_MIN转-90(y沿+u，x沿-v)；U_MAX转+90(y沿-u，x沿+v)。
	void Planner::FromRoom(float u, float v, float& x, float& y) const {
		switch (base) {
		case 2: x = roomU - u; y = roomV - v; break;
		case 3: x = roomV - v; y = u; break;
		case 1: x = v; y = roomU - u; break;
		default: x = u; y = v; break;
		}
	}

	void Planner::ToRoom(float x, float y, float& u, float& v) const {
		switch (base) {
		case 2: u = roomU - x; v = roomV - y; break;
		case 3: u = y; v = roomV - x; break;
		case 1: u = roomU - y; v = x; break;
		default: u = x; v = y; break;
		}
	}

	Wall Planner::WallFromRoom(int roomWall) const {
		// 取墙中点换算过去，看落在哪条边上。
		float u = roomU * 0.5f, v = roomV * 0.5f;
		if (roomWall == ROOM_WALL_FRONT) v = roomV;
		else if (roomWall == ROOM_WALL_BACK) v = 0.f;
		else if (roomWall == ROOM_WALL_U_MIN) u = 0.f;
		else u = roomU;
		float x, y;
		FromRoom(u, v, x, y);
		if (y < 0.01f) return Wall::Near;
		if (y > D - 0.01f) return Wall::Far;
		return x < 0.01f ? Wall::Left : Wall::Right;
	}

	int Planner::WallYaw(Wall wall) {
		switch (wall) {
		case Wall::Near: return 0;
		case Wall::Far: return 180;
		case Wall::Left: return -90;
		default: return 90;
		}
	}

	Planner::Planner(const RoomLayoutInfo& info, float scale) : S(scale) {
		roomU = info.width;
		roomV = info.depth;
		H = info.height;
		openAir = info.openAir;
		// 主门=最宽的一扇(同宽取第一扇)；没有门按BACK。
		int mainWall = ROOM_WALL_BACK;
		float widest = 0.f;
		for (const RoomOpening& door : info.doors) {
			if (door.a1 - door.a0 > widest + 0.05f) { widest = door.a1 - door.a0; mainWall = door.wall; }
		}
		base = mainWall == ROOM_WALL_BACK ? 0 : mainWall == ROOM_WALL_FRONT ? 2 : mainWall == ROOM_WALL_U_MIN ? 3 : 1;
		const bool swapped = base == 1 || base == 3;
		W = swapped ? roomV : roomU;
		D = swapped ? roomU : roomV;

		auto convert = [&](const RoomOpening& opening) {
			float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;
			if (opening.wall == ROOM_WALL_FRONT || opening.wall == ROOM_WALL_BACK) {
				u0 = opening.a0; u1 = opening.a1;
				v0 = v1 = opening.wall == ROOM_WALL_FRONT ? roomV : 0.f;
			} else {
				v0 = opening.a0; v1 = opening.a1;
				u0 = u1 = opening.wall == ROOM_WALL_U_MIN ? 0.f : roomU;
			}
			float x0, y0, x1, y1;
			FromRoom(u0, v0, x0, y0);
			FromRoom(u1, v1, x1, y1);
			const Wall wall = WallFromRoom(opening.wall);
			const bool alongX = wall == Wall::Near || wall == Wall::Far;
			const float a = alongX ? x0 : y0, b = alongX ? x1 : y1;
			return Opening{ wall, min(a, b), max(a, b), opening.z0, opening.z1 };
			};
		for (const RoomOpening& door : info.doors) {
			const Opening o = convert(door);
			doors.push_back(o);
			// 整面敞开的一侧(摊位、站台边、大堂)不是门，不清空门前，只留到中心的通道。
			if (o.a1 - o.a0 < WallLength(o.wall) * 0.85f) doorZones.push_back(WallRect(o.wall, o.a0 - FURNISH_DOOR_SIDE, o.a1 + FURNISH_DOOR_SIDE, FURNISH_DOOR_DEPTH));
			doorRects.push_back(WallRect(o.wall, o.a0, o.a1, 0.f));
		}
		for (const RoomOpening& window : info.windows) windows.push_back(convert(window));
		for (const RoomArea& area : info.blocked) {
			float x0, y0, x1, y1;
			FromRoom(area.u0, area.v0, x0, y0);
			FromRoom(area.u1, area.v1, x1, y1);
			blocked.push_back({ min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1) });
		}

		// 房间中心站人，门到中心走直线(市民寻路不绕家具)。
		const float half = min(2.2f, max(0.8f, min(W, D) * 0.16f));
		core = { W * 0.5f - half, W * 0.5f + half, D * 0.5f - half, D * 0.5f + half };
		for (const Opening& door : doors) {
			const Rect r = WallRect(door.wall, door.a0, door.a1, 0.f);
			paths.push_back({ (r.x0 + r.x1) * 0.5f, (r.y0 + r.y1) * 0.5f, W * 0.5f, D * 0.5f, FURNISH_PATH_HALF });
		}
	}

	Rect Planner::WallRect(Wall wall, float a0, float a1, float depth) const {
		switch (wall) {
		case Wall::Near: return { a0, a1, 0.f, depth };
		case Wall::Far: return { a0, a1, D - depth, D };
		case Wall::Left: return { 0.f, depth, a0, a1 };
		default: return { W - depth, W, a0, a1 };
		}
	}

	void Planner::KeepPath(float x0, float y0, float x1, float y1, float halfWidth) { paths.push_back({ x0, y0, x1, y1, halfWidth }); }

	bool Planner::CrossesPath(const Rect& r) const {
		for (const Line2& path : paths) {
			// 线段和外扩后的矩形相交(Liang-Barsky)。
			const Rect g = r.Grown(path.half);
			float t0 = 0.f, t1 = 1.f;
			const float dx = path.x1 - path.x0, dy = path.y1 - path.y0;
			const float p[4] = { -dx, dx, -dy, dy }, q[4] = { path.x0 - g.x0, g.x1 - path.x0, path.y0 - g.y0, g.y1 - path.y0 };
			bool hit = true;
			for (int i = 0; i < 4 && hit; i++) {
				if (fabsf(p[i]) < 1e-6f) { if (q[i] < 0.f) hit = false; continue; }
				const float t = q[i] / p[i];
				if (p[i] < 0.f) t0 = max(t0, t); else t1 = min(t1, t);
				if (t0 > t1) hit = false;
			}
			if (hit) return true;
		}
		return false;
	}

	// ---------------------------------------------------------------- 尺寸
	float Planner::Wide(const string& name) const { const RoomFurnitureDims* d = Dims(name); return d ? d->width * S : 0.f; }
	float Planner::Deep(const string& name) const { const RoomFurnitureDims* d = Dims(name); return d ? d->depth * S : 0.f; }
	float Planner::Tall(const string& name) const { const RoomFurnitureDims* d = Dims(name); return d ? d->height * S : 0.f; }

	Rect Planner::Footprint(const string& name, float x, float y, int yaw, float scale) const {
		const bool sideways = yaw == 90 || yaw == -90;
		const float ex = (sideways ? Deep(name) : Wide(name)) * 0.5f * scale, ey = (sideways ? Wide(name) : Deep(name)) * 0.5f * scale;
		return { x - ex, x + ex, y - ey, y + ey };
	}

	bool Planner::HasWindow(Wall wall) const {
		for (const Opening& window : windows) if (window.wall == wall) return true;
		return false;
	}

	// ---------------------------------------------------------------- 摆放
	bool Planner::Free(const Rect& r, bool accessory) const {
		const float edge = 0.02f;
		if (r.x0 < edge || r.y0 < edge || r.x1 > W - edge || r.y1 > D - edge) return false;
		for (const Rect& o : occupied) if (r.Overlaps(o)) return false;
		for (const Rect& zone : doorZones) if (r.Overlaps(zone)) return false;
		for (const Rect& area : blocked) if (r.Overlaps(area.Grown(FURNISH_BLOCK_MARGIN))) return false;
		for (const Rect& area : keep) if (r.Overlaps(area)) return false;
		if (!accessory) {
			if (r.Overlaps(core)) return false;
			if (CrossesPath(r)) return false;
		}
		return true;
	}

	bool Planner::HidesWindow(const Rect& r, float top) const {
		for (const Opening& window : windows) {
			if (lowUnderWindow && top <= window.z0 + 0.25f) continue;
			if (r.Overlaps(WallRect(window.wall, window.a0 - FURNISH_WINDOW_SIDE, window.a1 + FURNISH_WINDOW_SIDE, FURNISH_WINDOW_DEPTH))) return true;
		}
		return false;
	}

	bool Planner::Put(const string& name, float x, float y, int yaw, bool accessory, float z) {
		if (!Dims(name)) return false;
		const Rect r = Footprint(name, x, y, yaw);
		if (!Free(r, accessory)) return false;
		const float top = z + Tall(name);
		if (!openAir && top > H - 0.4f) return false; // 顶到天花板
		if (HidesWindow(r, top)) return false;
		// 挂在高处的东西下面不放会顶到它的高家具。
		if (top > 1.9f) for (const Rect& o : hung) if (r.Overlaps(o)) return false;
		occupied.push_back(r);
		out.push_back({ name, x, y, z, yaw });
		return true;
	}

	void Planner::AgainstPoint(Wall wall, const string& name, float along, float off, float& x, float& y) const {
		const float dist = Deep(name) * 0.5f + FURNISH_WALL_GAP + off;
		switch (wall) {
		case Wall::Near: x = along; y = dist; break;
		case Wall::Far: x = along; y = D - dist; break;
		case Wall::Left: x = dist; y = along; break;
		default: x = W - dist; y = along; break;
		}
	}

	bool Planner::Against(Wall wall, const string& name, float along, float off, float z) {
		float x, y;
		AgainstPoint(wall, name, along, off, x, y);
		return Put(name, x, y, WallYaw(wall), false, z);
	}

	int Planner::Line(Wall wall, const vector<string>& names, float from, float to, float gap, int count) {
		if (names.empty()) return 0;
		int placed = 0;
		float pos = max(from, 0.15f);
		to = min(to, WallLength(wall) - 0.15f);
		size_t next = 0;
		while (count == 0 || placed < count) {
			const string& name = names[next % names.size()];
			const float w = Wide(name);
			if (w <= 0.f) return placed;
			if (pos + w > to + 0.01f) break;
			if (Against(wall, name, pos + w * 0.5f)) { placed++; next++; pos += w + gap; }
			else pos += 0.2f;
		}
		return placed;
	}

	bool Planner::Any(const vector<Wall>& walls, const string& name, Wall* outWall, float* outAlong) {
		if (walls.empty() || !Dims(name)) return false;
		const float w = Wide(name);
		const int first = GetRandom(static_cast<int>(walls.size()));
		for (size_t k = 0; k < walls.size(); k++) {
			const Wall wall = walls[(first + k) % walls.size()];
			const float length = WallLength(wall), lo = w * 0.5f + 0.2f, hi = length - w * 0.5f - 0.2f;
			if (hi < lo) continue;
			const bool fromEnd = Chance(50);
			for (int i = 0; i <= 24; i++) {
				// 两头往中间交替试：角落优先，免得孤零零站在墙中间。
				const float t = (i / 2) / 24.f;
				const float f = ((i % 2 == 0) != fromEnd) ? t : 1.f - t;
				const float along = lo + (hi - lo) * f;
				if (Against(wall, name, along)) {
					if (outWall) *outWall = wall;
					if (outAlong) *outAlong = along;
					return true;
				}
			}
		}
		return false;
	}

	bool Planner::Corner(const string& name) {
		const float w = Wide(name), d = Deep(name);
		if (w <= 0.f) return false;
		const int first = GetRandom(4);
		for (int k = 0; k < 4; k++) {
			const int c = (first + k) % 4;
			const bool far = c >= 2, right = c % 2 == 1;
			const float x = right ? W - w * 0.5f - 0.2f : w * 0.5f + 0.2f;
			const float y = far ? D - d * 0.5f - 0.2f : d * 0.5f + 0.2f;
			if (Put(name, x, y, far ? 180 : 0)) return true;
		}
		return false;
	}

	bool Planner::HangAt(const string& name, float x, float y, int yaw, float z, float scale) {
		if (!Dims(name)) return false;
		const Rect r = Footprint(name, x, y, yaw, scale);
		const float tall = Tall(name) * scale;
		if (r.x0 < 0.02f || r.y0 < 0.02f || r.x1 > W - 0.02f || r.y1 > D - 0.02f) return false;
		if (z + tall > H - kCeilingGap + 0.005f) return false; // 不埋进天花板顶板
		for (const Rect& o : hung) if (r.Overlaps(o)) return false;
		for (const Opening& window : windows) {
			if (z >= window.z1 || z + tall <= window.z0) continue;
			if (r.Overlaps(WallRect(window.wall, window.a0 - hangMargin, window.a1 + hangMargin, 1.1f))) return false;
		}
		for (const Opening& door : doors) {
			if (z >= door.z1) continue;
			if (r.Overlaps(WallRect(door.wall, door.a0 - hangMargin, door.a1 + hangMargin, 1.1f))) return false;
		}
		// 底下有高家具顶着也不行。
		for (const vector<Piece>* list : { &out, &others }) {
			for (const Piece& piece : *list) {
				if (Tall(piece.name) < 0.1f || piece.z + Tall(piece.name) < z - 0.02f || piece.z > z + tall) continue;
				if (r.Overlaps(Footprint(piece.name, piece.x, piece.y, piece.yaw))) return false;
			}
		}
		hung.push_back(r);
		out.push_back({ name, x, y, z, yaw, scale });
		return true;
	}

	bool Planner::Hang(Wall wall, const string& name, float along, float z) {
		float x, y;
		AgainstPoint(wall, name, along, -0.035f, x, y); // 挂墙的贴着墙面
		return HangAt(name, x, y, WallYaw(wall), z);
	}

	void Planner::Occupy(const FurnitureSpec& spec) {
		Piece piece;
		piece.name = spec.assetPath.substr(spec.assetPath.rfind('/') + 1);
		piece.name = piece.name.substr(0, piece.name.find('.'));
		FromRoom(spec.u, spec.v, piece.x, piece.y);
		piece.z = spec.z;
		int yaw = static_cast<int>(lround(spec.yaw)) - (base == 2 ? 180 : base == 3 ? -90 : base == 1 ? 90 : 0);
		while (yaw > 180) yaw -= 360;
		while (yaw <= -180) yaw += 360;
		piece.yaw = yaw;
		others.push_back(piece);
	}

	void Planner::Curtains() {
		const string name = Pick({ "Curtain_A", "Curtain_B" });
		const float w = Wide(name), tall = Tall(name), margin = hangMargin;
		hangMargin = -0.01f; // 紧挨着窗洞边
		for (const Opening& window : windows) {
			if (window.z1 - window.z0 < 1.f) continue;
			const float z = max(0.03f, min(window.z1 + 0.2f, H - 0.4f) - tall);
			Hang(window.wall, name, window.a0 - w * 0.5f - 0.02f, z);
			Hang(window.wall, name, window.a1 + w * 0.5f + 0.02f, z);
		}
		hangMargin = margin;
	}

	bool Planner::HangAny(const vector<Wall>& walls, const string& name, float z) {
		if (walls.empty()) return false;
		const int first = GetRandom(static_cast<int>(walls.size()));
		for (size_t k = 0; k < walls.size(); k++) {
			const Wall wall = walls[(first + k) % walls.size()];
			const float length = WallLength(wall);
			for (float f : { 0.5f, 0.3f, 0.7f, 0.15f, 0.85f, 0.4f, 0.6f, 0.08f, 0.92f }) if (Hang(wall, name, length * f, z)) return true;
		}
		return false;
	}

	int Planner::Grid(const Rect& area, const vector<string>& names, int yaw, float gapX, float gapY, int maxCount) {
		if (names.empty()) return 0;
		const Rect unit = Footprint(names[0], 0.f, 0.f, yaw);
		const float cellX = unit.W(), cellY = unit.H();
		if (cellX <= 0.f || area.W() < cellX || area.H() < cellY) return 0;
		const int nx = static_cast<int>((area.W() + gapX) / (cellX + gapX) + 1e-3f), ny = static_cast<int>((area.H() + gapY) / (cellY + gapY) + 1e-3f);
		const float startX = area.x0 + (area.W() - nx * cellX - (nx - 1) * gapX) * 0.5f + cellX * 0.5f;
		const float startY = area.y0 + (area.H() - ny * cellY - (ny - 1) * gapY) * 0.5f + cellY * 0.5f;
		int placed = 0;
		for (int j = 0; j < ny; j++) {
			for (int i = 0; i < nx; i++) {
				if (maxCount > 0 && placed >= maxCount) return placed;
				if (Put(names[GetRandom(static_cast<int>(names.size()))], startX + i * (cellX + gapX), startY + j * (cellY + gapY), yaw)) placed++;
			}
		}
		return placed;
	}

	bool Planner::Table(const string& table, const vector<string>& chairs, float x, float y, int yaw, int perSide, bool ends) {
		if (chairs.empty() || !Dims(table)) return false;
		// 先看桌子加椅子那一圈大致放不放得下，免得只剩一张光桌子。
		const float tuck = 0.f; // 椅子刚好挨着桌沿
		const float chairDeep = Deep(chairs[0]);
		const Rect body = Footprint(table, x, y, yaw);
		const bool sideways = yaw == 90 || yaw == -90;
		const float reach = chairDeep - tuck;
		Rect all = body;
		if (sideways) { all.x0 -= reach; all.x1 += reach; } else { all.y0 -= reach; all.y1 += reach; }
		if (ends) { if (sideways) { all.y0 -= reach; all.y1 += reach; } else { all.x0 -= reach; all.x1 += reach; } }
		if (!Free(all, false) || HidesWindow(all, Tall(chairs[0])) || !Put(table, x, y, yaw)) return false;
		occupied.pop_back(); // 椅子要塞进桌沿：先不登记桌子占地，摆完椅子整块登记
		const float length = sideways ? body.H() : body.W();
		auto seat = [&](float dx, float dy, int seatYaw) {
			const string name = Pick(chairs);
			out.push_back({ name, x + dx, y + dy, 0.f, seatYaw });
			};
		const float side = (sideways ? body.W() : body.H()) * 0.5f + chairDeep * 0.5f - tuck;
		for (int i = 0; i < perSide; i++) {
			const float a = length * ((i + 0.5f) / perSide - 0.5f);
			if (sideways) { seat(-side, a, -90); seat(side, a, 90); }
			else { seat(a, -side, 0); seat(a, side, 180); }
		}
		if (ends) {
			const float e = length * 0.5f + chairDeep * 0.5f - tuck;
			if (sideways) { seat(0.f, -e, 0); seat(0.f, e, 180); }
			else { seat(-e, 0.f, -90); seat(e, 0.f, 90); }
		}
		occupied.push_back(all);
		return true;
	}

	bool Planner::TableAny(const string& table, const vector<string>& chairs, int perSide) {
		const bool flipX = Chance(50);
		for (int seats = perSide; seats >= 1; seats--) {
			for (float y = D - 0.5f; y > 0.5f; y -= 0.2f) {
				for (float a = 0.5f; a <= W * 0.5f; a += 0.2f) {
					for (int side = 0; side < 2; side++) {
						const float x = (side == 0) != flipX ? a : W - a;
						if (Table(table, chairs, x, y, 0, seats) || Table(table, chairs, x, y, 90, seats)) return true;
					}
				}
			}
		}
		return false;
	}

	bool Planner::Pair(Wall wall, const string& back, const string& front, float along, float gap) {
		if (!Dims(back) || !Dims(front)) return false;
		float x, y;
		AgainstPoint(wall, front, along, Deep(back) + gap, x, y);
		const int yaw = WallYaw(wall);
		const int faceWall = yaw == 0 ? 180 : yaw == 180 ? 0 : -yaw;
		if (!Free(Footprint(front, x, y, faceWall)) || !Against(wall, back, along)) return false;
		return Put(front, x, y, faceWall, true);
	}

	int Planner::Scatter(const Rect& area, const vector<string>& names, int count, const vector<int>& yaws, int tries) {
		int placed = 0;
		for (int i = 0; i < tries && placed < count; i++) {
			const string name = Pick(names);
			const int yaw = yaws[GetRandom(static_cast<int>(yaws.size()))];
			const Rect unit = Footprint(name, 0.f, 0.f, yaw);
			if (area.W() < unit.W() || area.H() < unit.H()) continue;
			if (Put(name, Uniform(area.x0 + unit.W() * 0.5f, area.x1 - unit.W() * 0.5f), Uniform(area.y0 + unit.H() * 0.5f, area.y1 - unit.H() * 0.5f), yaw)) placed++;
		}
		return placed;
	}

	int Planner::HangGrid(const string& name, int nx, int ny, float scale) {
		if (openAir || !Dims(name)) return 0;
		const float z = H - kCeilingGap - Tall(name) * scale, hw = W / nx * 0.5f, hd = D / ny * 0.5f;
		// 每格里试的位置：按离格子中心的远近排好，所有格子共用。
		vector<pair<float, float>> spots;
		for (float dx = 0.f; dx <= hw; dx += 0.5f) {
			for (float dy = 0.f; dy <= hd; dy += 0.5f) {
				for (int sx : { 1, -1 }) for (int sy : { 1, -1 }) if ((dx > 0.f || sx > 0) && (dy > 0.f || sy > 0)) spots.push_back({ dx * sx, dy * sy });
			}
		}
		stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second; });
		int placed = 0;
		for (int i = 0; i < nx; i++) {
			for (int j = 0; j < ny; j++) {
				for (const auto& [dx, dy] : spots) {
					const float x = W * (i + 0.5f) / nx + dx, y = D * (j + 0.5f) / ny + dy;
					const Rect r = Footprint(name, x, y, 0, scale).Grown(0.3f);
					if (any_of(blocked.begin(), blocked.end(), [&](const Rect& area) { return r.Overlaps(area); })) continue;
					if (HangAt(name, x, y, 0, z, scale)) { placed++; break; }
				}
			}
		}
		return placed;
	}

	int Planner::HangLamps(const string& name) {
		const bool two = W * D > 1000.f || max(W, D) > 2.f * min(W, D);
		const int nx = two && W >= D ? 2 : 1, ny = two && W < D ? 2 : 1;
		// 一盏灯要照到格子的角：半对角线12米以内用原大小，再远按比例放大，最多2倍。
		const float reach = sqrtf(W * W / (nx * nx) + D * D / (ny * ny)) * 0.5f;
		return HangGrid(name, nx, ny, min(2.f, max(1.f, reach / 12.f)));
	}

	string AssetPath(const string& name) {
		if (name.rfind("Lamp_", 0) == 0) return "/Game/Asset/Basic/Room/Lamp/BP_" + name;
		return "/Game/Asset/Basic/Room/Mesh/" + name + "." + name;
	}

	void Planner::Commit(RoomMod& mod) const {
		for (const Piece& piece : out) {
			FurnitureSpec spec;
			spec.assetPath = AssetPath(piece.name);
			ToRoom(piece.x, piece.y, spec.u, spec.v);
			int yaw = piece.yaw + (base == 2 ? 180 : base == 3 ? -90 : base == 1 ? 90 : 0);
			while (yaw > 180) yaw -= 360;
			while (yaw <= -180) yaw += 360;
			spec.yaw = static_cast<float>(yaw);
			spec.z = piece.z;
			spec.scaleX = spec.scaleY = spec.scaleZ = S * piece.scale;
			mod.AddFurniture(spec);
		}
	}

	int Desks(Planner& p, const Rect& area) {
		const float desk = p.Deep("Workstation_A"), wide = p.Wide("Workstation_A"), chair = p.Deep("OfficeChair_A") + 0.1f;
		const float aisle = 1.1f, unit = 2.f * (desk + chair); // 背靠背两排工位+两侧椅子
		if (desk <= 0.f || area.W() < wide || area.H() < desk + chair) return 0;
		int placed = 0;
		auto station = [&](float x, float y, int yaw) {
			// yaw=0：人坐在里侧(+y)、面朝主门；180反过来。
			if (!p.Put(Pick({ "Workstation_A", "Workstation_B" }), x, y, yaw)) return;
			placed++;
			const float side = yaw == 0 ? 1.f : -1.f;
			p.Put(Chance(80) ? "OfficeChair_A" : "OfficeChair_B", x, y + side * (desk * 0.5f + chair * 0.5f + 0.02f), yaw == 0 ? 180 : 0, true);
			};
		const int columns = static_cast<int>(area.W() / (wide + 0.04f));
		const float x0 = area.x0 + (area.W() - columns * (wide + 0.04f)) * 0.5f + wide * 0.5f;
		float y = area.y0;
		while (y + desk + chair <= area.y1 + 0.01f) {
			const bool pair = y + unit <= area.y1 + 0.01f;
			for (int i = 0; i < columns; i++) {
				if (columns >= 8 && i % 6 == 5) continue; // 长排每5个工位留一个横向过道
				const float x = x0 + i * (wide + 0.04f);
				station(x, y + chair + desk * 0.5f, 180);
				if (pair) station(x, y + chair + desk * 1.5f + 0.03f, 0);
			}
			y += (pair ? unit : desk + chair) + aisle;
		}
		return placed;
	}

	bool CeilingSign(Planner& p, const string& name, float x, float y, int yaw) {
		return p.H <= 6.5f && p.HangAt(name, x, y, yaw, p.H - kCeilingGap - p.Tall(name));
	}

	// ---------------------------------------------------------------- 收尾
	void FinishRoom(Planner& p, const Finish& finish) {
		const float area = p.W * p.D;
		const vector<Wall> sides = { Wall::Left, Wall::Right, Wall::Far };
		const vector<Wall> all = { Wall::Left, Wall::Right, Wall::Far, Wall::Near };
		if (finish.ac) {
			if (area > 60.f) { if (!p.Corner("AcCabinet")) p.HangAny(all, "AcWall", min(2.75f, p.H - 1.0f)); }
			else p.HangAny(all, "AcWall", min(2.75f, p.H - 1.0f));
		}
		if (finish.extinguisher) p.Any(all, "ExtinguisherBox");
		if (finish.bin) p.Any({ Wall::Near, Wall::Left, Wall::Right }, "TrashBin_A");
		if (finish.plants) {
			const int count = area < 25.f ? 1 : area < 120.f ? 2 : 4;
			for (int i = 0; i < count; i++) p.Corner(area > 70.f ? Pick({ "PlantBig_A", "PlantBig_B", "Plant_A" }) : Pick({ "Plant_A", "Plant_B" }));
		}
		if (finish.clock) p.HangAny(all, "WallClock", min(2.4f, p.H - 1.2f));
		if (finish.art) {
			const int count = area < 40.f ? 1 : area < 150.f ? 2 : 4;
			for (int i = 0; i < count; i++) p.HangAny(sides, Pick({ "WallArt_A", "WallArt_B", "WallArt_C", "WallArt_D" }), 1.35f);
		}
	}
}
