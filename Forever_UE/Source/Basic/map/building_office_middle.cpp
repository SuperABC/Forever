#include "building_office_middle.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_office";
	constexpr const char* kOfficeRoom = "room_office"; // office tag的退化房间
	constexpr const char* kOfficeTag = "office";
	constexpr const char* kParkingRoom = "room_parking";
	constexpr float kOfficeAcreage = 300.f;        // 联排办公室一间的面积(同高密度办公，2026-12-11从200改成300)
	constexpr float kParkingSpacing = 0.4f;
	constexpr float kSideGap = 0.2f;               // 楼体四周和地块边线之间的空隙
	constexpr int kMinLayers = 4, kMaxLayers = 7;  // 地上4~7层
	// T型模板的固定尺寸(楼梯8m、走廊4m、两头8m坡道、地下一圈车道和4排车位)只在楼体不小于这些值(地图单位，开间=横杠、进深=竖杠方向)时成立，
	// 检查脚本Saved/OfficeHighLayoutGen/check_oh.py(TSA/TSB)从这些尺寸验起。
	constexpr float kParkingMinFrontage = 5.5f, kParkingMinDepth = 4.9f;   // 带地下停车场
	constexpr float kPlainMinFrontage = 4.f, kPlainMinDepth = 2.5f;        // 没有地下室

	// 材质(2026-12-08用户：仿照高密度办公)：横杠外墙(outside_front)用塔楼底座那五种、竖杠外墙(outside_end)用塔楼塔身那四种，
	// 每栋各随机一种；室外地面(院子pavement、楼体空隙)两种里随机一种。都是Megascans/Building下的素材文件夹。
	const char* const kFrontWalls[] = { "Red_Brick_Wall_tgzpcj3bw", "Building_Wall_Brick_Yellow_thklcbdk", "Decorative_Stone_Tiles_vctnaiwo", "Thai_Brick_Wall_tgshdjwk", "Slate_Stone_Wall_vixiefh" };
	const char* const kEndWalls[] = { "Military_Old_Bunker_Tunnel_Floor_Concrete_03_xfkrejp", "Old_Plaster_Wall_tihgbicfw", "Cracked_Mud_Wall_th5kfeedy", "Granite_Tiles_Facade_ukfkbbvfw" };
	const char* const kGrounds[] = { "Concrete_Floor_Tiles_vl0mfjzfw", "Damaged_Asphalt_vb1jcedg" };

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int OfficeMiddleBuilding::count = 0;

OfficeMiddleBuilding::OfficeMiddleBuilding() : id(count++) {
}

const char* OfficeMiddleBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void OfficeMiddleBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float OfficeMiddleBuilding::RandomAcreage() {
	return 2000.f * powf(1.f + GetRandom(1000) / 1000.f * 2.f, 2);
}

float OfficeMiddleBuilding::GetAcreageMin() {
	return 2000.f;
}

float OfficeMiddleBuilding::GetAcreageMax() {
	return 18000.f;
}

void OfficeMiddleBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// direction==-1时的兜底，同CommerceHighBuilding::Layout。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	// T型横杠沿着街：长边朝路(用户2026-12-08定)，只有那条边确实有路时才采用。
	int preferredDirection = quad.GetSizeX() > quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;

	// 楼体占满地块，四周各留kSideGap。
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f,
		max(0.f, quadX - 2.f * kSideGap) / quadX, max(0.f, quadY - 2.f * kSideGap) / quadY };
	const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
	const float bodyX = footprint.sizeRatioX * quadX, bodyY = footprint.sizeRatioY * quadY;
	const float frontage = depthAlongX ? bodyY : bodyX, depth = depthAlongX ? bodyX : bodyY;

	// 通用T型楼preset_common_tshape_*(设计见building_office_middle.md)：放得下就带地下一层停车场(A)，
	// 放不下就做没有地下室的T型(B，用户定)，再小就留空地。
	const bool withParking = frontage >= kParkingMinFrontage && depth >= kParkingMinDepth;
	if (!withParking && (frontage < kPlainMinFrontage || depth < kPlainMinDepth)) {
		basements = 0;
		layers = 0;
		floorHeights.clear();
		return;
	}
	SetSurfaceMaterial("outside_front", MegascansMaterial(Pick(kFrontWalls)));
	SetSurfaceMaterial("outside_end", MegascansMaterial(Pick(kEndWalls)));
	const std::string ground = MegascansMaterial(Pick(kGrounds));
	SetSurfaceMaterial("pavement", ground);
	gapMaterial = ground;

	basements = withParking ? 1 : 0;
	layers = kMinLayers + GetRandom(kMaxLayers - kMinLayers + 1);
	floorHeights.assign(basements + layers, 0.4f);

	// 每层6排联排办公室(row 0横杠北排西、1北排东、2南排西、3南排东、4竖杠西、5竖杠东)；2楼以上横杠北排正中是一间大办公室(single 0)。
	// 1楼正中是门厅，没有房间。办公室按office tag逐间抽房间(退化成room_office)，每层一个component_office(componentId=层号)，
	// 地下停车场归2楼那家(componentId 1)。
	for (int level = 0; level < layers; level++) {
		const char* tmpl = level == 0 ? (withParking ? "preset_common_tshape_fg+-" : "preset_common_tshape_fg+") : "preset_common_tshape_fu+-"; // 顶层的楼梯通屋顶
		AssignFloor(level, tmpl, direction);
		for (int row = 0; row < 6; row++) ArrangeRowTag(level, row, kOfficeTag, kOfficeAcreage, kOfficeRoom, kComponent, level);
		if (level > 0) AssignRoomTag(level, 0, kOfficeTag, kOfficeRoom, kComponent, level);
	}
	if (withParking) {
		AssignFloor(-1, "preset_common_tshape_pg+", direction);
		AssignRoom(-1, 0, kParkingRoom, kComponent, 1);
		// 2排车位(layout parkings 0北排、1贴南墙，用户2026-12-08在编辑器里改的)，按4m一个切成小汽车位。
		for (int parking = 0; parking < 2; parking++) AssignParking(-1, 0, parking, kParkingSpacing, { "car" });
	}
	// 两台电梯(井道0西、1东)，从最底层通到顶层。
	for (int elevator = 0; elevator < 2; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	SetSurfaceMaterial("roof", MegascansMaterial("Rough_Concrete_Floor_vknhaf3"));
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, "preset_common_tshape_fr", direction);
	for (int slot = 0; slot < 2; slot++) AssignRoomTag(layers, slot, "roof", "room_roof", "component_empty", 0);
	layers++;
}

float OfficeMiddleBuilding::GetPower(AREA_TYPE area) {
	// 只在办公楼中密度分区上有权重，和其余类型的分区互斥，见building_office_middle.md。
	if (area == AREA_OFFICE_MIDDLE) {
		return 1.f;
	}
	return 0.f;
}
