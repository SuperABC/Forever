#include "building_burger_factory.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_burger_factory";
	constexpr int kComponentId = 0;
	constexpr const char* kFactoryRoom = "room_burger_factory";
	constexpr const char* kParkingRoom = "room_parking";

	// 通用单体模板(preset_common_single_*)：楼体就是一个大单间，地上两侧各留0.8宽的车道(通地下车库的坡道口)，南边正中一部楼梯。
	//   B1 pg+  地下车库：3块停车位、两侧坡道、车行导航(坡道中点上下楼)
	//   1F fg+- 首层(有下行坡道、车辆入口/出口)；只有1层时用fg-
	//   中间 fu+-，顶层 fu-
	constexpr const char* kBasement = "preset_common_single_pg+";
	constexpr const char* kGround = "preset_common_single_fg+-";
	constexpr const char* kGroundTop = "preset_common_single_fg-";
	constexpr const char* kMiddle = "preset_common_single_fu+-";
	constexpr const char* kTop = "preset_common_single_fu-";
	constexpr int kParkingRects = 3;

	constexpr float kSideGap = 0.2f;              // 楼体四周和地块边线之间的空隙(地图单位)
	constexpr float kMinBodySize = 4.f;           // 楼体两边都要够这么长才放得下地下车库(坡道+车道+车位)，否则留空地
	constexpr int kMinLayers = 2, kMaxLayers = 4; // 地上2~4层车间
	constexpr float kBasementHeight = 0.4f;       // 地下车库层高4m(货车能上下坡道)
	constexpr float kFloorHeight = 0.6f;          // 车间层高6m
	constexpr float kParkingSpacing = 0.5f;       // 车位5m宽，小车和货车都能停

	// 材质：外墙四种随机一种，室外车道(pavement)和楼体空隙铺沥青，屋顶粗混凝土。都是Megascans/Building下的素材文件夹。
	const char* const kWalls[] = { "Red_Brick_Wall_tgzpcj3bw", "Building_Wall_Brick_Yellow_thklcbdk", "Smooth_Concrete_Wall_uhnlfbvn", "Rough_Concrete_tjznfbrcw" };
	constexpr const char* kPavement = "Damaged_Asphalt_vb1jcedg";
	constexpr const char* kRoof = "Rough_Concrete_tjznfbrcw";

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int BurgerFactoryBuilding::count = 0;

BurgerFactoryBuilding::BurgerFactoryBuilding() : id(count++) {
}

const char* BurgerFactoryBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void BurgerFactoryBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 有路的边里随机挑一条兜底(排序后随机，同seed可复现)；偏好长边临街，偏好边有路才采用。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		std::sort(candidates.begin(), candidates.end());
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	const int preferred = quad.GetSizeX() >= quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	const int resolved = ResolvePreferredDirection(preferred, boundaryRoads);
	if (resolved >= 0) direction = resolved;

	// 地下车库是必须的：楼体放不下就留空地。
	const float bodyX = quad.GetSizeX() - 2.f * kSideGap, bodyY = quad.GetSizeY() - 2.f * kSideGap;
	if (bodyX < kMinBodySize || bodyY < kMinBodySize) {
		basements = 0;
		layers = 0;
		return;
	}
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f, bodyX / quad.GetSizeX(), bodyY / quad.GetSizeY() };
	basements = 1;
	layers = kMinLayers + GetRandom(kMaxLayers - kMinLayers + 1);
	floorHeights.assign(basements + layers, kFloorHeight);
	floorHeights[0] = kBasementHeight;

	FloorAssetSpec assets;
	assets.wallMaterial = MegascansMaterial(Pick(kWalls));
	SetSurfaceMaterial("pavement", MegascansMaterial(kPavement));
	SetSurfaceMaterial("roof", MegascansMaterial(kRoof));
	gapMaterial = MegascansMaterial(kPavement);

	// B1车库：整层一个停车房间，3块停车位都归它，小车和货车都能停。
	AssignFloor(-1, kBasement, direction, assets);
	AssignRoom(-1, 0, kParkingRoom, kComponent, kComponentId);
	for (int rect = 0; rect < kParkingRects; rect++) AssignParking(-1, 0, rect, kParkingSpacing, { "car", "truck" });

	// 地上每层一整间汉堡车间(每间一条汉堡产线，见room_burger_factory)。
	for (int level = 0; level < layers; level++) {
		const char* layout = level == 0 ? (layers == 1 ? kGroundTop : kGround) : (level == layers - 1 ? kTop : kMiddle);
		AssignFloor(level, layout, direction, assets);
		AssignRoom(level, 0, kFactoryRoom, kComponent, kComponentId);
	}
}

void BurgerFactoryBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float BurgerFactoryBuilding::RandomAcreage() {
	return 4000.f * powf(1.f + GetRandom(1000) / 1000.f, 2); // 4000~16000(平方随机，同原高密度工业)
}

float BurgerFactoryBuilding::GetAcreageMin() {
	return 4000.f;
}

float BurgerFactoryBuilding::GetAcreageMax() {
	return 16000.f;
}

float BurgerFactoryBuilding::GetPower(AREA_TYPE area) {
	return area == AREA_INDUSTRY_HIGH ? 1.f : 0.f;
}
