#include "building.h"

#include <functional>

#include "common/random.h"
#include "common/error.h"
#include "common/json.h"
#include "common/path.h"
#include "common/utility.h"
#include "common/registry.h"

#include "map/room.h"
#include "map/component.h"
#include "map/door.h"
#include "map/map.h"
#include "map/zone.h"
#include "story/script.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <unordered_set>


using namespace std;

namespace {
	constexpr float kDefaultFloorHeight = 0.4f; // 老工程Hotel同款兜底值，长度对不上时用它补齐
	constexpr int kRectParamCount = 8;
	constexpr int kPointParamCount = 4;

	// 照抄老工程Stair/Elevator/.../Hatch::InstanciateQuad共用的换算公式：两个对角点各自的
	// ratio*边长+offset算出绝对坐标，中心点=两点平均，尺寸=两点差的绝对值。
	void InstanciateRect(const RectParams& params, float width, float height,
		float& outPosX, float& outPosY, float& outSizeX, float& outSizeY) {
		float x1 = params[0] * width + params[1];
		float y1 = params[2] * height + params[3];
		float x2 = params[4] * width + params[5];
		float y2 = params[6] * height + params[7];
		outPosX = (x1 + x2) / 2.f;
		outPosY = (y1 + y2) / 2.f;
		outSizeX = fabsf(x2 - x1);
		outSizeY = fabsf(y2 - y1);
	}

	constexpr float kPi = 3.14159265358979323846f;

	// 墙面信息：horizBase/horizSpan/alongY/acrossFixed公式必须和Forever/Element/BuildingElement.cpp
	// ::BuildWallsForElement的FFaceInfo表完全一致，否则门扇和渲染层挖的门洞对不齐(见door.md)。
	// normalYaw是墙外法线朝向(弧度，building旋转=0时的局部朝向，BuildDoors再叠加GetRotation())：
	// EAST=0，SOUTH=π/2，WEST=π，NORTH=-π/2，与LocalToWorld的cos/sin旋转约定一致。
	struct DoorFaceInfo { bool alongY; float horizBase; float horizSpan; float acrossFixed; float normalYaw; };

	array<DoorFaceInfo, 4> ComputeDoorFaces(float centerX, float centerY, float sizeX, float sizeY) {
		float halfX = sizeX * 0.5f, halfY = sizeY * 0.5f;
		array<DoorFaceInfo, 4> faces{};
		faces[FACE_WEST] = { true, centerY - halfY, sizeY, centerX - halfX, kPi };
		faces[FACE_EAST] = { true, centerY - halfY, sizeY, centerX + halfX, 0.f };
		faces[FACE_NORTH] = { false, centerX - halfX, sizeX, centerY - halfY, -kPi * 0.5f };
		faces[FACE_SOUTH] = { false, centerX - halfX, sizeX, centerY + halfY, kPi * 0.5f };
		return faces;
	}

	// 把WallHole+DoorTags里的每个门洞resolve+CreateDoor。centerX/Y/sizeX/Y是元素(corridor或room)
	// 在楼体局部坐标系里的中心和尺寸，floorHeight/floorBaseZ是所在层的高度和底部Z(地图单位)。
	void BuildDoorsForElement(Map& map, const WallHole& holes, const DoorTags& tags,
		const unordered_map<string, DoorSpec>& doorSpecs, float centerX, float centerY,
		float sizeX, float sizeY, float floorHeight, float floorBaseZ, int level,
		DOOR_KIND_TYPE kind, Zone* zone, Building* building, Room* room, vector<Door*>& out,
		const unordered_map<string, DoorSpec>* fallbackSpecs = nullptr) {
		array<DoorFaceInfo, 4> faces = ComputeDoorFaces(centerX, centerY, sizeX, sizeY);

		for (const auto& [dir, positions] : holes) {
			if (dir < 0 || dir >= 4) continue;
			const DoorFaceInfo& face = faces[dir];
			auto tagIt = tags.find(dir);

			for (size_t i = 0; i < positions.size(); i++) {
				bool hasTag = (tagIt != tags.end() && i < tagIt->second.size());
				string tag = hasTag ? tagIt->second[i] : string();
				const DoorSpec* spec = ResolveDoorSpec(doorSpecs, tag);
				if (!spec && fallbackSpecs) spec = ResolveDoorSpec(*fallbackSpecs, tag); // 房间mod没登记这个标签：用建筑mod的
				if (!spec) continue;

				const RectParams& p = positions[i];
				float x1 = p[0] * face.horizSpan + p[1];
				float x2 = p[4] * face.horizSpan + p[5];
				float y1 = p[2] * floorHeight + p[3];
				float y2 = p[6] * floorHeight + p[7];

				float alongWallCenter = face.horizBase + (x1 + x2) * 0.5f;
				float localX = face.alongY ? face.acrossFixed : alongWallCenter;
				float localY = face.alongY ? alongWallCenter : face.acrossFixed;

				pair<float, float> worldPos = building->LocalToWorld(localX, localY);
				float width = fabsf(x2 - x1);
				float height = fabsf(y2 - y1);
					// y1/y2是"从天花板往下量"的距离(和BuildWallsForElement挖墙洞的约定一致)，所以门底边离地板
					// =floorHeight-max(y1,y2)，不是min(y1,y2)；写反会让门悬在半空。
				float z = floorBaseZ + (floorHeight - max(y1, y2));
				float yaw = face.normalYaw + building->GetRotation();

				unique_ptr<Door> ownedDoor(map.CreateDoor(kind, zone, building, room, tag, *spec,
					worldPos.first, worldPos.second, z, width, height, yaw, level, false));
				if (ownedDoor) {
					out.push_back(ownedDoor.get());
					ownedDoor.release();
				}
			}
		}
	}
}

// ===== Stair / Elevator / Ramp =====

Stair::Stair(RectParams params) : params(params) {}
int Stair::GetDirection() const { return direction; }
void Stair::SetDirection(int dir) { direction = dir; }
bool Stair::GetWall(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Stair wall direction out of range [0,3].\n");
	return walls[dir];
}
void Stair::AddWall(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Stair wall direction out of range [0,3].\n");
	walls[dir] = true;
}
const SurfaceStyle& Stair::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Stair wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Stair::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Stair wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Stair::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Elevator::Elevator(RectParams params) : params(params) {}
int Elevator::GetDirection() const { return direction; }
void Elevator::SetDirection(int dir) { direction = dir; }
bool Elevator::GetWall(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Elevator wall direction out of range [0,3].\n");
	return walls[dir];
}
void Elevator::AddWall(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Elevator wall direction out of range [0,3].\n");
	walls[dir] = true;
}
const SurfaceStyle& Elevator::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Elevator wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Elevator::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Elevator wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Elevator::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Ramp::Ramp(RectParams params) : params(params) {}
int Ramp::GetDirection() const { return direction; }
void Ramp::SetDirection(int dir) { direction = dir; }
bool Ramp::GetWall(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Ramp wall direction out of range [0,3].\n");
	return walls[dir];
}
void Ramp::AddWall(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Ramp wall direction out of range [0,3].\n");
	walls[dir] = true;
}
const SurfaceStyle& Ramp::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Ramp wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Ramp::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Ramp wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Ramp::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

// ===== Ceiling / Ground / Hatch =====

Ceiling::Ceiling(RectParams params) : params(params) {}
void Ceiling::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Ground::Ground(RectParams params) : params(params) {}
void Ground::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Hatch::Hatch(RectParams params) : params(params) {}
void Hatch::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

// ===== Corridor / Single / Row =====

Corridor::Corridor(RectParams params) : params(params) {}
bool Corridor::GetWall(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Corridor wall direction out of range [0,3].\n");
	return walls[dir];
}
void Corridor::AddWall(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Corridor wall direction out of range [0,3].\n");
	walls[dir] = true;
}
const WallHole& Corridor::GetDoors() const { return doors; }
const DoorTags& Corridor::GetDoorTags() const { return doorTags; }
void Corridor::AddDoor(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		doors[dir].push_back(p);
		doorTags[dir].push_back(tag);
	}
}
const WallHole& Corridor::GetWindows() const { return windows; }
void Corridor::AddWindow(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		windows[dir].push_back(p);
		windowTags[dir].push_back(tag);
	}
}
const SurfaceStyle& Corridor::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Corridor wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Corridor::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Corridor wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Corridor::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Single::Single(RectParams params) : params(params) {}
int Single::GetDirection() const { return direction; }
void Single::SetDirection(int dir) { direction = dir; }
const WallHole& Single::GetDoors() const { return doors; }
const DoorTags& Single::GetDoorTags() const { return doorTags; }
void Single::AddDoor(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		doors[dir].push_back(p);
		doorTags[dir].push_back(tag);
	}
}
const WallHole& Single::GetWindows() const { return windows; }
void Single::AddWindow(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		windows[dir].push_back(p);
		windowTags[dir].push_back(tag);
	}
}
const SurfaceStyle& Single::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Single wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Single::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Single wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Single::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Parking::Parking(RectParams params) : params(params) {}
int Parking::GetDirection() const { return direction; }
void Parking::SetDirection(int dir) { direction = dir; }
void Parking::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

Row::Row(RectParams params) : params(params) {}
int Row::GetDirection() const { return direction; }
void Row::SetDirection(int dir) { direction = dir; }
const WallHole& Row::GetDoors() const { return doors; }
const DoorTags& Row::GetDoorTags() const { return doorTags; }
void Row::AddDoor(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		doors[dir].push_back(p);
		doorTags[dir].push_back(tag);
	}
}
const WallHole& Row::GetWindows() const { return windows; }
void Row::AddWindow(int dir, vector<RectParams> positions, string tag) {
	for (auto& p : positions) {
		windows[dir].push_back(p);
		windowTags[dir].push_back(tag);
	}
}
const SurfaceStyle& Row::GetWallStyle(int dir) const {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Row wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
SurfaceStyle& Row::MutableWallStyle(int dir) {
	if (dir < 0 || dir >= 4) THROW_EXCEPTION(InternalException, "Row wall direction out of range [0,3].\n");
	return wallStyles[dir];
}
void Row::InstanciateQuad(float width, float height) {
	float x, y, w, h;
	InstanciateRect(params, width, height, x, y, w, h);
	Quad::SetPosition(x, y, w, h);
}

// ===== Floor =====

Floor::Floor(int level, float width, float height) : Quad(), level(level) {
	SetVertices(0.f, 0.f, width, height);
}
int Floor::GetLevel() const { return level; }
const vector<Stair>& Floor::GetStairs() const { return stairs; }
const vector<Elevator>& Floor::GetElevators() const { return elevators; }
const vector<Ramp>& Floor::GetRamps() const { return ramps; }
const vector<Ceiling>& Floor::GetCeilings() const { return ceilings; }
const vector<Ground>& Floor::GetGrounds() const { return grounds; }
const vector<Corridor>& Floor::GetCorridors() const { return corridors; }
const vector<Single>& Floor::GetSingles() const { return singles; }
const vector<Row>& Floor::GetRows() const { return rows; }
const vector<Hatch>& Floor::GetHatches() const { return hatches; }
const vector<Parking>& Floor::GetParkings() const { return parkings; }
void Floor::AddStair(Stair stair) { stairs.push_back(std::move(stair)); }
void Floor::AddElevator(Elevator elevator) { elevators.push_back(std::move(elevator)); }
void Floor::AddRamp(Ramp ramp) { ramps.push_back(std::move(ramp)); }
void Floor::AddCeiling(Ceiling ceiling) { ceilings.push_back(std::move(ceiling)); }
void Floor::AddGround(Ground ground) { grounds.push_back(std::move(ground)); }
void Floor::AddCorridor(Corridor corridor) { corridors.push_back(std::move(corridor)); }
void Floor::AddSingle(Single single) { singles.push_back(std::move(single)); }
void Floor::AddRow(Row row) { rows.push_back(std::move(row)); }
void Floor::AddHatch(Hatch hatch) { hatches.push_back(std::move(hatch)); }
void Floor::AddParking(Parking parking) { parkings.push_back(std::move(parking)); }
namespace {
	// 板和area的交集切成单独一块换上材质，剩下的部分最多再切成四块，材质不变。
	template <class T>
	void OverrideSlabs(vector<T>& slabs, const Quad& area, int side, const string& material) {
		constexpr float kMin = 1e-4f; // 地图单位(1毫米)：比它还窄的不切
		const uint16_t id = SurfaceNames::Intern(material);
		vector<T> result;
		result.reserve(slabs.size() + 4);
		for (const T& slab : slabs) {
			const float l = slab.GetLeft(), r = slab.GetRight(), b = slab.GetBottom(), t = slab.GetTop();
			const float il = max(l, area.GetLeft()), ir = min(r, area.GetRight()), ib = max(b, area.GetBottom()), it = min(t, area.GetTop());
			if (ir - il <= kMin || it - ib <= kMin) { result.push_back(slab); continue; }
			auto piece = [&](float x0, float x1, float y0, float y1, bool changed) {
				if (x1 - x0 <= kMin || y1 - y0 <= kMin) return;
				T part = slab;
				part.SetVertices(x0, y0, x1, y1);
				if (changed) part.MutableStyle().materials[side] = id;
				result.push_back(part);
			};
			piece(il, ir, ib, it, true);
			piece(l, il, b, t, false);
			piece(ir, r, b, t, false);
			piece(il, ir, b, ib, false);
			piece(il, ir, it, t, false);
		}
		slabs = std::move(result);
	}
}

void Floor::OverrideGround(const Quad& area, const string& material) { OverrideSlabs(grounds, area, SURFACE_UP, material); }
void Floor::OverrideCeiling(const Quad& area, const string& material) { OverrideSlabs(ceilings, area, SURFACE_DOWN, material); }

int Floor::AssignNumber() { return number++; }

// ===== BuildingLayoutLibrary =====

RectParams BuildingLayoutLibrary::InverseParams(const RectParams& params, int face) {
	if (face < 0 || face >= 4) THROW_EXCEPTION(ModException, "Facing direction out of range [0,3].\n");
	RectParams inversed = params;
	switch (face) {
	case 0:
		inversed[0] = params[2];
		inversed[1] = params[3];
		inversed[2] = 1.f - params[4];
		inversed[3] = -params[5];
		inversed[4] = params[6];
		inversed[5] = params[7];
		inversed[6] = 1.f - params[0];
		inversed[7] = -params[1];
		break;
	case 1:
		inversed[0] = 1.f - params[6];
		inversed[1] = -params[7];
		inversed[2] = params[0];
		inversed[3] = params[1];
		inversed[4] = 1.f - params[2];
		inversed[5] = -params[3];
		inversed[6] = params[4];
		inversed[7] = params[5];
		break;
	case 2:
		break;
	case 3:
		inversed[0] = 1.f - params[4];
		inversed[1] = -params[5];
		inversed[2] = 1.f - params[6];
		inversed[3] = -params[7];
		inversed[4] = 1.f - params[0];
		inversed[5] = -params[1];
		inversed[6] = 1.f - params[2];
		inversed[7] = -params[3];
		break;
	}
	return inversed;
}

int BuildingLayoutLibrary::InverseDirection(int direction, int face) {
	if (face < 0 || face >= 4) THROW_EXCEPTION(ModException, "Facing direction out of range [0,3].\n");
	switch (face) {
	case 0:
		if (direction >= 2) return direction - 2;
		else return 3 - direction;
	case 1:
		if (direction >= 2) return 3 - direction;
		else return direction + 2;
	case 2:
		return direction;
	case 3:
		return (5 - direction) % 4;
	default:
		return direction;
	}
}

float BuildingLayoutLibrary::FaceYawDegrees(int face) {
	switch (face) {
	case FACE_WEST: return 270.f;
	case FACE_EAST: return 90.f;
	case FACE_SOUTH: return 180.f;
	default: return 0.f;
	}
}

PointParams BuildingLayoutLibrary::InversePoint(const PointParams& point, int face) {
	if (face < 0 || face >= 4) THROW_EXCEPTION(ModException, "Facing direction out of range [0,3].\n");
	switch (face) {
	case 0: return { point[2], point[3], 1.f - point[0], -point[1] };
	case 1: return { 1.f - point[2], -point[3], point[0], point[1] };
	case 2: return point;
	case 3: return { 1.f - point[0], -point[1], 1.f - point[2], -point[3] };
	default: return point;
	}
}

RectParams BuildingLayoutLibrary::InverseWall(const RectParams& pos, int direction, int face) {
	// 某些旋转会翻转沿墙方向：face0翻转水平墙(NORTH/SOUTH)，face1翻转竖直墙(WEST/EAST)，face2不翻转，
	// face3全部翻转；翻转时起终点对调并做1-ratio镜像。
	bool flip = false;
	switch (face) {
	case 0: flip = (direction == 2 || direction == 3); break;
	case 1: flip = (direction == 0 || direction == 1); break;
	case 3: flip = true; break;
	}
	if (!flip) return pos;
	return {
		1.f - pos[4], -pos[5], pos[2], pos[3],
		1.f - pos[0], -pos[1], pos[6], pos[7],
	};
}

namespace {
	RectParams ReadRectParams(const JsonValue& arr) {
		if (arr.size() != kRectParamCount) {
			THROW_EXCEPTION(DataException, "Layout rect must have 8 floats.\n");
		}
		RectParams params{};
		for (int i = 0; i < kRectParamCount; i++) params[i] = arr[i].AsFloat();
		return params;
	}

	PointParams ReadPointParams(const JsonValue& arr) {
		if (arr.size() != kPointParamCount) {
			THROW_EXCEPTION(DataException, "Layout point must have 4 floats.\n");
		}
		PointParams params{};
		for (int i = 0; i < kPointParamCount; i++) params[i] = arr[i].AsFloat();
		return params;
	}

	// 一组面标签：{"west":..,"east":..,"north":..,"south":..,"up":..,"down":..}，缺的面不动。
	// face是模板旋转版本，四个水平面的方向经InverseDirection换算，上下不转。
	void ReadFaceTags(const JsonValue& sides, int face, SurfaceStyle& style) {
		static const char* const sideNames[SURFACE_SIDE_COUNT] = { "west", "east", "north", "south", "up", "down" }; // 下标=SURFACE_SIDE
		for (int side = 0; side < SURFACE_SIDE_COUNT; side++) {
			if (!sides.ValidMember(sideNames[side])) continue;
			const int turned = side < 4 ? BuildingLayoutLibrary::InverseDirection(side, face) : side;
			style.tags[turned] = SurfaceNames::Intern(sides[sideNames[side]].AsString());
		}
	}

	// 解析元素上可选的"wallTags"：{"<墙朝向0-3>":{一组面标签}}。外层墙朝向同样经InverseDirection换算(和walls/doors一致)。
	template <class T>
	void ReadWallTags(const JsonValue& node, int face, T& elem) {
		if (!node.ValidMember("wallTags")) return;
		const JsonValue& wallTags = node["wallTags"];
		for (int wall = 0; wall < 4; wall++) {
			string key = std::to_string(wall);
			if (!wallTags.ValidMember(key)) continue;
			ReadFaceTags(wallTags[key], face, elem.MutableWallStyle(BuildingLayoutLibrary::InverseDirection(wall, face)));
		}
	}

	// 地板/天花板条目：纯8数组(无标签)，或{"rect":[...], "tag":"六面同一个标签", "tags":{一组面标签，覆盖个别面}}，后两个都可省。
	template <class T>
	void ReadSlabs(const JsonValue& list, array<vector<T>, 4>& out) {
		for (auto& e : list) {
			RectParams rect = ReadRectParams(e.IsObject() ? e["rect"] : e);
			for (int i = 0; i < 4; i++) {
				T slab(BuildingLayoutLibrary::InverseParams(rect, i));
				if (e.IsObject()) {
					if (e.ValidMember("tag")) slab.MutableStyle().SetAllTags(e["tag"].AsString());
					if (e.ValidMember("tags")) ReadFaceTags(e["tags"], i, slab.MutableStyle());
				}
				out[i].push_back(slab);
			}
		}
	}

	// 解析一个navigation/pedestrianNavigation/vehicleNavigation块，产出4个朝向各一份的
	// NavigationTemplate——照抄老工程Building::ReadTemplates对应段落。navRoot为空(节点
	// 不存在，比如vehicleNavigation这次多数模板都没画)时4份都是默认构造的空NavigationTemplate。
	void ParseNavigationBlock(const JsonValue& navRoot, array<NavigationTemplate, 4>& out) {
		vector<PointParams> rawNodes;
		vector<float> rawNodeHeights;
		for (auto& n : navRoot["nodes"]) {
			rawNodes.push_back(ReadPointParams(n["position"]));
			float height = n.ValidMember("height") ? n["height"].AsFloat() : 0.f;
			rawNodeHeights.push_back(height); // 不限制范围，可低于地面/高于天花板
		}

		// 可选的通行方向字段（车行导航用）：缺省 forward=true/backward=false，保持旧layout行为。
		auto readDirection = [](const JsonValue& e, bool& forward, bool& backward) {
			if (e.ValidMember("forward")) forward = e["forward"].AsBool();
			if (e.ValidMember("backward")) backward = e["backward"].AsBool();
		};

		struct RawLine { PointParams begin; PointParams end; bool forward = true; bool backward = false; };
		vector<RawLine> rawLines;
		for (auto& l : navRoot["lines"]) {
			RawLine rawLine{ ReadPointParams(l["begin"]), ReadPointParams(l["end"]) };
			readDirection(l, rawLine.forward, rawLine.backward);
			rawLines.push_back(rawLine);
		}

		auto readEndpoint = [](const JsonValue& e) -> NavigationEndpointTemplate {
			NavigationEndpointTemplate endpoint;
			endpoint.type = e["type"].AsString();
			if (e.ValidMember("idx")) endpoint.idx = e["idx"].AsInt();
			if (e.ValidMember("vertex")) endpoint.vertex = e["vertex"].AsInt();
			return endpoint;
			};

		vector<NavigationConnectionTemplate> rawConnections;
		for (auto& c : navRoot["connections"]) {
			NavigationConnectionTemplate connTemplate;
			connTemplate.begin = readEndpoint(c["begin"]);
			connTemplate.end = readEndpoint(c["end"]);
			readDirection(c, connTemplate.forward, connTemplate.backward);
			rawConnections.push_back(connTemplate);
		}

		for (int i = 0; i < 4; i++) {
			NavigationTemplate navTemplate;
			for (auto& position : rawNodes) {
				NavigationNodeTemplate nodeTemplate;
				nodeTemplate.position = BuildingLayoutLibrary::InversePoint(position, i);
				navTemplate.nodes.push_back(nodeTemplate);
			}
			for (const RawLine& rawLine : rawLines) {
				NavigationLineTemplate lineTemplate;
				lineTemplate.begin = BuildingLayoutLibrary::InversePoint(rawLine.begin, i);
				lineTemplate.end = BuildingLayoutLibrary::InversePoint(rawLine.end, i);
				lineTemplate.forward = rawLine.forward;
				lineTemplate.backward = rawLine.backward;
				navTemplate.lines.push_back(lineTemplate);
			}
			navTemplate.nodeHeights = rawNodeHeights;
			navTemplate.connections = rawConnections;
			out[i] = std::move(navTemplate);
		}
	}
}

void BuildingLayoutLibrary::ReadTemplates(const vector<string>& paths) {
	stairTemplates.clear();
	elevatorTemplates.clear();
	rampTemplates.clear();
	ceilingTemplates.clear();
	groundTemplates.clear();
	corridorTemplates.clear();
	singleTemplates.clear();
	rowTemplates.clear();
	hatchTemplates.clear();
	parkingTemplates.clear();
	pedestrianNavigationTemplates.clear();
	vehicleNavigationTemplates.clear();

	for (const auto& path : paths) {
		ErrorScope fileScope(kErrorScopeFile, path);
		if (!filesystem::exists(Utf8ToPath(path))) {
			THROW_EXCEPTION(DataException, "Path does not exist: " + path + ".\n");
		}

		filesystem::path p = Utf8ToPath(path);
		if (PathToUtf8(p.extension()) != ".layout") continue;
		string basename = PathToUtf8(p.stem());

		ifstream fin(p);
		if (!fin.is_open()) {
			THROW_EXCEPTION(DataException, "Failed to open file: " + path + "\n");
		}

		JsonReader reader;
		JsonValue root;
		if (!reader.Parse(fin, root)) {
			fin.close();
			THROW_EXCEPTION(DataException, "Json syntax error: " + reader.GetErrorMessages() + ".\n");
		}
		fin.close();

		array<vector<Stair>, 4> stairs4;
		for (auto& s : root["stairs"]) {
			RectParams rect = ReadRectParams(s["rect"]);
			int origDir = s["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Stair stair(InverseParams(rect, i));
				stair.SetDirection(InverseDirection(origDir, i));
				for (auto& wall : s["walls"]) stair.AddWall(InverseDirection(wall.AsInt(), i));
				ReadWallTags(s, i, stair);
				stairs4[i].push_back(stair);
			}
		}
		stairTemplates[basename] = std::move(stairs4);

		array<vector<Elevator>, 4> elevators4;
		for (auto& e : root["elevators"]) {
			RectParams rect = ReadRectParams(e["rect"]);
			int origDir = e["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Elevator elevator(InverseParams(rect, i));
				elevator.SetDirection(InverseDirection(origDir, i));
				for (auto& wall : e["walls"]) elevator.AddWall(InverseDirection(wall.AsInt(), i));
				ReadWallTags(e, i, elevator);
				elevators4[i].push_back(elevator);
			}
		}
		elevatorTemplates[basename] = std::move(elevators4);

		array<vector<Ramp>, 4> ramps4;
		for (auto& r : root["ramps"]) {
			RectParams rect = ReadRectParams(r["rect"]);
			int origDir = r["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Ramp ramp(InverseParams(rect, i));
				ramp.SetDirection(InverseDirection(origDir, i));
				for (auto& wall : r["walls"]) ramp.AddWall(InverseDirection(wall.AsInt(), i));
				ReadWallTags(r, i, ramp);
				ramps4[i].push_back(ramp);
			}
		}
		rampTemplates[basename] = std::move(ramps4);

		array<vector<Ceiling>, 4> ceilings4;
		ReadSlabs(root["ceilings"], ceilings4);
		ceilingTemplates[basename] = std::move(ceilings4);

		array<vector<Ground>, 4> grounds4;
		ReadSlabs(root["grounds"], grounds4);
		groundTemplates[basename] = std::move(grounds4);

		array<vector<Hatch>, 4> hatches4;
		for (auto& h : root["hatches"]) {
			RectParams rect = ReadRectParams(h);
			for (int i = 0; i < 4; i++) hatches4[i].emplace_back(InverseParams(rect, i));
		}
		hatchTemplates[basename] = std::move(hatches4);

		array<vector<Parking>, 4> parkings4;
		for (auto& pk : root["parkings"]) {
			RectParams rect = ReadRectParams(pk["rect"]);
			int origDir = pk["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Parking parking(InverseParams(rect, i));
				parking.SetDirection(InverseDirection(origDir, i));
				parkings4[i].push_back(parking);
			}
		}
		parkingTemplates[basename] = std::move(parkings4);

		array<vector<Corridor>, 4> corridors4;
		for (auto& c : root["corridors"]) {
			RectParams rect = ReadRectParams(c["rect"]);
			for (int i = 0; i < 4; i++) {
				Corridor corridor(InverseParams(rect, i));
				for (auto& wall : c["walls"]) corridor.AddWall(InverseDirection(wall.AsInt(), i));
				ReadWallTags(c, i, corridor);
				for (auto& door : c["doors"]) {
					int origDir = door["direction"].AsInt();
					string tag = door["tag"].IsNull() ? "" : door["tag"].AsString();
					vector<RectParams> positions;
					for (auto& p : door["positions"]) positions.push_back(InverseWall(ReadRectParams(p), origDir, i));
					corridor.AddDoor(InverseDirection(origDir, i), positions, tag);
				}
				for (auto& window : c["windows"]) {
					int origDir = window["direction"].AsInt();
					vector<RectParams> positions;
					for (auto& p : window["positions"]) positions.push_back(InverseWall(ReadRectParams(p), origDir, i));
					corridor.AddWindow(InverseDirection(origDir, i), positions, window["tag"].IsNull() ? "" : window["tag"].AsString());
				}
				corridors4[i].push_back(corridor);
			}
		}
		corridorTemplates[basename] = std::move(corridors4);

		array<vector<Single>, 4> singles4;
		for (auto& s : root["singles"]) {
			RectParams rect = ReadRectParams(s["rect"]);
			int origDir = s["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Single single(InverseParams(rect, i));
				single.SetDirection(InverseDirection(origDir, i));
				ReadWallTags(s, i, single);
				for (auto& door : s["doors"]) {
					int doorDir = door["direction"].AsInt();
					string tag = door["tag"].IsNull() ? "" : door["tag"].AsString();
					vector<RectParams> positions;
					for (auto& p : door["positions"]) positions.push_back(InverseWall(ReadRectParams(p), doorDir, i));
					single.AddDoor(InverseDirection(doorDir, i), positions, tag);
				}
				for (auto& window : s["windows"]) {
					int winDir = window["direction"].AsInt();
					vector<RectParams> positions;
					for (auto& p : window["positions"]) positions.push_back(InverseWall(ReadRectParams(p), winDir, i));
					single.AddWindow(InverseDirection(winDir, i), positions, window["tag"].IsNull() ? "" : window["tag"].AsString());
				}
				singles4[i].push_back(single);
			}
		}
		singleTemplates[basename] = std::move(singles4);

		array<vector<Row>, 4> rows4;
		for (auto& r : root["rows"]) {
			RectParams rect = ReadRectParams(r["rect"]);
			int origDir = r["direction"].AsInt();
			for (int i = 0; i < 4; i++) {
				Row row(InverseParams(rect, i));
				row.SetDirection(InverseDirection(origDir, i));
				ReadWallTags(r, i, row);
				for (auto& door : r["doors"]) {
					int doorDir = door["direction"].AsInt();
					string tag = door["tag"].IsNull() ? "" : door["tag"].AsString();
					vector<RectParams> positions;
					for (auto& p : door["positions"]) positions.push_back(InverseWall(ReadRectParams(p), doorDir, i));
					row.AddDoor(InverseDirection(doorDir, i), positions, tag);
				}
				for (auto& window : r["windows"]) {
					int winDir = window["direction"].AsInt();
					vector<RectParams> positions;
					for (auto& p : window["positions"]) positions.push_back(InverseWall(ReadRectParams(p), winDir, i));
					row.AddWindow(InverseDirection(winDir, i), positions, window["tag"].IsNull() ? "" : window["tag"].AsString());
				}
				rows4[i].push_back(row);
			}
		}
		rowTemplates[basename] = std::move(rows4);

		array<NavigationTemplate, 4> pedestrianNav4;
		if (root.ValidMember("pedestrianNavigation")) {
			ParseNavigationBlock(root["pedestrianNavigation"], pedestrianNav4);
		}
		pedestrianNavigationTemplates[basename] = std::move(pedestrianNav4);

		array<NavigationTemplate, 4> vehicleNav4;
		if (root.ValidMember("vehicleNavigation")) {
			// 车行导航模板，由Building::BuildVehicleNavigation使用。
			ParseNavigationBlock(root["vehicleNavigation"], vehicleNav4);
		}
		vehicleNavigationTemplates[basename] = std::move(vehicleNav4);
	}
}

namespace {
	template <typename T>
	const vector<T>& LookupTemplateList(const unordered_map<string, array<vector<T>, 4>>& map,
		const string& name, int face) {
		static const vector<T> empty;
		if (face < 0 || face >= 4) return empty;
		auto it = map.find(name);
		if (it == map.end()) return empty;
		return it->second[face];
	}
}

bool BuildingLayoutLibrary::HasTemplate(const string& name) const {
	// 每个.layout文件解析时每类元素都会登记一项(哪怕是空数组)，用stairTemplates代表"这个模板存在"。
	return stairTemplates.count(name) > 0;
}

const vector<Stair>& BuildingLayoutLibrary::GetStairs(const string& name, int face) const {
	return LookupTemplateList(stairTemplates, name, face);
}
const vector<Elevator>& BuildingLayoutLibrary::GetElevators(const string& name, int face) const {
	return LookupTemplateList(elevatorTemplates, name, face);
}
const vector<Ramp>& BuildingLayoutLibrary::GetRamps(const string& name, int face) const {
	return LookupTemplateList(rampTemplates, name, face);
}
const vector<Ceiling>& BuildingLayoutLibrary::GetCeilings(const string& name, int face) const {
	return LookupTemplateList(ceilingTemplates, name, face);
}
const vector<Ground>& BuildingLayoutLibrary::GetGrounds(const string& name, int face) const {
	return LookupTemplateList(groundTemplates, name, face);
}
const vector<Corridor>& BuildingLayoutLibrary::GetCorridors(const string& name, int face) const {
	return LookupTemplateList(corridorTemplates, name, face);
}
const vector<Single>& BuildingLayoutLibrary::GetSingles(const string& name, int face) const {
	return LookupTemplateList(singleTemplates, name, face);
}
const vector<Row>& BuildingLayoutLibrary::GetRows(const string& name, int face) const {
	return LookupTemplateList(rowTemplates, name, face);
}
const vector<Hatch>& BuildingLayoutLibrary::GetHatches(const string& name, int face) const {
	return LookupTemplateList(hatchTemplates, name, face);
}

const vector<Parking>& BuildingLayoutLibrary::GetParkings(const string& name, int face) const {
	return LookupTemplateList(parkingTemplates, name, face);
}

const NavigationTemplate& BuildingLayoutLibrary::GetPedestrianNavigation(const string& name, int face) const {
	static const NavigationTemplate empty;
	if (face < 0 || face >= 4) return empty;
	auto it = pedestrianNavigationTemplates.find(name);
	if (it == pedestrianNavigationTemplates.end()) return empty;
	return it->second[face];
}

const NavigationTemplate& BuildingLayoutLibrary::GetVehicleNavigation(const string& name, int face) const {
	static const NavigationTemplate empty;
	if (face < 0 || face >= 4) return empty;
	auto it = vehicleNavigationTemplates.find(name);
	if (it == vehicleNavigationTemplates.end()) return empty;
	return it->second[face];
}

// ===== Building =====

Building::Building(BuildingFactory* factory, BuildingMod* mod) :
	Quad(),
	mod(mod),
	factory(factory),
	type(),
	name() {
	if (!mod) {
		THROW_EXCEPTION(DataException, "Building mod is null.\n");
	}

	try {
		type = mod->GetType();
		name = mod->GetName();
	} catch (...) {
		factory->DestroyBuilding(mod);
		throw;
	}
}

Building::~Building() {
	for (Room* room : rooms) delete room;
	for (Component* component : components) delete component;
	for (Door* door : doorEntities) delete door;
	for (ElevatorCabin* cabin : elevatorCabins) delete cabin;
	for (ElevatorFront* front : elevatorFronts) delete front;
	delete script;
	factory->DestroyBuilding(mod);
}

string Building::GetType() const { return type; }
string Building::GetName() const { return name; }
BuildingMod* Building::GetMod() const { return mod; }
int Building::GetDirection() const { return direction; }

void Building::Layout(int inputDirection, const BuildingLayoutLibrary& library,
	RoomFactory& roomFactory, ComponentFactory& componentFactory, BuildingNavResult& navOut) {
	int resolvedDirection = inputDirection;
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	for (const auto& boundary : GetBoundaryRoads()) {
		if (boundary.second) boundary.second->WarmArcLengthCache();
	}
	MOD_CALL(mod, mod->Layout(resolvedDirection, *this, GetBoundaryRoads()));
	direction = resolvedDirection;

	const BuildingFootprintSpec& fp = mod->footprint;
	bodyOffsetX = (fp.centerRatioX - 0.5f) * GetSizeX();
	bodyOffsetY = (fp.centerRatioY - 0.5f) * GetSizeY();
	bodySizeX = fp.sizeRatioX * GetSizeX();
	bodySizeY = fp.sizeRatioY * GetSizeY();

	basements = std::max(0, mod->basements);
	// 允许0层(basements也为0时整栋没有任何Floor，GetFloor(level)恒返回nullptr)——只有植被、
	// 不放楼体的"建筑"用，UE层会直接跳过这种building不渲染，见building.md。
	layers = std::max(0, mod->layers);
	int expected = basements + layers;
	floorHeights = mod->floorHeights;
	if (static_cast<int>(floorHeights.size()) != expected) {
		floorHeights.assign(expected, kDefaultFloorHeight);
	}
	gapMaterialPath = mod->gapMaterial;
	floorSpecs.clear();
	for (auto& [level, spec] : mod->floors) floorSpecs[level] = spec;
	elevators = mod->elevators;
	stationMod = mod->stationMod;
	scriptModName = mod->scriptModName;
	scriptMilestones = mod->milestoneNames;

		// 自定义模型：位置/yaw按face=2(模板原样)定义，按最终朝向用InversePoint换算(direction==-1按原样)，
		// 再经LocalToWorld叠加建筑的世界旋转；yaw的朝向偏移见FaceYawDegrees。
	decorations.clear();
	{
		const float degToRad = 3.14159265358979323846f / 180.f;
		int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
		float faceYawDegrees = BuildingLayoutLibrary::FaceYawDegrees(face);
		for (const DecorationSpec& spec : mod->decorations) {
			PointParams p = BuildingLayoutLibrary::InversePoint(spec.position, face);
			auto [worldX, worldY] = LocalToWorld(p[0] * bodySizeX + p[1], p[2] * bodySizeY + p[3]);
			DecorationInstance decoration;
			decoration.assetPath = spec.assetPath;
			decoration.animPath = spec.animPath;
			decoration.outdoor = spec.outdoor;
			decoration.x = worldX;
			decoration.y = worldY;
			decoration.z = GetGroundZ() + spec.z;
			decoration.yaw = GetRotation() + (faceYawDegrees + spec.yaw) * degToRad;
			decoration.pitch = spec.pitch;
			decoration.roll = spec.roll;
			decoration.scaleX = spec.scaleX;
			decoration.scaleY = spec.scaleY;
			decoration.scaleZ = spec.scaleZ;
			decorations.push_back(decoration);
		}
	}

	// 楼层：先按human-friendly层号(-basements..layers-1)全部占位建出空Floor，
	// 再用mod->floors记录的模板一个个填充——这样即使mod漏配了某一层，GetFloor(level)也
	// 返回一个"没有任何元素"的空Floor而不是nullptr，渲染层不用特殊处理这种情况。
	floors.clear();
	floors.reserve(expected);
	for (int idx = 0; idx < expected; idx++) {
		floors.emplace_back(idx - basements, bodySizeX, bodySizeY);
	}
	for (auto& [level, spec] : mod->floors) {
		// 模板名找不到和读档时"missing layout"一样算错误：静默当空模板会让这一层没有任何房间，
		// 开局能进、存档却读不回来。templateName为空表示这层故意不用模板。
		if (!spec.templateName.empty() && !library.HasTemplate(spec.templateName)) {
			THROW_EXCEPTION(ModException, "Building " + name + " floor " + to_string(level) +
				" uses missing layout template: " + spec.templateName + ".\n");
		}
		ReadFloor(level, spec.face, spec.templateName, library);
	}

	// 组合+房间：按(component,id)去重创建Component，singles/rows里记录的每个槽位都实例化
	// 成真正的Room并挂到对应Component上。
	for (Room* room : rooms) delete room;
	for (Component* component : components) delete component;
	rooms.clear();
	components.clear();
	singleRoomBySlot.clear();
	rowRoomBySlot.clear();
	parkingSlotsByRect.clear();

	unordered_map<pair<string, int>, Component*, BuildingComponentKeyHash> componentMap;
	auto getOrCreateComponent = [&](const pair<string, int>& key) -> Component* {
		auto it = componentMap.find(key);
		if (it != componentMap.end()) return it->second;
		ComponentMod* componentMod = componentFactory.CreateComponent(key.first);
		if (!componentMod) return nullptr;
		auto component = make_unique<Component>(&componentFactory, componentMod, this);
		componentMap[key] = component.get();
		components.push_back(component.get());
		return component.release();
		};

	// component为""的分组：不共用实例，每个Room用房间自己声明的component各建一个(ResolveRoomComponent)。
	for (auto& [key, entries] : mod->singles) {
		if (key.first.empty()) {
			for (auto& [level, slot, roomType] : entries) {
				AssignRoom(level, slot, roomType, nullptr, roomFactory, &componentFactory);
			}
			continue;
		}
		Component* component = getOrCreateComponent(key);
		if (!component) continue;
		for (auto& [level, slot, roomType] : entries) {
			AssignRoom(level, slot, roomType, component, roomFactory);
		}
	}
	for (auto& [key, entries] : mod->rows) {
		if (key.first.empty()) {
			for (auto& [level, slot, roomType, acreage] : entries) {
				ArrangeRow(level, slot, roomType, acreage, nullptr, roomFactory, "", &componentFactory);
			}
			continue;
		}
		Component* component = getOrCreateComponent(key);
		if (!component) continue;
		for (auto& [level, slot, roomType, acreage] : entries) {
			ArrangeRow(level, slot, roomType, acreage, component, roomFactory);
		}
	}
	// ArrangeRowEach：切出的每个Room各自独立一个Component(componentType为""时用房间自己声明的)。
	for (auto& [level, slot, roomType, acreage, componentType] : mod->eachRows) {
		ArrangeRow(level, slot, roomType, acreage, nullptr, roomFactory, componentType, &componentFactory);
	}
	// 按tag分配(AssignRoomTag/ArrangeRowTag)：每个槽位/每间各自加权随机挑房间类型，没候选退化成fallbackRoom。
	// 给了component就按(component,id)和上面的同key分组共用实例，否则用抽到的房间自己的component。
	for (const RoomTagSpec& spec : mod->tagSingles) {
		const string roomType = PickTaggedRoom(spec.tag, spec.fallbackRoom, roomFactory);
		Component* component = spec.component.empty() ? nullptr : getOrCreateComponent({ spec.component, spec.id });
		if (!spec.component.empty() && !component) continue;
		AssignRoom(spec.level, spec.slot, roomType, component, roomFactory, &componentFactory);
		auto levelIt = singleRoomBySlot.find(spec.level);
		if (levelIt != singleRoomBySlot.end()) {
			auto roomIt = levelIt->second.find(spec.slot);
			if (roomIt != levelIt->second.end() && roomIt->second) roomIt->second->SetTag(spec.tag);
		}
	}
	for (const RoomTagSpec& spec : mod->tagRows) {
		Component* component = spec.component.empty() ? nullptr : getOrCreateComponent({ spec.component, spec.id });
		if (!spec.component.empty() && !component) continue;
		ArrangeRow(spec.level, spec.slot, "", spec.acreage, component, roomFactory, "", &componentFactory, &spec);
	}

	// 从这里开始会分配导航节点/连接。它们还没交给Map，Layout中途抛异常时由这里全部释放；
	// 离开函数后归调用方的BuildingNavResult(随后交Map)所有。
	try {
		// 每个Room自己中心点的导航锚点，供BuildPedestrianNavigation()里"single"/"row"类型的
		// 导航端点引用。不做ConfigRoom/PlacePivots——那些依赖furniture/pivots，还没有迁移。
		for (Room* room : rooms) {
			auto [wx, wy] = LocalToWorld(room->GetPosX(), room->GetPosY());
			float z = GetFloorWorldZ(room->GetLayer());
			room->SetNavigationNode(new Node("building", wx, wy, z));
		}

		BuildParkingSlots();
		BuildAssignedFurniture();

		BuildPedestrianNavigation(library, resolvedDirection, navOut);
		BuildVehicleNavigation(library, resolvedDirection, navOut);
	} catch (...) {
		unordered_set<Node*> nodes;
		unordered_set<Connection*> connections;
		for (const vector<Node*>* list : { &navOut.nodes, &navOut.vehicleNodes, &navOut.outsideNodes,
			&navOut.vehicleEntranceNodes, &navOut.vehicleExitNodes }) {
			for (Node* node : *list) nodes.insert(node);
		}
		for (const vector<Connection*>* list : { &navOut.connections, &navOut.vehicleConnections }) {
			for (Connection* connection : *list) connections.insert(connection);
		}
		for (Room* room : rooms) {
			if (room->GetNavigationNode()) nodes.insert(room->GetNavigationNode());
			for (ParkingSlot* slot : room->GetParkingSlots()) if (slot && slot->navigationNode) nodes.insert(slot->navigationNode);
			room->SetNavigationNode(nullptr);
			for (ParkingSlot* slot : room->GetParkingSlots()) if (slot) slot->navigationNode = nullptr;
		}
		for (Connection* connection : connections) delete connection;
		for (Node* node : nodes) delete node;
		navOut = BuildingNavResult{};
		throw;
	}
}

void Building::BuildAssignedFurniture() {
	// 位置/yaw按face=2(模板原样)定义，和自定义模型(decorations)同一套换算；z从这一层的地板起算。
	// 只读遍历mod的容器，字符串在Core这一侧拷贝(跨DLL分配器)。
	const float degToRad = 3.14159265358979323846f / 180.f;
	const int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	const float faceYawDegrees = BuildingLayoutLibrary::FaceYawDegrees(face);
	for (auto& [key, specs] : mod->furniture) {
		const int level = key.first, slot = key.second;
		auto levelIt = singleRoomBySlot.find(level);
		if (levelIt == singleRoomBySlot.end()) continue;
		auto roomIt = levelIt->second.find(slot);
		if (roomIt == levelIt->second.end()) continue;
		Room* room = roomIt->second;
		const float baseZ = GetFloorWorldZ(level);
		for (const BuildingFurnitureSpec& spec : specs) {
			PointParams p = BuildingLayoutLibrary::InversePoint(spec.position, face);
			auto [worldX, worldY] = LocalToWorld(p[0] * bodySizeX + p[1], p[2] * bodySizeY + p[3]);
			const float yaw = GetRotation() + (faceYawDegrees + spec.yaw) * degToRad;
			DecorationInstance instance;
			instance.assetPath = spec.assetPath;
			instance.animPath = spec.animPath;
			instance.x = worldX; instance.y = worldY; instance.z = baseZ + spec.z;
			instance.yaw = yaw;
			instance.scaleX = spec.scaleX; instance.scaleY = spec.scaleY; instance.scaleZ = spec.scaleZ;
			room->AddFurniture(instance);
		}
	}
	for (auto& [key, specs] : mod->assets) {
		const int level = key.first, slot = key.second;
		auto levelIt = singleRoomBySlot.find(level);
		if (levelIt == singleRoomBySlot.end()) continue;
		auto roomIt = levelIt->second.find(slot);
		if (roomIt == levelIt->second.end()) continue;
		Room* room = roomIt->second;
		const float baseZ = GetFloorWorldZ(level);
		for (const BuildingAssetSpec& spec : specs) {
			PointParams p = BuildingLayoutLibrary::InversePoint(spec.position, face);
			auto [worldX, worldY] = LocalToWorld(p[0] * bodySizeX + p[1], p[2] * bodySizeY + p[3]);
			Room::AssignedAsset assigned;
			assigned.assetType = spec.assetType;
			assigned.x = worldX;
			assigned.y = worldY;
			assigned.z = baseZ + spec.z;
			assigned.yawDegrees = (GetRotation() + (faceYawDegrees + spec.yaw) * degToRad) / degToRad;
			room->AddAssignedAsset(std::move(assigned));
		}
	}
}

bool Building::ComputeOpenAir(const Room& room) const {
	const int level = room.GetLayer();
	const float x = room.GetPosX(), y = room.GetPosY();
	auto covers = [&](const Quad& quad) {
		return x > quad.GetLeft() && x < quad.GetRight() && y > quad.GetBottom() && y < quad.GetTop();
		};
	// 外壳由成品模型代替的楼层(buildShell=false)：模型有没有顶Core不知道，按室内算。
	auto spec = floorSpecs.find(level);
	if (spec != floorSpecs.end() && !spec->second.assets.buildShell) return false;
	for (int upper = level; upper < layers; upper++) {
		const Floor* floor = GetFloor(upper);
		if (!floor) continue;
		for (const Ceiling& ceiling : floor->GetCeilings()) if (covers(ceiling)) return false;
		if (upper == level) continue;
		for (const Ground& ground : floor->GetGrounds()) if (covers(ground)) return false;
	}
	return true;
}

vector<array<float, 4>> Building::CollectRoomObstacles(const Room& room) const {
	vector<array<float, 4>> result;
	const float x0 = room.GetPosX() - room.GetSizeX() * 0.5f, x1 = room.GetPosX() + room.GetSizeX() * 0.5f;
	const float y0 = room.GetPosY() - room.GetSizeY() * 0.5f, y1 = room.GetPosY() + room.GetSizeY() * 0.5f;
	const float kTouch = 0.01f; // 只是贴着边(10cm以内)的不算伸进房间
	auto add = [&](const auto& quads) {
		for (const Quad& quad : quads) {
			const float left = std::max(x0, quad.GetPosX() - quad.GetSizeX() * 0.5f), right = std::min(x1, quad.GetPosX() + quad.GetSizeX() * 0.5f);
			const float bottom = std::max(y0, quad.GetPosY() - quad.GetSizeY() * 0.5f), top = std::min(y1, quad.GetPosY() + quad.GetSizeY() * 0.5f);
			if (right - left > kTouch && top - bottom > kTouch) result.push_back({ left, bottom, right, top });
		}
		};
	if (const Floor* floor = GetFloor(room.GetLayer())) {
		add(floor->GetStairs());
		add(floor->GetElevators());
		add(floor->GetRamps());
		add(floor->GetCorridors());
		add(floor->GetHatches());
		add(floor->GetParkings());
	}
	// 下一层的楼梯/坡道在这一层的地板上开着洞。
	if (const Floor* below = GetFloor(room.GetLayer() - 1)) {
		add(below->GetStairs());
		add(below->GetRamps());
	}
	return result;
}

void Building::BuildParkingSlots() {
	for (auto& [key, specs] : mod->parkings) {
		int level = key.first, slot = key.second;
		auto levelIt = singleRoomBySlot.find(level);
		if (levelIt == singleRoomBySlot.end()) continue;
		auto roomIt = levelIt->second.find(slot);
		if (roomIt == levelIt->second.end()) continue;
		Room* room = roomIt->second;
		int idx = basements + level;
		if (idx < 0 || idx >= static_cast<int>(floors.size())) continue;
		const vector<Parking>& parkings = floors[idx].GetParkings();
		float z = GetFloorWorldZ(level);

		for (const ParkingSlotSpec& spec : specs) {
			if (spec.parkingIndex < 0 || spec.parkingIndex >= static_cast<int>(parkings.size())) continue;
			if (spec.spacing == 0.f) continue;
			const bool wholeRect = spec.spacing < 0.f; // 负数(约定-1)：整个矩形就是一个车位，不按宽度切
			const Parking& parking = parkings[spec.parkingIndex];

			// 沿垂直开口朝向的轴切：开口朝W/E时车位沿Y并排、深度沿X，N/S反之。车位数向下取整，
			// 所以实际车位宽度>=spacing。
			int dir = parking.GetDirection();
			bool splitAlongY = (dir == FACE_WEST || dir == FACE_EAST);
			float length = splitAlongY ? parking.GetSizeY() : parking.GetSizeX();
			float depth = splitAlongY ? parking.GetSizeX() : parking.GetSizeY();
			int count = wholeRect ? 1 : static_cast<int>(floorf(length / spec.spacing + 1e-4f));
			if (count < 1) continue;
			float width = length / count;

			for (int i = 0; i < count; i++) {
				ParkingSlot slotData;
				if (splitAlongY) {
					slotData.centerX = parking.GetPosX();
					slotData.centerY = parking.GetBottom() + width * (i + 0.5f);
				} else {
					slotData.centerX = parking.GetLeft() + width * (i + 0.5f);
					slotData.centerY = parking.GetPosY();
				}
				slotData.halfWidth = width * 0.5f;
				slotData.halfDepth = depth * 0.5f;
				slotData.direction = dir;
				slotData.categories = spec.categories;
				slotData.stocked = spec.stocked;
				slotData.offRoad = spec.offRoad;
				auto [wx, wy] = LocalToWorld(slotData.centerX, slotData.centerY);
				auto node = make_unique<Node>("building", wx, wy, z);
				slotData.navigationNode = node.get();
				ParkingSlot* created = room->AddParkingSlot(slotData);
				parkingSlotsByRect[level][spec.parkingIndex].push_back(created);
				node.release();
			}
		}
	}
}

void Building::ReadFloor(int level, int face, const string& templateName, const BuildingLayoutLibrary& library) {
	int idx = basements + level;
	if (idx < 0 || idx >= static_cast<int>(floors.size())) return;

	float width = bodySizeX, height = bodySizeY;
	Floor floor(level, width, height);

	// 每个面按mod登记的标签->材质表抄上材质，没有标签或没登记就留空(渲染层退回这一层的默认材质)。
	auto resolveStyle = [&](SurfaceStyle& style) {
		for (int side = 0; side < SURFACE_SIDE_COUNT; side++) {
			style.materials[side] = 0;
			if (!style.tags[side] || !mod) continue;
			auto found = mod->surfaceMaterials.find(style.GetTag(side));
			if (found != mod->surfaceMaterials.end()) style.materials[side] = SurfaceNames::Intern(found->second);
		}
		};
	auto resolveWalls = [&](auto& element) {
		for (int dir = 0; dir < 4; dir++) resolveStyle(element.MutableWallStyle(dir));
		};
	for (Stair stair : library.GetStairs(templateName, face)) {
		stair.InstanciateQuad(width, height);
		resolveWalls(stair);
		floor.AddStair(stair);
	}
	for (Elevator elevator : library.GetElevators(templateName, face)) {
		elevator.InstanciateQuad(width, height);
		resolveWalls(elevator);
		floor.AddElevator(elevator);
	}
	for (Ramp ramp : library.GetRamps(templateName, face)) {
		ramp.InstanciateQuad(width, height);
		resolveWalls(ramp);
		floor.AddRamp(ramp);
	}
	for (Ceiling ceiling : library.GetCeilings(templateName, face)) {
		ceiling.InstanciateQuad(width, height);
		resolveStyle(ceiling.MutableStyle());
		floor.AddCeiling(ceiling);
	}
	for (Ground ground : library.GetGrounds(templateName, face)) {
		ground.InstanciateQuad(width, height);
		resolveStyle(ground.MutableStyle());
		floor.AddGround(ground);
	}
	for (Corridor corridor : library.GetCorridors(templateName, face)) {
		corridor.InstanciateQuad(width, height);
		resolveWalls(corridor);
		floor.AddCorridor(corridor);
	}
	for (Single single : library.GetSingles(templateName, face)) {
		single.InstanciateQuad(width, height);
		resolveWalls(single);
		floor.AddSingle(single);
	}
	for (Row row : library.GetRows(templateName, face)) {
		row.InstanciateQuad(width, height);
		resolveWalls(row);
		floor.AddRow(row);
	}
	for (Hatch hatch : library.GetHatches(templateName, face)) {
		hatch.InstanciateQuad(width, height);
		floor.AddHatch(hatch);
	}
	for (Parking parking : library.GetParkings(templateName, face)) {
		parking.InstanciateQuad(width, height);
		floor.AddParking(parking);
	}

	floors[idx] = std::move(floor);
}

void Building::AssignRoom(int level, int slot, const string& roomType, Component* component, RoomFactory& roomFactory,
	ComponentFactory* componentFactory) {
	int idx = basements + level;
	if (idx < 0 || idx >= static_cast<int>(floors.size())) return;
	const vector<Single>& singles = floors[idx].GetSingles();
	if (slot < 0 || slot >= static_cast<int>(singles.size())) return;
	// 没给component：槽位确认有效之后再按房间自己声明的component建，免得留下没有房间的空Component。
	if (!component) {
		if (!componentFactory) return;
		component = ResolveRoomComponent(roomType, level, slot, roomFactory, *componentFactory);
	}

	RoomMod* roomMod = roomFactory.CreateRoom(roomType);
	if (!roomMod) return;
	auto room = make_unique<Room>(&roomFactory, roomMod, this, component, level);

	const Single& single = singles[slot];
	room->SetPosition(single.GetPosX(), single.GetPosY(), single.GetSizeX(), single.GetSizeY());
	room->SetDirection(single.GetDirection());
	room->SetDoors(single.GetDoors(), single.GetDoorTags());
	room->SetWindows(single.GetWindows(), single.GetWindowTags());
	for (int dir = 0; dir < 4; dir++) room->SetWallStyle(dir, single.GetWallStyle(dir));
	room->SetNumber(level, floors[idx].AssignNumber());
	room->SetOpenAir(ComputeOpenAir(*room));
	room->LayoutFurniture();
	ApplyRoomSurfaces(*room);
	component->AddRoom(room.get());

	rooms.push_back(room.get());
	Room* rawRoom = room.release();
	singleRoomBySlot[level][slot] = rawRoom;
}

void Building::ArrangeRow(int level, int slot, const string& roomType, float acreage, Component* component,
	RoomFactory& roomFactory, const string& componentType, ComponentFactory* componentFactory, const RoomTagSpec* tagSpec) {
	int idx = basements + level;
	if (idx < 0 || idx >= static_cast<int>(floors.size())) return;
	const vector<Row>& rowList = floors[idx].GetRows();
	if (slot < 0 || slot >= static_cast<int>(rowList.size())) return;
	const Row& row = rowList[slot];

	if (acreage <= 0.f) return;
	float num = row.GetAcreage() / acreage;
	if (num < 1.f || num - static_cast<int>(num) >= 0.5f) num += 1.f;
	int count = std::max(1, static_cast<int>(num));

	bool alongY = (row.GetDirection() == FACE_WEST || row.GetDirection() == FACE_EAST);
	float div = alongY ? row.GetSizeY() / count : row.GetSizeX() / count;

	for (int i = 0; i < count; i++) {
		// 按tag分配时每间各自抽一次房间类型。
		const string pieceType = tagSpec ? PickTaggedRoom(tagSpec->tag, tagSpec->fallbackRoom, roomFactory) : roomType;
		Component* owner = component;
		if (!owner) {
			if (!componentFactory) return;
			if (componentType.empty()) {
				owner = ResolveRoomComponent(pieceType, level, slot, roomFactory, *componentFactory);
			}
			else {
				ComponentMod* componentMod = componentFactory->CreateComponent(componentType);
				if (!componentMod) continue;
				auto created = make_unique<Component>(componentFactory, componentMod, this);
				owner = created.get();
				components.push_back(owner);
				created.release();
			}
		}
		RoomMod* roomMod = roomFactory.CreateRoom(pieceType);
		if (!roomMod) continue;
		auto room = make_unique<Room>(&roomFactory, roomMod, this, owner, level);

		if (alongY) {
			room->SetVertices(row.GetLeft(), row.GetBottom() + div * i, row.GetRight(), row.GetBottom() + div * (i + 1));
		} else {
			room->SetVertices(row.GetLeft() + div * i, row.GetBottom(), row.GetLeft() + div * (i + 1), row.GetTop());
		}
		room->SetDirection(row.GetDirection());
		room->SetDoors(row.GetDoors(), row.GetDoorTags());
		room->SetWindows(row.GetWindows(), row.GetWindowTags());
		// 落在联排外边界上的墙原样继承；房间之间的隔墙六个面都用对面那堵外墙朝屋里一侧的样式(两间共用，没有朝外的面)。
		for (int dir = 0; dir < 4; dir++) {
			bool outer;
			if (alongY) outer = (dir == FACE_WEST || dir == FACE_EAST) || (dir == FACE_NORTH && i == 0) || (dir == FACE_SOUTH && i == count - 1);
			else outer = (dir == FACE_NORTH || dir == FACE_SOUTH) || (dir == FACE_WEST && i == 0) || (dir == FACE_EAST && i == count - 1);
			SurfaceStyle style = row.GetWallStyle(dir);
			if (!outer) {
				const int inner = OppositeFace(dir);
				for (int side = 0; side < SURFACE_SIDE_COUNT; side++) {
					style.tags[side] = style.tags[inner];
					style.materials[side] = style.materials[inner];
				}
			}
			room->SetWallStyle(dir, style);
		}
		room->SetNumber(level, floors[idx].AssignNumber());
		if (tagSpec) room->SetTag(tagSpec->tag);
		room->SetOpenAir(ComputeOpenAir(*room));
		room->LayoutFurniture();
		ApplyRoomSurfaces(*room);
		owner->AddRoom(room.get());

		rooms.push_back(room.get());
		Room* rawRoom = room.release();
		rowRoomBySlot[level][slot].push_back(rawRoom);
	}
}

void Building::ApplyRoomSurfaces(Room& room) {
	const RoomMod* roomMod = room.GetMod();
	const int idx = basements + room.GetLayer();
	if (!roomMod || idx < 0 || idx >= static_cast<int>(floors.size())) return;
	const string& wall = roomMod->surfaceMaterials[ROOM_SURFACE_WALL];
	if (!wall.empty()) {
		for (int dir = 0; dir < 4; dir++) {
			SurfaceStyle style = room.GetWallStyle(dir);
			style.OverrideLike(OppositeFace(dir), wall);
			room.SetWallStyle(dir, style);
		}
	}
	const string& ground = roomMod->surfaceMaterials[ROOM_SURFACE_FLOOR];
	if (!ground.empty()) floors[idx].OverrideGround(room, ground);
	const string& ceiling = roomMod->surfaceMaterials[ROOM_SURFACE_CEILING];
	if (!ceiling.empty()) floors[idx].OverrideCeiling(room, ceiling);
}

Component* Building::ResolveRoomComponent(const string& roomType, int level, int slot,
	RoomFactory& roomFactory, ComponentFactory& componentFactory) {
	const string componentType = roomFactory.GetComponent(roomType);
	if (componentType.empty()) {
		THROW_EXCEPTION(ModException, "Building " + name + " assigns room " + roomType + " (level " + to_string(level) +
			", slot " + to_string(slot) + ") without a component, but the room declares no component of its own.\n");
	}
	ComponentMod* componentMod = componentFactory.CreateComponent(componentType);
	if (!componentMod) {
		THROW_EXCEPTION(ModException, "Room " + roomType + " declares component " + componentType +
			", which is not enabled (building " + name + ", level " + to_string(level) + ", slot " + to_string(slot) + ").\n");
	}
	Component* component = new Component(&componentFactory, componentMod, this);
	auto guard = unique_ptr<Component>(component);
	components.push_back(component);
	guard.release();
	return component;
}

string Building::PickTaggedRoom(const string& tag, const string& fallbackRoom, const RoomFactory& roomFactory) {
	// 同Map::PickRandomBuildingId的加权随机：候选已按id排序，同一随机流下结果可复现。
	vector<pair<string, float>> candidates = roomFactory.GetTagCandidates(tag);
	float total = 0.f;
	for (auto& [id, weight] : candidates) {
		weight = ClampModWeight(weight, "room", id, "tag " + tag);
		total += weight;
	}
	if (candidates.empty() || total <= 0.f) {
		if (!roomFactory.CheckRegistered(fallbackRoom)) {
			THROW_EXCEPTION(ModException, "No enabled room has tag '" + tag + "' and the fallback room '" + fallbackRoom +
				"' is not enabled either.\n");
		}
		return fallbackRoom;
	}
	float pick = static_cast<float>(GetRandom(10000)) / 10000.f * total;
	float acc = 0.f;
	for (const auto& [id, weight] : candidates) {
		acc += weight;
		if (pick < acc) return id;
	}
	return candidates.back().first;
}

namespace {
	// 一面墙上的开口沿墙的范围(从这面墙的起点量，地图单位)裁到[0, 墙长]；specOf给出某个标签的门规格(nullptr=不改尺寸)，
	// 规格的fixedWidth>0改洞宽，fixedHeight>0把开到地面的洞改成从地板起这么高。
	// 墙长和BuildDoorsForElement/ComputeDoorFaces一致：西/东墙沿Y(元素的sizeY)，北/南墙沿X(sizeX)。
	// floorHeight：所在楼层层高，洞口从天花板往下量的那一端算出来是负的(洞顶高过天花板，比如4米的门洞在3.5米的地下室)就裁到天花板。
	void FitHoles(WallHole& holes, const DoorTags& tags, float sizeX, float sizeY, float floorHeight, const std::function<const DoorSpec*(const string&)>& specOf) {
		for (auto& [dir, list] : holes) {
			if (dir < 0 || dir >= 4) continue;
			const float span = (dir == FACE_WEST || dir == FACE_EAST) ? sizeY : sizeX;
			if (span <= 0.f) continue;
			auto tagIt = tags.find(dir);
			for (size_t i = 0; i < list.size(); i++) {
				RectParams& p = list[i];
				const float a = p[0] * span + p[1], b = p[4] * span + p[5];
				float lo = min(a, b), hi = max(a, b);
				const string tag = (tagIt != tags.end() && i < tagIt->second.size()) ? tagIt->second[i] : string();
				const DoorSpec* spec = (!tag.empty() && specOf) ? specOf(tag) : nullptr;
				const float fixed = spec ? spec->fixedWidth : 0.f;
				// 高度：y是从天花板往下量的(p[2]*层高+p[3])，开到地面的那一端是(1,0)；另一端改成(1,-fixedHeight)。
				if (spec && spec->fixedHeight > 0.f) {
					if (fabsf(p[6] - 1.f) < 1e-6f && fabsf(p[7]) < 1e-6f) { p[2] = 1.f; p[3] = -spec->fixedHeight; }
					else if (fabsf(p[2] - 1.f) < 1e-6f && fabsf(p[3]) < 1e-6f) { p[6] = 1.f; p[7] = -spec->fixedHeight; }
				}
				if (floorHeight > 0.f) {
					if (p[2] * floorHeight + p[3] < 0.f) { p[2] = 0.f; p[3] = 0.f; }
					if (p[6] * floorHeight + p[7] < 0.f) { p[6] = 0.f; p[7] = 0.f; }
				}
				if (fixed > 0.f) {
					const float center = (lo + hi) * 0.5f;
					lo = center - fixed * 0.5f;
					hi = center + fixed * 0.5f;
				}
				const float width = min(hi - lo, span);
				if (lo < 0.f) { lo = 0.f; hi = width; }
				if (hi > span) { hi = span; lo = span - width; }
				if (fabsf(lo - min(a, b)) < 1e-5f && fabsf(hi - max(a, b)) < 1e-5f) continue; // 原样就在墙内
				const bool flip = a > b;
				p[0] = 0.f; p[1] = flip ? hi : lo;
				p[4] = 0.f; p[5] = flip ? lo : hi;
			}
		}
	}
}

void Building::FitOpenings() {
	auto fixedOf = [](const unordered_map<string, DoorSpec>* specs, const unordered_map<string, DoorSpec>* fallback) {
		return [specs, fallback](const string& tag) -> const DoorSpec* {
			const DoorSpec* spec = specs ? ResolveDoorSpec(*specs, tag) : nullptr;
			if (!spec && fallback) spec = ResolveDoorSpec(*fallback, tag);
			return spec;
		};
	};
	const std::function<const DoorSpec*(const string&)> none;
	auto heightOf = [this](int level) {
		const int index = basements + level;
		return (index >= 0 && index < static_cast<int>(floorHeights.size())) ? floorHeights[index] : 0.f;
	};
	for (Floor& floor : floors) {
		const float height = heightOf(floor.GetLevel());
		for (Corridor& corridor : floor.corridors) {
			FitHoles(corridor.doors, corridor.doorTags, corridor.GetSizeX(), corridor.GetSizeY(), height, fixedOf(&mod->doorSpecs, nullptr));
			FitHoles(corridor.windows, corridor.windowTags, corridor.GetSizeX(), corridor.GetSizeY(), height, none);
		}
	}
	for (Room* room : rooms) {
		WallHole doors = room->GetDoors(), windows = room->GetWindows();
		const float height = heightOf(room->GetLayer());
		FitHoles(doors, room->GetDoorTags(), room->GetSizeX(), room->GetSizeY(), height, fixedOf(&room->GetMod()->doorSpecs, &mod->doorSpecs));
		FitHoles(windows, room->GetWindowTags(), room->GetSizeX(), room->GetSizeY(), height, none);
		room->SetDoors(std::move(doors), room->GetDoorTags());
		room->SetWindows(std::move(windows), room->GetWindowTags());
	}
}

void Building::BuildWindows() {
	windowInstances.clear();
	windowRooms.clear();
	windowBroken.clear();
	if (mod->windowSpecs.empty()) return;
	constexpr float kWallInset = 0.0025f; // 墙体中心比元素边线往里偏2.5厘米(见BuildingElement.cpp的墙体偏移)
	auto build = [&](const WallHole& holes, const DoorTags& tags, float centerX, float centerY, float sizeX, float sizeY, int level, int roomIndex) {
		int idx = basements + level;
		if (idx < 0 || idx >= static_cast<int>(floorHeights.size())) return;
		float floorHeight = floorHeights[idx];
		float floorBaseZ = GetFloorWorldZ(level);
		array<DoorFaceInfo, 4> faces = ComputeDoorFaces(centerX, centerY, sizeX, sizeY);
		for (const auto& [dir, positions] : holes) {
			if (dir < 0 || dir >= 4) continue;
			const DoorFaceInfo& face = faces[dir];
			auto tagIt = tags.find(dir);
			for (size_t i = 0; i < positions.size(); i++) {
				if (tagIt == tags.end() || i >= tagIt->second.size() || tagIt->second[i].empty()) continue;
				auto specIt = mod->windowSpecs.find(tagIt->second[i]);
				if (specIt == mod->windowSpecs.end() || specIt->second.mesh.empty()) continue;
				const WindowSpec& spec = specIt->second;
				if (spec.width <= 0.f || spec.height <= 0.f) continue;
				const RectParams& p = positions[i];
				float x1 = p[0] * face.horizSpan + p[1], x2 = p[4] * face.horizSpan + p[5];
				float y1 = p[2] * floorHeight + p[3], y2 = p[6] * floorHeight + p[7];
				float width = fabsf(x2 - x1), height = fabsf(y2 - y1);
				if (width <= 0.001f || height <= 0.001f) continue;
				// 可拼接的模数沿墙均分；否则一块撑满。
				int count = spec.tile ? max(1, static_cast<int>(roundf(width / spec.width))) : 1;
				float each = width / count;
				// 窗的中心在墙体厚度的中线上：从元素边线沿外法线往回(往元素里)退kWallInset。
				float normalX = cosf(face.normalYaw), normalY = sinf(face.normalYaw);
				for (int k = 0; k < count; k++) {
					float along = face.horizBase + min(x1, x2) + each * (k + 0.5f);
					float localX = (face.alongY ? face.acrossFixed : along) - normalX * kWallInset;
					float localY = (face.alongY ? along : face.acrossFixed) - normalY * kWallInset;
					pair<float, float> world = LocalToWorld(localX, localY);
					DecorationInstance window;
					window.assetPath = spec.mesh;
					window.outdoor = true;
					window.x = world.first;
					window.y = world.second;
					window.z = floorBaseZ + (floorHeight - max(y1, y2));
					// 网格的X沿墙，室外一侧是网格的-Y(资产导入时Y取反)：让它对着外法线。
					window.yaw = face.normalYaw + GetRotation() + kPi * 0.5f;
					window.scaleX = each / spec.width;
					window.scaleZ = height / spec.height;
					windowInstances.push_back(window);
					windowRooms.push_back(roomIndex);
				}
			}
		}
	};
	for (Floor& floor : floors) {
		for (const Corridor& corridor : floor.GetCorridors()) {
			build(corridor.GetWindows(), corridor.GetWindowTags(), corridor.GetPosX(), corridor.GetPosY(), corridor.GetSizeX(), corridor.GetSizeY(), floor.GetLevel(), -1);
		}
	}
	for (size_t i = 0; i < rooms.size(); i++) {
		const Room* room = rooms[i];
		build(room->GetWindows(), room->GetWindowTags(), room->GetPosX(), room->GetPosY(), room->GetSizeX(), room->GetSizeY(), room->GetLayer(), static_cast<int>(i));
	}
}

void Building::SetWindowBroken(size_t index, bool broken) {
	if (index >= windowInstances.size()) return;
	if (windowBroken.size() < windowInstances.size()) windowBroken.resize(windowInstances.size(), 0);
	windowBroken[index] = broken ? 1 : 0;
}

Room* Building::GetWindowRoom(size_t index) const {
	const int room = index < windowRooms.size() ? windowRooms[index] : -1;
	return room >= 0 && room < static_cast<int>(rooms.size()) ? rooms[room] : nullptr;
}

void Building::BuildDoors(Map& map) {
	FitOpenings();  // 门窗洞口先裁到墙内、门按固定宽度改好(BuildWindows和下面放门都用改过的)
	BuildWindows(); // 窗和门一样要等房间都分好
	for (Floor& floor : floors) {
		int level = floor.GetLevel();
		int idx = basements + level;
		if (idx < 0 || idx >= static_cast<int>(floorHeights.size())) continue;
		float floorHeight = floorHeights[idx];
		float floorBaseZ = GetFloorWorldZ(level); // 门的z是世界高度

		for (const Corridor& corridor : floor.GetCorridors()) {
			BuildDoorsForElement(map, corridor.GetDoors(), corridor.GetDoorTags(), mod->doorSpecs,
				corridor.GetPosX(), corridor.GetPosY(), corridor.GetSizeX(), corridor.GetSizeY(),
				floorHeight, floorBaseZ, level, DOOR_KIND_BUILDING, nullptr, this, nullptr, doorEntities);
		}
	}

	for (Room* room : rooms) {
		int level = room->GetLayer();
		int idx = basements + level;
		if (idx < 0 || idx >= static_cast<int>(floorHeights.size())) continue;
		float floorHeight = floorHeights[idx];
		float floorBaseZ = GetFloorWorldZ(level); // 门的z是世界高度

		vector<Door*> roomDoors;
		// 这一组在挂到Room之前由局部守卫持有：建到一半或挂到一半抛异常时，已经建好的门也要释放。
		struct RoomDoorsGuard {
			vector<Door*>& doors;
			~RoomDoorsGuard() { for (Door* door : doors) delete door; }
		} roomDoorsGuard{ roomDoors };
		BuildDoorsForElement(map, room->GetDoors(), room->GetDoorTags(), room->GetMod()->doorSpecs,
			room->GetPosX(), room->GetPosY(), room->GetSizeX(), room->GetSizeY(),
			floorHeight, floorBaseZ, level, DOOR_KIND_ROOM, nullptr, this, room, roomDoors, &mod->doorSpecs);
		while (!roomDoors.empty()) {
			Door* door = roomDoors.back();
			room->AddDoorEntity(door); // 成功交给Room后才从守卫里摘掉
			roomDoors.pop_back();
		}
	}
}

const vector<Door*>& Building::GetDoorEntities() const { return doorEntities; }

void Building::BuildElevators(Map& map) {
	int floorCount = static_cast<int>(floorHeights.size());
	for (size_t i = 0; i < elevators.size(); i++) {
		const ElevatorSpec& spec = elevators[i];
		int minIdx = basements + spec.minFloor, maxIdx = basements + spec.maxFloor;
		if (spec.minFloor > spec.maxFloor || minIdx < 0 || maxIdx >= floorCount) {
			debugf(DebugLevel::Warning, "elevator spec %d of building %s has invalid floor range [%d,%d], skipped.\n",
				static_cast<int>(i), name.c_str(), spec.minFloor, spec.maxFloor);
			continue;
		}
		// 同一口井里楼层范围重叠的两台电梯会撞在一起，后一条跳过。
		bool overlapped = false;
		for (const ElevatorCabin* other : elevatorCabins) {
			if (other->GetShaftIndex() == spec.shaftIndex &&
				spec.minFloor <= other->GetMaxLevel() && other->GetMinLevel() <= spec.maxFloor) {
				overlapped = true;
				break;
			}
		}
		if (overlapped) {
			debugf(DebugLevel::Warning, "elevator spec %d of building %s overlaps another elevator in shaft %d, skipped.\n",
				static_cast<int>(i), name.c_str(), spec.shaftIndex);
			continue;
		}
		// 轿厢和门口成对创建、互相关联，编号n按这栋楼已建的电梯数+1(两个交互名共用同一个n)。
		int number = static_cast<int>(elevatorCabins.size()) + 1;
		unique_ptr<ElevatorCabin> cabin(map.CreateElevatorCabin(this, static_cast<int>(i), number, spec));
		unique_ptr<ElevatorFront> front(map.CreateElevatorFront(this, static_cast<int>(i), number, spec));
		cabin->SetFront(front.get());
		front->SetCabin(cabin.get());
		elevatorCabins.push_back(cabin.get());
		cabin.release(); // 建筑从这一行起拥有轿厢
		elevatorFronts.push_back(front.get());
		front.release();
	}
}

const vector<ElevatorCabin*>& Building::GetElevatorCabins() const { return elevatorCabins; }
const vector<ElevatorFront*>& Building::GetElevatorFronts() const { return elevatorFronts; }

float Building::GetBodyOffsetX() const { return bodyOffsetX; }
float Building::GetBodyOffsetY() const { return bodyOffsetY; }
float Building::GetBodySizeX() const { return bodySizeX; }
float Building::GetBodySizeY() const { return bodySizeY; }
int Building::GetBasementCount() const { return basements; }
int Building::GetLayerCount() const { return layers; }
const vector<float>& Building::GetFloorHeights() const { return floorHeights; }
const string& Building::GetGapMaterialPath() const { return gapMaterialPath; }
const vector<DecorationInstance>& Building::GetDecorations() const { return decorations; }

const FloorLayoutSpec* Building::GetFloorSpec(int level) const {
	auto it = floorSpecs.find(level);
	return it != floorSpecs.end() ? &it->second : nullptr;
}
const unordered_map<int, FloorLayoutSpec>& Building::GetFloorSpecs() const { return floorSpecs; }
const vector<ElevatorSpec>& Building::GetElevators() const { return elevators; }
const string& Building::GetStationMod() const { return stationMod; }
const vector<Node*>& Building::GetOutsideNodes() const { return outsideNodes; }
void Building::SetOutsideNodes(const vector<Node*>& nodes) { outsideNodes = nodes; }
Script* Building::GetScript() const { return script; }

const Floor* Building::GetFloor(int level) const {
	int idx = basements + level;
	if (idx < 0 || idx >= static_cast<int>(floors.size())) return nullptr;
	return &floors[idx];
}
const vector<Component*>& Building::GetComponents() const { return components; }
const vector<Room*>& Building::GetRooms() const { return rooms; }

float Building::GetFloorBaseZ(int level) const {
	if (floorHeights.empty()) return 0.f;
	int idx = basements + level;
	float z = 0.f;
	if (level >= 0) {
		for (int i = basements; i < idx && i < static_cast<int>(floorHeights.size()); i++) z += floorHeights[i];
	} else {
		for (int i = idx; i < basements && i >= 0; i++) z -= floorHeights[i];
	}
	return z;
}

float Building::GetGroundZ() const {
	return parentLot ? parentLot->GetZ() : 0.f;
}

float Building::GetFloorWorldZ(int level) const {
	return GetGroundZ() + GetFloorBaseZ(level);
}

int Building::GetLevelAtZ(float worldZ) const {
	if (floorHeights.empty()) return 0;
	int lowest = -basements;
	int highest = static_cast<int>(floorHeights.size()) - basements - 1;
	// 从最底层往上：worldZ低于下一层的层底就落在当前层；低于最底层的也算最底层，一直没落下就是顶层。
	for (int level = lowest; level < highest; level++) {
		if (worldZ < GetFloorWorldZ(level + 1)) return level;
	}
	return highest;
}

pair<float, float> Building::LocalToWorld(float localX, float localY) const {
	float relX = localX - bodySizeX * 0.5f + bodyOffsetX;
	float relY = localY - bodySizeY * 0.5f + bodyOffsetY;
	float rot = GetRotation();
	float c = cosf(rot), s = sinf(rot);
	float worldX = GetPosX() + relX * c - relY * s;
	float worldY = GetPosY() + relX * s + relY * c;
	return { worldX, worldY };
}

pair<float, float> Building::WorldToLocal(float worldX, float worldY) const {
	float rot = GetRotation();
	float c = cosf(rot), s = sinf(rot);
	float dx = worldX - GetPosX(), dy = worldY - GetPosY();
	float relX = dx * c + dy * s;
	float relY = -dx * s + dy * c;
	return { relX + bodySizeX * 0.5f - bodyOffsetX, relY + bodySizeY * 0.5f - bodyOffsetY };
}

pair<float, float> Building::QuadNorthPointToLocal(const PointParams& p) const {
	int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	PointParams rotated = BuildingLayoutLibrary::InversePoint(p, face);
	return { rotated[0] * GetSizeX() + rotated[1] - GetSizeX() * 0.5f,
		rotated[2] * GetSizeY() + rotated[3] - GetSizeY() * 0.5f };
}

pair<float, float> Building::QuadLocalToWorld(float localX, float localY) const {
	float rot = GetRotation();
	float c = cosf(rot), s = sinf(rot);
	return { GetPosX() + localX * c - localY * s, GetPosY() + localX * s + localY * c };
}

float Building::GetRotation() const {
	return (parentLot ? parentLot->GetRotation() : 0.f) + relativeRotation;
}

string Building::GetAddress() const {
	if (parentZone) return parentZone->GetAddress() + " " + GetName();
	if (parentLot) return parentLot->GetAddress() + " " + GetName();
	return "";
}

Lot* Building::GetParentLot() const { return parentLot; }

void Building::SetParentLot(Lot* lot, float relativeRot) {
	parentLot = lot;
	relativeRotation = relativeRot;
}

Zone* Building::GetParentZone() const { return parentZone; }
void Building::SetParentZone(Zone* zone) { parentZone = zone; }

void Building::SetBoundaryRoad(int direction, Road* road) { boundaryRoads[direction] = road; }

Road* Building::GetBoundaryRoad(int direction) const {
	auto it = boundaryRoads.find(direction);
	return it != boundaryRoads.end() ? it->second : nullptr;
}

const unordered_map<int, Road*>& Building::GetBoundaryRoads() const { return boundaryRoads; }

Citizen* Building::GetOwner() const { return owner; }
void Building::SetOwner(Citizen* value) { owner = value; }
bool Building::GetStated() const { return stated; }
void Building::SetStated(bool value) { stated = value; }

float Building::ProjectOntoLine(float px, float py, float ax, float ay, float bx, float by) {
	float dx = bx - ax, dy = by - ay;
	float lenSq = dx * dx + dy * dy;
	if (lenSq <= 0.f) return 0.f;
	float t = ((px - ax) * dx + (py - ay) * dy) / lenSq;
	if (t < 0.f) t = 0.f;
	if (t > 1.f) t = 1.f;
	return t;
}

namespace {
	// 建筑导航图构建期间，一条"贯通线"(走廊骨架线段)的运行时状态：固定端点世界坐标缓存+
	// 沿line收集到的锚点(用于排序后串成走廊骨架)——照抄老工程LineRuntime。
	struct LineRuntime {
		bool forward = true;   // 车行导航通行方向，见NavigationLineTemplate::forward/backward
		bool backward = false;
		float beginX = 0.f, beginY = 0.f;
		float endX = 0.f, endY = 0.f;
		Node* nodeAt0 = nullptr;
		Node* nodeAt1 = nullptr;
		vector<pair<float, Node*>> anchors;
	};
}

void Building::BuildPedestrianNavigation(const BuildingLayoutLibrary& library, int inputDirection, BuildingNavResult& navOut) {
	BuildNavigationGraph(library, inputDirection, /*isVehicle=*/false,
		navOut.nodes, navOut.connections, navOut.outsideNodes, /*registerRoomNodes=*/true);
}

void Building::BuildVehicleNavigation(const BuildingLayoutLibrary& library, int inputDirection, BuildingNavResult& navOut) {
	// 车行导航不再支持"outside"端点（用entrance/exit），这份清单永远为空，只为凑BuildNavigationGraph的签名。
	vector<Node*> ignoredOutsideNodes;
	BuildNavigationGraph(library, inputDirection, /*isVehicle=*/true,
		navOut.vehicleNodes, navOut.vehicleConnections, ignoredOutsideNodes, /*registerRoomNodes=*/false,
		&navOut.vehicleEntranceNodes, &navOut.vehicleExitNodes);
}

void Building::BuildNavigationGraph(const BuildingLayoutLibrary& library, int inputDirection, bool isVehicle,
	vector<Node*>& newNodes, vector<Connection*>& newConnections, vector<Node*>& outsideNodes,
	bool registerRoomNodes, vector<Node*>* entranceNodes, vector<Node*>* exitNodes) {
	// 楼层间楼梯端点登记，留待所有楼层处理完后按相邻层贪心匹配。
	vector<tuple<int, Node*, bool>> stairEndpoints;

	for (int idx = 0; idx < static_cast<int>(floors.size()); idx++) {
		int level = idx - basements;
		const Floor& floor = floors[idx];

		auto specIt = floorSpecs.find(level);
		if (specIt == floorSpecs.end()) continue;
		const string& templateName = specIt->second.templateName;
		int face = specIt->second.face;

		const NavigationTemplate& navTemplate = isVehicle
			? library.GetVehicleNavigation(templateName, face)
			: library.GetPedestrianNavigation(templateName, face);
		if (navTemplate.nodes.empty() && navTemplate.lines.empty() && navTemplate.connections.empty()) continue;

		float floorWidth = floor.GetSizeX();
		float floorHeight = floor.GetSizeY();
		float z = GetFloorWorldZ(level);

		auto makeNode = [this](float lx, float ly, float nodeZ) -> Node* {
			auto [wx, wy] = LocalToWorld(lx, ly);
			return new Node("building", wx, wy, nodeZ);
			};
		float thisFloorHeight = idx < static_cast<int>(floorHeights.size()) ? floorHeights[idx] : 0.f;

		vector<Node*> floorFixedNodes;
		vector<pair<float, float>> floorFixedNodePositions;
		for (size_t nodeIndex = 0; nodeIndex < navTemplate.nodes.size(); nodeIndex++) {
			auto& nodeTemplate = navTemplate.nodes[nodeIndex];
			float lx = nodeTemplate.position[0] * floorWidth + nodeTemplate.position[1];
			float ly = nodeTemplate.position[2] * floorHeight + nodeTemplate.position[3];
			float heightRatio = nodeIndex < navTemplate.nodeHeights.size() ? navTemplate.nodeHeights[nodeIndex] : 0.f;
			Node* node = makeNode(lx, ly, z + heightRatio * thisFloorHeight);
			newNodes.push_back(node);
			floorFixedNodes.push_back(node);
			floorFixedNodePositions.emplace_back(lx, ly);
		}

		vector<LineRuntime> lineRuntimes(navTemplate.lines.size());
		for (size_t i = 0; i < navTemplate.lines.size(); i++) {
			auto& lineTemplate = navTemplate.lines[i];
			lineRuntimes[i].beginX = lineTemplate.begin[0] * floorWidth + lineTemplate.begin[1];
			lineRuntimes[i].beginY = lineTemplate.begin[2] * floorHeight + lineTemplate.begin[3];
			lineRuntimes[i].endX = lineTemplate.end[0] * floorWidth + lineTemplate.end[1];
			lineRuntimes[i].endY = lineTemplate.end[2] * floorHeight + lineTemplate.end[3];
			lineRuntimes[i].forward = lineTemplate.forward;
			lineRuntimes[i].backward = lineTemplate.backward;
		}

		// 加一条from->to的连接，按通行方向展开：行人导航恒定一条（Map合并时自己做成双向），
		// 车行导航forward生成from->to、backward生成to->from，都开就是双向。
		auto addConnection = [&](Node* from, Node* to, bool forward, bool backward) {
			if (!isVehicle) {
				newConnections.push_back(new Connection(*from, *to));
				return;
			}
			if (forward) newConnections.push_back(new Connection(*from, *to));
			if (backward) newConnections.push_back(new Connection(*to, *from));
		};

		auto resolveEndpoint = [&](const NavigationEndpointTemplate& endpoint) -> vector<Node*> {
			if (endpoint.type == "node") {
				if (endpoint.idx < 0 || endpoint.idx >= static_cast<int>(floorFixedNodes.size())) return {};
				return { floorFixedNodes[endpoint.idx] };
			}
			if (endpoint.type == "single") {
				auto levelIt = singleRoomBySlot.find(level);
				if (levelIt == singleRoomBySlot.end()) return {};
				auto slotIt = levelIt->second.find(endpoint.idx);
				if (slotIt == levelIt->second.end()) return {};
				return { slotIt->second->GetNavigationNode() };
			}
			if (endpoint.type == "row") {
				auto levelIt = rowRoomBySlot.find(level);
				if (levelIt == rowRoomBySlot.end()) return {};
				auto slotIt = levelIt->second.find(endpoint.idx);
				if (slotIt == levelIt->second.end()) return {};
				vector<Node*> result;
				for (Room* room : slotIt->second) result.push_back(room->GetNavigationNode());
				return result;
			}
			if (endpoint.type == "parking") {
				if (!isVehicle) return {};
				auto levelIt = parkingSlotsByRect.find(level);
				if (levelIt == parkingSlotsByRect.end()) return {};
				auto rectIt = levelIt->second.find(endpoint.idx);
				if (rectIt == levelIt->second.end()) return {};
				vector<Node*> result;
				for (ParkingSlot* parkingSlot : rectIt->second) result.push_back(parkingSlot->navigationNode);
				return result;
			}
			if (endpoint.type == "line") {
				if (endpoint.idx < 0 || endpoint.idx >= static_cast<int>(lineRuntimes.size())) return {};
				auto& line = lineRuntimes[endpoint.idx];
				if (endpoint.vertex == 0) {
					if (!line.nodeAt0) {
						line.nodeAt0 = makeNode(line.beginX, line.beginY, z);
						newNodes.push_back(line.nodeAt0);
						line.anchors.emplace_back(0.f, line.nodeAt0);
					}
					return { line.nodeAt0 };
				}
				if (endpoint.vertex == 1) {
					if (!line.nodeAt1) {
						line.nodeAt1 = makeNode(line.endX, line.endY, z);
						newNodes.push_back(line.nodeAt1);
						line.anchors.emplace_back(1.f, line.nodeAt1);
					}
					return { line.nodeAt1 };
				}
				return {};
			}
			return {};
			};

		for (auto& connTemplate : navTemplate.connections) {
			bool beginIsProjection = connTemplate.begin.type == "line" && connTemplate.begin.vertex == -1;
			bool endIsProjection = connTemplate.end.type == "line" && connTemplate.end.vertex == -1;

			// line的vertex=-1端：把对端动态投影到line上生成锚点并与其连接。
			if (beginIsProjection || endIsProjection) {
				const NavigationEndpointTemplate& lineSide = beginIsProjection ? connTemplate.begin : connTemplate.end;
				const NavigationEndpointTemplate& srcSide = beginIsProjection ? connTemplate.end : connTemplate.begin;
				if (srcSide.type == "line" && srcSide.vertex == -1) continue;
				if (lineSide.idx < 0 || lineSide.idx >= static_cast<int>(lineRuntimes.size())) continue;
				auto& line = lineRuntimes[lineSide.idx];

				float nx = 0.f, ny = 0.f;
				Node* srcNode = nullptr;
				if (srcSide.type == "node") {
					if (srcSide.idx < 0 || srcSide.idx >= static_cast<int>(floorFixedNodes.size())) continue;
					tie(nx, ny) = floorFixedNodePositions[srcSide.idx];
					srcNode = floorFixedNodes[srcSide.idx];
				} else if (srcSide.type == "line") {
					if (srcSide.idx < 0 || srcSide.idx >= static_cast<int>(lineRuntimes.size())) continue;
					auto& srcLine = lineRuntimes[srcSide.idx];
					nx = (srcSide.vertex == 0) ? srcLine.beginX : srcLine.endX;
					ny = (srcSide.vertex == 0) ? srcLine.beginY : srcLine.endY;
					vector<Node*> srcNodes = resolveEndpoint(srcSide);
					if (srcNodes.empty()) continue;
					srcNode = srcNodes[0];
				} else if (srcSide.type == "parking") {
					// 车位和row一样：每个车位把自己的中心投影到line上各生成一个锚点，再连到车位节点。
					if (!isVehicle) continue;
					auto levelIt = parkingSlotsByRect.find(level);
					if (levelIt == parkingSlotsByRect.end()) continue;
					auto rectIt = levelIt->second.find(srcSide.idx);
					if (rectIt == levelIt->second.end()) continue;
					for (ParkingSlot* parkingSlot : rectIt->second) {
						float t = ProjectOntoLine(parkingSlot->centerX, parkingSlot->centerY, line.beginX, line.beginY, line.endX, line.endY);
						float px = line.beginX + t * (line.endX - line.beginX);
						float py = line.beginY + t * (line.endY - line.beginY);
						Node* projected = makeNode(px, py, z);
						newNodes.push_back(projected);
						line.anchors.emplace_back(t, projected);
						if (beginIsProjection) addConnection(projected, parkingSlot->navigationNode, connTemplate.forward, connTemplate.backward);
						else addConnection(parkingSlot->navigationNode, projected, connTemplate.forward, connTemplate.backward);
					}
					continue;
				} else if (srcSide.type == "single" || srcSide.type == "row") {
					vector<Room*> targetRooms;
					if (srcSide.type == "single") {
						auto levelIt = singleRoomBySlot.find(level);
						if (levelIt == singleRoomBySlot.end()) continue;
						auto slotIt = levelIt->second.find(srcSide.idx);
						if (slotIt == levelIt->second.end()) continue;
						targetRooms.push_back(slotIt->second);
					} else {
						auto levelIt = rowRoomBySlot.find(level);
						if (levelIt == rowRoomBySlot.end()) continue;
						auto slotIt = levelIt->second.find(srcSide.idx);
						if (slotIt == levelIt->second.end()) continue;
						targetRooms = slotIt->second;
					}
					for (Room* room : targetRooms) {
						float t = ProjectOntoLine(room->GetPosX(), room->GetPosY(), line.beginX, line.beginY, line.endX, line.endY);
						float px = line.beginX + t * (line.endX - line.beginX);
						float py = line.beginY + t * (line.endY - line.beginY);
						Node* projected = makeNode(px, py, z);
						newNodes.push_back(projected);
						line.anchors.emplace_back(t, projected);
						// 方向按模板的begin/end：投影端是begin时 projected->room，否则 room->projected。
						if (beginIsProjection) addConnection(projected, room->GetNavigationNode(), connTemplate.forward, connTemplate.backward);
						else addConnection(room->GetNavigationNode(), projected, connTemplate.forward, connTemplate.backward);
					}
					continue;
				} else {
					continue;
				}

				float t = ProjectOntoLine(nx, ny, line.beginX, line.beginY, line.endX, line.endY);
				float px = line.beginX + t * (line.endX - line.beginX);
				float py = line.beginY + t * (line.endY - line.beginY);
				Node* projected = makeNode(px, py, z);
				newNodes.push_back(projected);
				line.anchors.emplace_back(t, projected);
				if (beginIsProjection) addConnection(projected, srcNode, connTemplate.forward, connTemplate.backward);
				else addConnection(srcNode, projected, connTemplate.forward, connTemplate.backward);
				continue;
			}

			// outside端只实例化出自己的世界坐标节点收进outsideNodes，真正接路网由Map::InitBuildings做
			// (Building访问不到Map数据)，见building.md"行人导航"。
			// entrance/exit端(仅车行导航)：不生成Connection，只把另一端node记进对应清单，方向由类型决定，
			// 同一个node可以两个都标；行人导航里出现这两个类型没有意义，忽略。
			if (connTemplate.begin.type == "entrance" || connTemplate.end.type == "entrance" ||
				connTemplate.begin.type == "exit" || connTemplate.end.type == "exit") {
				bool beginIsMarker = connTemplate.begin.type == "entrance" || connTemplate.begin.type == "exit";
				const NavigationEndpointTemplate& markerSide = beginIsMarker ? connTemplate.begin : connTemplate.end;
				const NavigationEndpointTemplate& otherSide = beginIsMarker ? connTemplate.end : connTemplate.begin;
				if (!isVehicle || !entranceNodes || !exitNodes) {
					debugf(DebugLevel::Warning, "\"%s\" endpoint is only valid in vehicleNavigation, ignored.\n", markerSide.type.c_str());
					continue;
				}
				vector<Node*> otherNodes = resolveEndpoint(otherSide);
				if (otherNodes.size() != 1 || !otherNodes[0]) continue;
				(markerSide.type == "entrance" ? entranceNodes : exitNodes)->push_back(otherNodes[0]);
				continue;
			}

			// outside端：行人导航专用，车行导航改用entrance/exit。
			if (connTemplate.begin.type == "outside" || connTemplate.end.type == "outside") {
				if (isVehicle) {
					debugf(DebugLevel::Warning, "\"outside\" endpoint is not supported in vehicleNavigation, use \"entrance\"/\"exit\". Ignored.\n");
					continue;
				}
				const NavigationEndpointTemplate& otherSide =
					connTemplate.begin.type == "outside" ? connTemplate.end : connTemplate.begin;
				vector<Node*> otherNodes = resolveEndpoint(otherSide);
				if (otherNodes.size() != 1 || !otherNodes[0]) continue;
				outsideNodes.push_back(otherNodes[0]);
				continue;
			}

			// upstair/downstair端：先登记，留待所有楼层处理完后按相邻层贪心匹配。
			if (connTemplate.begin.type == "upstair" || connTemplate.begin.type == "downstair" ||
				connTemplate.end.type == "upstair" || connTemplate.end.type == "downstair") {
				bool beginIsStair = connTemplate.begin.type == "upstair" || connTemplate.begin.type == "downstair";
				const NavigationEndpointTemplate& stairSide = beginIsStair ? connTemplate.begin : connTemplate.end;
				const NavigationEndpointTemplate& otherSide = beginIsStair ? connTemplate.end : connTemplate.begin;
				vector<Node*> otherNodes = resolveEndpoint(otherSide);
				if (otherNodes.size() != 1 || !otherNodes[0]) continue;
				stairEndpoints.emplace_back(level, otherNodes[0], stairSide.type == "upstair");
				continue;
			}

			vector<Node*> beginNodes = resolveEndpoint(connTemplate.begin);
			vector<Node*> endNodes = resolveEndpoint(connTemplate.end);
			for (Node* beginNode : beginNodes) {
				for (Node* endNode : endNodes) {
					if (!beginNode || !endNode) continue;
					addConnection(beginNode, endNode, connTemplate.forward, connTemplate.backward);
				}
			}
		}

		for (auto& line : lineRuntimes) {
			if (line.anchors.size() < 2) continue;
			// 投影t被clamp到0/1的锚点(车位/房间超出line范围)会和line端点同t：并列时端点节点排在最外侧(v0最前、v1最后)，
			// 这样超出的锚点总在端点内侧，既能从上游进、也能顺着line出去；否则会排到端点外面成为死胡同(出不来/进不去)。
			Node* endpoint0 = line.nodeAt0; Node* endpoint1 = line.nodeAt1;
			auto tieRank = [&](Node* node) { return node == endpoint0 ? -1 : (node == endpoint1 ? 1 : 0); };
			stable_sort(line.anchors.begin(), line.anchors.end(),
				[&](const pair<float, Node*>& a, const pair<float, Node*>& b) {
					if (a.first != b.first) return a.first < b.first;
					return tieRank(a.second) < tieRank(b.second);
				});
			for (size_t i = 0; i + 1 < line.anchors.size(); i++) {
				addConnection(line.anchors[i].second, line.anchors[i + 1].second, line.forward, line.backward);
			}
		}
	}

	// 相邻楼层之间按世界坐标贪心最近匹配upstair/downstair。
	unordered_map<int, vector<pair<Node*, int>>> upstairsByLevel;
	unordered_map<int, vector<pair<Node*, int>>> downstairsByLevel;
	for (int i = 0; i < static_cast<int>(stairEndpoints.size()); i++) {
		auto& [level, node, isUp] = stairEndpoints[i];
		if (isUp) upstairsByLevel[level].emplace_back(node, i);
		else downstairsByLevel[level].emplace_back(node, i);
	}
	for (auto& [level, upList] : upstairsByLevel) {
		auto downIt = downstairsByLevel.find(level + 1);
		if (downIt == downstairsByLevel.end()) continue;
		auto& downList = downIt->second;

		vector<tuple<float, int, int>> candidates;
		for (int i = 0; i < static_cast<int>(upList.size()); i++) {
			for (int j = 0; j < static_cast<int>(downList.size()); j++) {
				float dx = upList[i].first->GetX() - downList[j].first->GetX();
				float dy = upList[i].first->GetY() - downList[j].first->GetY();
				candidates.emplace_back(dx * dx + dy * dy, i, j);
			}
		}
		sort(candidates.begin(), candidates.end(),
			[](const tuple<float, int, int>& a, const tuple<float, int, int>& b) { return get<0>(a) < get<0>(b); });

		vector<bool> upUsed(upList.size(), false), downUsed(downList.size(), false);
		for (auto& [_, i, j] : candidates) {
			if (upUsed[i] || downUsed[j]) continue;
			upUsed[i] = true;
			downUsed[j] = true;
			newConnections.push_back(new Connection(*upList[i].first, *downList[j].first));
			// 上下楼的连线车行导航恒定双向（上楼下楼都能走），不受layout方向选项影响。
			if (isVehicle) newConnections.push_back(new Connection(*downList[j].first, *upList[i].first));
		}
	}

	// Room自己中心点的导航节点由Room持有(Layout()里创建)，不在floorFixedNodes/line锚点链路里，
	// 但必须登记进newNodes，否则Map::navAnchorNodes拿不到它们(可视化画不出来、也没人delete)。
	// 只有行人那次调用登记：车行再登记一遍会让同一个Node*进navAnchorNodes两次，~Map()时double free。
	if (registerRoomNodes) {
		for (Room* room : rooms) {
			if (room && room->GetNavigationNode()) {
				newNodes.push_back(room->GetNavigationNode());
			}
		}
	}

	// 车位导航节点同理由Room的车位持有、不在layout锚点链路里，车行那次调用统一登记(只登记一次)。
	if (isVehicle) {
		for (Room* room : rooms) {
			for (ParkingSlot* parkingSlot : room->GetParkingSlots()) {
				if (parkingSlot->navigationNode) newNodes.push_back(parkingSlot->navigationNode);
			}
		}
	}
}
