#include "zone.h"

#include "common/random.h"
#include "common/error.h"

#include "map/door.h"
#include "map/map.h"
#include "story/script.h"

#include <cmath>


using namespace std;

namespace {
	// ZoneGateSpec没有高度字段，园区大门约3m*2m。单位是地图单位(1地图单位=10米)，0.25=2.5米，别写成2.5
	constexpr float kZoneGateHeight = 0.25f;
}

Zone::Zone(ZoneFactory* factory, ZoneMod* mod) :
	Quad(),
	mod(mod),
	factory(factory),
	type(),
	name() {
	if (!mod) {
		THROW_EXCEPTION(DataException, "Zone mod is null.\n");
	}

	try {
		type = mod->GetType();
		name = mod->GetName();
	} catch (...) {
		factory->DestroyZone(mod);
		throw;
	}
}

Zone::~Zone() {
	for (Road* road : internalRoads) {
		delete road;
	}
	for (Door* door : doorEntities) {
		delete door;
	}
	delete script;
	factory->DestroyZone(mod);
}

string Zone::GetType() const {
	return type;
}

string Zone::GetName() const {
	return name;
}

ZoneMod* Zone::GetMod() const {
	return mod;
}

float Zone::GetRotation() const {
	return parentLot ? parentLot->GetRotation() : 0.f;
}

string Zone::GetAddress() const {
	if (!parentLot) return "";
	return parentLot->GetAddress() + " " + GetName();
}

void Zone::Layout(int inDirection) {
	direction = inDirection;
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	for (const auto& boundary : GetBoundaryRoads()) {
		if (boundary.second) boundary.second->WarmArcLengthCache();
	}
	MOD_CALL(mod, mod->Layout(direction, *this, GetBoundaryRoads()));
	scriptModName = mod->scriptModName;
	scriptMilestones = mod->milestoneNames;
	walls = mod->walls;
	gates = mod->gates;
	gapMaterialPath = mod->gapMaterial;

	decorations.clear();
	for (const DecorationSpec& spec : mod->decorations) {
		auto [worldX, worldY] = NorthPointToWorld(spec.position);
		DecorationInstance decoration;
		decoration.assetPath = spec.assetPath;
		decoration.animPath = spec.animPath;
		decoration.outdoor = spec.outdoor;
		decoration.x = worldX;
		decoration.y = worldY;
		decoration.z = GetGroundZ() + spec.z;
		decoration.yaw = NorthYawToWorld(spec.yaw);
		decoration.pitch = spec.pitch;
		decoration.roll = spec.roll;
		decoration.scaleX = spec.scaleX;
		decoration.scaleY = spec.scaleY;
		decoration.scaleZ = spec.scaleZ;
		decorations.push_back(decoration);
	}
}

int Zone::GetDirection() const {
	return direction;
}

Script* Zone::GetScript() const {
	return script;
}

pair<float, float> Zone::NorthPointToWorld(const PointParams& p) const {
	auto [localX, localY] = NorthPointToLocal(p);
	return LocalToWorld(localX, localY);
}

pair<float, float> Zone::NorthPointToLocal(const PointParams& p) const {
	int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	PointParams rotated = BuildingLayoutLibrary::InversePoint(p, face);
	return { rotated[0] * GetSizeX() + rotated[1] - GetSizeX() * 0.5f,
		rotated[2] * GetSizeY() + rotated[3] - GetSizeY() * 0.5f };
}

pair<float, float> Zone::LocalToWorld(float localX, float localY) const {
	float rot = GetRotation();
	float c = cosf(rot), s = sinf(rot);
	return { GetPosX() + localX * c - localY * s, GetPosY() + localX * s + localY * c };
}

float Zone::NorthYawToWorld(float yawDegrees) const {
	int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	const float degToRad = 3.14159265358979323846f / 180.f;
	return GetRotation() + (BuildingLayoutLibrary::FaceYawDegrees(face) + yawDegrees) * degToRad;
}

const vector<DecorationInstance>& Zone::GetDecorations() const {
	return decorations;
}

Lot* Zone::GetParentLot() const {
	return parentLot;
}

float Zone::GetGroundZ() const {
	return parentLot ? parentLot->GetZ() : 0.f;
}

void Zone::SetParentLot(Lot* lot) {
	parentLot = lot;
}

void Zone::SetBoundaryRoad(int direction, Road* road) {
	boundaryRoads[direction] = road;
}

Road* Zone::GetBoundaryRoad(int direction) const {
	auto it = boundaryRoads.find(direction);
	return it != boundaryRoads.end() ? it->second : nullptr;
}

const unordered_map<int, Road*>& Zone::GetBoundaryRoads() const {
	return boundaryRoads;
}

const vector<ZoneWallSpec>& Zone::GetWalls() const {
	return walls;
}

const vector<ZoneGateSpec>& Zone::GetGates() const {
	return gates;
}

const string& Zone::GetGapMaterialPath() const {
	return gapMaterialPath;
}

void Zone::SetInternalRoads(const vector<Road*>& roads) {
	internalRoads = roads;
}

const vector<Road*>& Zone::GetInternalRoads() const {
	return internalRoads;
}

void Zone::AddInternalBuilding(Building* building) {
	internalBuildings.push_back(building);
}

const vector<Building*>& Zone::GetInternalBuildings() const {
	return internalBuildings;
}

Citizen* Zone::GetOwner() const { return owner; }
void Zone::SetOwner(Citizen* value) { owner = value; }
bool Zone::GetStated() const { return stated; }
void Zone::SetStated(bool value) { stated = value; }

void Zone::BuildDoors(Map& map) {
	float halfX = GetSizeX() * 0.5f;
	float halfY = GetSizeY() * 0.5f;
	float rot = GetRotation();
	float cosR = cosf(rot), sinR = sinf(rot);

	auto localToWorld = [&](float lx, float ly) -> pair<float, float> {
		return { GetPosX() + lx * cosR - ly * sinR, GetPosY() + lx * sinR + ly * cosR };
		};

	// 判定一个局部坐标点离哪条边最近——和Map::ConnectZoneAccessPoint同一套"按局部距离找
	// 最近边"的思路，IsVehicleGate用这个给vehicleEntries/vehicleExits的出入口点找归属边。
	auto nearestFace = [&](float x, float y) -> int {
		float distWest = fabsf(x - (-halfX));
		float distEast = fabsf(x - halfX);
		float distNorth = fabsf(y - (-halfY));
		float distSouth = fabsf(y - halfY);
		float minDist = distWest;
		int face = FACE_WEST;
		if (distEast < minDist) { minDist = distEast; face = FACE_EAST; }
		if (distNorth < minDist) { minDist = distNorth; face = FACE_NORTH; }
		if (distSouth < minDist) { minDist = distSouth; face = FACE_SOUTH; }
		return face;
		};

	for (const ZoneGateSpec& gate : gates) {
		if (gate.door.blueprintPath.empty()) continue;

		const MapGeometry::ZoneEdge edge = MapGeometry::MakeZoneEdge(gate.direction, halfX, halfY,
			gate.marginStart, gate.marginEnd, gate.depth, gate.depthInward);
		const bool alongY = edge.alongY;
		const float lenStart = edge.lengthStart;
		const float lenEnd = edge.lengthEnd;
		if (lenEnd <= lenStart) continue;

		float alongCenter = (lenStart + lenEnd) * 0.5f;
		float lx = alongY ? edge.acrossX : alongCenter;
		float ly = alongY ? alongCenter : edge.acrossY;
		pair<float, float> worldPos = localToWorld(lx, ly);

		bool isVehicleGate = false;
		auto overlaps = [&](const ZoneAccessPoint& pt) {
			if (nearestFace(pt.x, pt.y) != gate.direction) return false;
			float ptAlong = alongY ? pt.y : pt.x;
			float ptStart = ptAlong - pt.width * 0.5f;
			float ptEnd = ptAlong + pt.width * 0.5f;
			return ptEnd >= lenStart && ptStart <= lenEnd;
			};
		for (const ZoneAccessPoint& pt : mod->vehicleEntries) {
			if (overlaps(pt)) { isVehicleGate = true; break; }
		}
		if (!isVehicleGate) {
			for (const ZoneAccessPoint& pt : mod->vehicleExits) {
				if (overlaps(pt)) { isVehicleGate = true; break; }
			}
		}

		Door* door = map.CreateDoor(DOOR_KIND_ZONE, this, nullptr, nullptr, string(), gate.door,
			worldPos.first, worldPos.second, GetGroundZ(), lenEnd - lenStart, kZoneGateHeight,
			MapGeometry::FaceNormalYaw(gate.direction) + rot, 0, isVehicleGate);
		if (door) doorEntities.push_back(door);
	}
}

const vector<Door*>& Zone::GetDoorEntities() const { return doorEntities; }
