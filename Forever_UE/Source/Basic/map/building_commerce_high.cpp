#include "building_commerce_high.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_shop";
	// 商场模板(preset_commerce_mall_*)里核心筒、主入口、车道、走廊都是固定尺寸，楼体太窄/太浅时北排商铺会被挤没。
	// 楼体(footprint)的开间/进深小于这两个值(地图单位)就退回LayoutCompact(双内街小楼)。
	constexpr float kMallMinFrontage = 9.f;
	constexpr float kMallMinDepth = 5.f;
	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int CommerceHighBuilding::count = 0;

CommerceHighBuilding::CommerceHighBuilding() : id(count++) {
}

const char* CommerceHighBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void CommerceHighBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// direction对显式占位是真实方向，权重CDF/FillRemainder落地时是-1：-1时从boundaryRoads随机
	// 挑一个有真实边界路的方向回写，行人/车辆导航的"outside"端点要靠它找到该连的路，见
	// building_mod.h的Layout()注释。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	// 偏好方向：长边朝向正对的路，只有boundaryRoads里确实有非空条目时才采用，否则保留上面兜底出来的direction。
	int preferredDirection = quad.GetSizeX() > quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;

	// 楼体占满地块，四周各留固定kSideGap的空隙(空隙铺gapMaterial)；地块太小时退化成居中的最小尺寸。
	constexpr float kSideGap = 0.2f;
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f,
		max(0.f, quadX - 2.f * kSideGap) / quadX, max(0.f, quadY - 2.f * kSideGap) / quadY };
	// 开间=垂直于朝向的边，进深=沿朝向的边。正常都走商场；只有地块朝路的那一边太短时才退回小楼。
	const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
	const float bodyX = footprint.sizeRatioX * quadX, bodyY = footprint.sizeRatioY * quadY;
	const float frontage = depthAlongX ? bodyY : bodyX, depth = depthAlongX ? bodyX : bodyY;
	if (frontage >= kMallMinFrontage && depth >= kMallMinDepth) LayoutMall(direction);
	else LayoutCompact(direction);
}

void CommerceHighBuilding::LayoutMall(int direction) {
	// 商场(preset_commerce_mall_*，2026-12-06)：地下固定3层(B3/B2停车场、B1餐厅)，地上5~8层随机；
	// 1楼fg+-、顶层fu-、中间fu+-。
	basements = 3;
	layers = 5 + GetRandom(4);
	floorHeights.clear();
	floorHeights.push_back(0.35f); // B3
	floorHeights.push_back(0.35f); // B2
	floorHeights.push_back(0.4f);  // B1
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.5f);
	}

	// 商场各层layout里的标签 -> Megascans材质实例；inside_*不登记，退回默认材质。楼体与建筑范围之间的空隙和pavement一致。
	SetSurfaceMaterial("outside_shop", MegascansMaterial("Decorative_Stone_Tiles_vctnaiwo"));
	SetSurfaceMaterial("outside_gate", MegascansMaterial("Decorative_Stone_Tiles_vctnaiwo"));
	SetSurfaceMaterial("outside_stair", MegascansMaterial("Building_Wall_Brick_Yellow_thklcbdk"));
	SetSurfaceMaterial("outside_elevator", MegascansMaterial("Building_Wall_Brick_Yellow_thklcbdk"));
	SetSurfaceMaterial("pavement", MegascansMaterial("Damaged_Asphalt_vb1jcedg"));
	gapMaterial = MegascansMaterial("Damaged_Asphalt_vb1jcedg"); // 和pavement一致

	constexpr float kShop = 300.f;  // 一间店的面积
	constexpr float kKiosk = 300.f; // 让出车道的那排浅铺(2026-12-07用户让联排面积全都改成300，和普通铺一样了)
	constexpr const char* kRestaurantComponent = "component_restaurant";

	// 每间店各自一个component：row用ArrangeRowEach(切出的每间各建一个)，角铺(single)各给一个不重复的componentId。
	// B1全是餐厅(room_restaurant + component_restaurant)，地上全是商店(room_shop + component_shop)。
	int shopId = 0, restaurantId = 0;
	auto assignStores = [&](int level, const char* room, const char* component, int& nextId, int rows, int kioskRowA, int kioskRowB) {
		for (int slot = 0; slot < 4; slot++) {
			AssignRoom(level, slot, room, component, nextId++);
		}
		for (int row = 0; row < rows; row++) {
			ArrangeRowEach(level, row, room, row == kioskRowA || row == kioskRowB ? kKiosk : kShop, component);
		}
	};
	AssignFloor(0, "preset_commerce_mall_fg+-", direction);
	assignStores(0, "room_shop", kComponent, shopId, 8, 4, 6);   // 1F：北排中间整段是主入口大厅，只剩两头两排；东西两侧各分成浅铺(第4、6排)和正常进深两排
	AssignFloor(-1, "preset_commerce_mall_bg+-", direction);
	assignStores(-1, "room_restaurant", kRestaurantComponent, restaurantId, 11, 5, 6); // B1：外圈7排(第5、6排=西、东两侧浅铺) + 中间4排岛铺
	for (int level = 1; level < layers; level++) {
		AssignFloor(level, level == layers - 1 ? "preset_commerce_mall_fu-" : "preset_commerce_mall_fu+-", direction);
		assignStores(level, "room_shop", kComponent, shopId, 7, -1, -1);
	}

	// B3、B2：整层一个停车大厅(single 0)，挂在1楼西北角铺的component上(componentId 0，上面第一个分出去的)。
	// 每层3个停车位矩形(layout的parkings 0~2：一个贴北墙、两个贴南墙)，都归这层的大厅，按4m一个切成小汽车位。
	constexpr int kParkingComponentId = 0;
	constexpr int kParkingRects = 3;
	constexpr float kParkingSpacing = 0.4f;
	AssignFloor(-3, "preset_commerce_mall_pu+", direction);
	AssignFloor(-2, "preset_commerce_mall_pg+-", direction);
	for (int level = -3; level <= -2; level++) {
		AssignRoom(level, 0, "room_parking", kComponent, kParkingComponentId);
		for (int rect = 0; rect < kParkingRects; rect++) {
			AssignParking(level, 0, rect, kParkingSpacing, { "car" });
		}
	}

	// 3个核心筒各4台电梯，井道序号 = 核心筒(临街西、临街东、对侧)x(左前、左后、右前、右后)，都从B3通到顶层。
	for (int elevator = 0; elevator < 12; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
}

void CommerceHighBuilding::LayoutCompact(int direction) {
	// 放不下商场时的小楼：和中密度商业的"双内街"同一套模板(preset_commerce_twinlane_*，2026-12-07，原来是common_tshape)，
	// 没有地下室，地上3~5层随机，层高0.4；房间全是联排，顶层整层是餐厅、其余楼层是商店，每间店各自一个component。
	// 模板设计见building_commerce_middle.md"三种布局"；每层row的个数(1楼7、其余6)要和模板一致。
	// 材质：模板里只有标签(outside_shop等)，这里没登记材质，退回默认(gapMaterial也没设)。
	basements = 0;
	layers = 3 + GetRandom(3);
	floorHeights.assign(layers, 0.4f);
	constexpr float kShop = 300.f;
	for (int level = 0; level < layers; level++) {
		const bool ground = level == 0, top = level == layers - 1;
		AssignFloor(level, ground ? "preset_commerce_twinlane_fg+" : top ? "preset_commerce_twinlane_fu-" : "preset_commerce_twinlane_fu+-", direction);
		const int rows = ground ? 7 : 6;
		for (int row = 0; row < rows; row++) {
			ArrangeRowEach(level, row, top ? "room_restaurant" : "room_shop", kShop, top ? "component_restaurant" : kComponent);
		}
	}
	// 两个核心筒各两台电梯(井道0~3)，从1楼通到顶层。
	for (int elevator = 0; elevator < 4; elevator++) {
		AssignElevator(elevator, 0, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
}

void CommerceHighBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float CommerceHighBuilding::RandomAcreage() {
	return 8000.f + 8000.f * GetRandom(1000) / 1000.f; // 8000~16000线性随机
}

float CommerceHighBuilding::GetAcreageMin() {
	return 8000.f;
}

float CommerceHighBuilding::GetAcreageMax() {
	return 16000.f;
}

float CommerceHighBuilding::GetPower(AREA_TYPE area) {
	// 只在商店高密度分区上有权重，和其余类型的分区互斥，见building_commerce_high.md。
	if (area == AREA_COMMERCE_HIGH) {
		return 1.f;
	}
	return 0.f;
}
