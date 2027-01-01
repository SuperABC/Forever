#include "building_mod.h"


using namespace std;

void BuildingMod::AssignFloor(int level, const string& templateName, int face, FloorAssetSpec assets) {
	floors[level] = FloorLayoutSpec{ templateName, face, std::move(assets) };
}

void BuildingMod::SetSurfaceMaterial(const string& tag, const string& materialPath) {
	surfaceMaterials[tag] = materialPath;
}

void BuildingMod::AssignFloors(const string& templateName, int face, FloorAssetSpec assets) {
	for (int level = -basements; level < layers; level++) {
		floors[level] = FloorLayoutSpec{ templateName, face, assets };
	}
}

void BuildingMod::AssignFloors(const vector<string>& templateNames, int face, const vector<FloorAssetSpec>& assets) {
	for (size_t i = 0; i < templateNames.size(); i++) {
		int level = static_cast<int>(i) - basements;
		FloorAssetSpec spec = (i < assets.size()) ? assets[i] : FloorAssetSpec{};
		floors[level] = FloorLayoutSpec{ templateNames[i], face, std::move(spec) };
	}
}

void BuildingMod::AssignRoom(int level, int slot, const string& room, const string& component, int id) {
	singles[{component, id}].push_back({ level, slot, room });
}

void BuildingMod::ArrangeRow(int level, int slot, const string& room, float acreage, const string& component, int id) {
	rows[{component, id}].push_back({ level, slot, room, acreage });
}

void BuildingMod::ArrangeRowEach(int level, int slot, const string& room, float acreage, const string& component) {
	eachRows.push_back({ level, slot, room, acreage, component });
}

void BuildingMod::AssignRoomTag(int level, int slot, const string& tag, const string& fallbackRoom,
	const string& component, int id) {
	RoomTagSpec spec;
	spec.level = level;
	spec.slot = slot;
	spec.tag = tag;
	spec.fallbackRoom = fallbackRoom;
	spec.component = component;
	spec.id = id;
	tagSingles.push_back(spec);
}

void BuildingMod::ArrangeRowTag(int level, int slot, const string& tag, float acreage, const string& fallbackRoom,
	const string& component, int id) {
	RoomTagSpec spec;
	spec.level = level;
	spec.slot = slot;
	spec.tag = tag;
	spec.fallbackRoom = fallbackRoom;
	spec.component = component;
	spec.id = id;
	spec.acreage = acreage;
	tagRows.push_back(spec);
}

void BuildingMod::AssignParking(int level, int slot, int parkingIndex, float spacing,
	const vector<string>& categories) {
	ParkingSlotSpec spec;
	spec.parkingIndex = parkingIndex;
	spec.spacing = spacing;
	spec.categories = categories;
	AssignParking(level, slot, spec);
}

void BuildingMod::AssignParking(int level, int slot, const ParkingSlotSpec& spec) {
	parkings[{level, slot}].push_back(spec);
}

void BuildingMod::AssignFurniture(int level, int slot, const BuildingFurnitureSpec& spec) {
	if (spec.assetPath.empty()) return;
	furniture[{level, slot}].push_back(spec);
}

void BuildingMod::AssignAsset(int level, int slot, const BuildingAssetSpec& spec) {
	if (spec.assetType.empty()) return;
	assets[{level, slot}].push_back(spec);
}

void BuildingMod::AssignElevator(int shaftIndex, int minFloor, int maxFloor, string cabinMeshPath,
	string cabinScriptModName, vector<string> cabinMilestoneNames,
	string frontScriptModName, vector<string> frontMilestoneNames,
	float cabinCruiseSpeed, float cabinEaseSeconds) {
	elevators.push_back(ElevatorSpec{ shaftIndex, minFloor, maxFloor, std::move(cabinMeshPath),
		std::move(cabinScriptModName), std::move(cabinMilestoneNames),
		std::move(frontScriptModName), std::move(frontMilestoneNames), cabinCruiseSpeed, cabinEaseSeconds });
}

void BuildingMod::AddTreeSingle(const PointParams& position, float scale, const string& assetPath, const string& animPath) {
	trees.AddSingle(position, scale, assetPath, animPath);
}

void BuildingMod::AddTreeLine(const PointParams& from, const PointParams& to, int num, float scale,
	const string& assetPath, const string& animPath) {
	trees.AddLine(from, to, num, scale, assetPath, animPath);
}

void BuildingMod::AddTreeArea(const PointParams& from, const PointParams& to, int num, float scale,
	const string& assetPath, const string& animPath) {
	trees.AddArea(from, to, num, scale, assetPath, animPath);
}

void BuildingMod::AddDecoration(const DecorationSpec& spec) {
	if (spec.assetPath.empty()) return;
	decorations.push_back(spec);
}
