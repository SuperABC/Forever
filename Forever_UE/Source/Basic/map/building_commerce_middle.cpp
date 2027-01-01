#include "building_commerce_middle.h"

#include "building_style.h"
#include "building_yard.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 三种布局(设计见building_commerce_middle.md)。模板都是preset_commerce_<布局>_*，北=临街面，
	// 走廊/核心筒/入口大厅是固定尺寸，店铺进深按楼体比例走。房间全是联排(row)：顶层整层是餐厅，其余楼层是商店。
	enum CommercePlan { PLAN_TWINLANE, PLAN_TERRACE, PLAN_STACK };

	constexpr float kMargin = 0.1f;         // 楼体前后(进深方向)各留地块进深的10%空地；不裁开间时左右也各留10%
	constexpr float kMaxAspect = 2.f;       // 地块开间/进深超过这个比例时，楼体开间裁成楼体进深的这么多倍并居中
	constexpr float kFloorHeight = 0.4f;    // 层高4m
	constexpr float kShopAcreage = 300.f;   // 联排切店面积(和高密度商场一样)
	// 选布局(楼体的进深/开间，地图单位)：双内街和退台要进深>=50m(2026-12-07用户定，原来55m)；错位叠盒要进深<=100m(2026-12-07用户让放宽，原来70m；进深100m时南北两排店深约47m)、开间>=48m
	// (两个核心筒放在所有层都重叠的中间半段里，开间再窄就放不下)。都不满足时(又浅又窄)：进深>=35m退回双内街
	// (它在40x40m也排得开，但进深不到约31m时电梯厅会被挤没)，再浅退回错位叠盒。
	constexpr float kLaneMinDepth = 5.f;
	constexpr float kStackMaxDepth = 10.f;
	constexpr float kStackMinFrontage = 4.8f;
	constexpr float kFallbackLaneMinDepth = 3.5f;
	// 成套外墙配色，每栋随机一套；结构划分见building_commerce_middle.md"外观"。
	// 双内街：主盒(连同两端核心筒)、门厅
	const std::initializer_list<building_style::Scheme> kLaneSchemes = {
		{ { "main", "BrickRed" }, { "gate", "AluDark" } },
		{ { "main", "StoneBeige" }, { "gate", "GlassNavy" } },
		{ { "main", "TileWhite" }, { "gate", "TileTeal" } },
		{ { "main", "ConcreteBoard" }, { "gate", "WoodSlat" } },
	};
	// 退台：三级盒子由下到上(各自的女儿墙和露台边同色)、门厅
	const std::initializer_list<building_style::Scheme> kTerraceSchemes = {
		{ { "first", "BrickGrey" }, { "second", "BrickYellow" }, { "third", "RenderWhite" }, { "gate", "AluDark" } },
		{ { "first", "Slate" }, { "second", "PorcelainBeige" }, { "third", "WoodSlat" }, { "gate", "AluDark" } },
		{ { "first", "StoneDark" }, { "second", "StoneLight" }, { "third", "RenderWhite" }, { "gate", "GlassNavy" } },
	};
	// 错位叠盒：东盒、西盒、首层门厅
	const std::initializer_list<building_style::Scheme> kStackSchemes = {
		{ { "east", "WoodSlat" }, { "west", "PorcelainLight" }, { "gate", "StoneDark" } },
		{ { "east", "BrickBrown" }, { "west", "RenderWhite" }, { "gate", "AluDark" } },
		{ { "east", "AluChampagne" }, { "west", "ConcreteFair" }, { "gate", "GlassGreen" } },
	};

	constexpr int kElevatorShafts = 4;      // 每个模板都是两个核心筒、各两台电梯(井道0~3)，所有层位置一样

	// 每个模板里row的个数(模板由一次性脚本生成，改了模板要同步这里)。
	struct FloorTemplate { const char* name; int rows; };
	constexpr FloorTemplate kTwinlaneGround{ "preset_commerce_twinlane_fg+", 7 };   // 1楼：北排被入口大厅分成两段
	constexpr FloorTemplate kTwinlaneMiddle{ "preset_commerce_twinlane_fu+-", 6 };
	constexpr FloorTemplate kTerraceFloors[3] = {
		{ "preset_commerce_terrace_fg+", 7 }, { "preset_commerce_terrace_fu+-", 2 }, { "preset_commerce_terrace_fu+", 1 } };
	constexpr FloorTemplate kStackGround{ "preset_commerce_stack_fg+", 4 };         // 1楼是西盒
	constexpr FloorTemplate kStackEastMiddle{ "preset_commerce_stack_east_fu+-", 3 };
	constexpr FloorTemplate kStackWestMiddle{ "preset_commerce_stack_west_fu+-", 3 };

	FloorTemplate PickTemplate(int plan, int level) {
		if (plan == PLAN_TERRACE) return kTerraceFloors[level];
		if (plan == PLAN_STACK) {
			if (level == 0) return kStackGround;
			const bool east = level % 2 == 1; // 2、4楼靠东，3、5楼靠西
			return east ? kStackEastMiddle : kStackWestMiddle;
		}
		if (level == 0) return kTwinlaneGround;
		return kTwinlaneMiddle;
	}
}

int CommerceMiddleBuilding::count = 0;

CommerceMiddleBuilding::CommerceMiddleBuilding() : id(count++) {
}

const char* CommerceMiddleBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void CommerceMiddleBuilding::Layout(int& direction, const Quad& quad,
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

	// 楼体(2026-12-07用户定)：进深方向前后各留地块进深的10%空地；地块开间/进深>2时开间裁成楼体进深的2倍、居中，
	// 否则开间也左右各留10%。两种情况在开间/进深=2处正好接上(0.8*开间 = 2*0.8*进深)。空地铺gapMaterial。
	// 开间=垂直于朝向的边，进深=沿朝向的边(朝西/东时进深沿X)。
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
	const float plotFrontage = depthAlongX ? quadY : quadX, plotDepth = depthAlongX ? quadX : quadY;
	const float depth = plotDepth * (1.f - 2.f * kMargin);
	const float frontage = (plotDepth > 0.f && plotFrontage / plotDepth > kMaxAspect) ? depth * kMaxAspect : plotFrontage * (1.f - 2.f * kMargin);
	if (quadX > 0.f && quadY > 0.f) {
		const float bodyX = depthAlongX ? depth : frontage, bodyY = depthAlongX ? frontage : depth;
		footprint = BuildingFootprintSpec{ 0.5f, 0.5f, bodyX / quadX, bodyY / quadY };
	}
	building_style::ApplyInterior(*this, building_style::Interior::Commerce);
	building_style::SetPavement(*this, GetRandom(2) == 0 ? "PaverGrey" : "PaverRed");

	// 按楼体的开间/进深在能用的布局里随机挑一种。
	std::vector<int> plans;
	if (depth >= kLaneMinDepth) { plans.push_back(PLAN_TWINLANE); plans.push_back(PLAN_TERRACE); }
	if (depth <= kStackMaxDepth && frontage >= kStackMinFrontage) plans.push_back(PLAN_STACK);
	const int plan = !plans.empty() ? plans[GetRandom(static_cast<int>(plans.size()))]
		: depth >= kFallbackLaneMinDepth ? PLAN_TWINLANE : PLAN_STACK;
	building_style::ApplyScheme(*this, plan == PLAN_TWINLANE ? kLaneSchemes : plan == PLAN_TERRACE ? kTerraceSchemes : kStackSchemes);

	// 退台固定3层，另两种3~5层；没有地下室。
	basements = 0;
	layers = plan == PLAN_TERRACE ? 3 : 3 + GetRandom(3);
	floorHeights.assign(layers, kFloorHeight);

	// 店铺按tag分配(2026-12-09)，每间各自抽、用抽到的房间自己的component(每间一家店)：顶层是餐厅(restaurant tag)，其余是商店(shop tag)。
	for (int level = 0; level < layers; level++) {
		const FloorTemplate floor = PickTemplate(plan, level);
		AssignFloor(level, floor.name, direction);
		const bool restaurant = level == layers - 1;
		for (int row = 0; row < floor.rows; row++) {
			ArrangeRowTag(level, row, restaurant ? "restaurant" : "shop", kShopAcreage, restaurant ? "room_restaurant" : "room_shop");
		}
		// 退台2、3楼和错位叠盒2楼起，伸出来的那块露台是single 0：桌椅躺椅，喝茶晒太阳。
		if (level > 0 && plan != PLAN_TWINLANE) AssignRoomTag(level, 0, "terrace", "room_terrace", "component_empty", 0);
	}
	for (int shaft = 0; shaft < kElevatorShafts; shaft++) {
		AssignElevator(shaft, 0, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	const char* roofTemplate = plan == PLAN_TERRACE ? "preset_commerce_terrace_fr" : plan == PLAN_TWINLANE ? "preset_commerce_twinlane_fr"
		: (layers - 1) % 2 == 1 ? "preset_commerce_stack_east_fr" : "preset_commerce_stack_west_fr"; // 叠盒：看最上面那个盒子靠哪边
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, roofTemplate, direction);
	AssignRoomTag(layers, 0, "roof", "room_roof", "component_empty", 0);
	layers++;
	// 米色石材折返楼梯 + 观光玻璃轿厢。
	building_style::ApplyParts(*this, { building_style::Stair::Commerce, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Epoxy, building_style::Cabin::Glass });
	yard::Decorate(*this, quad, direction, PickTemplate(plan, 0).name, yard::Style::Plaza);
}

void CommerceMiddleBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float CommerceMiddleBuilding::RandomAcreage() {
	return 8000.f + 8000.f * GetRandom(1000) / 1000.f; // 8000~16000线性随机
}

float CommerceMiddleBuilding::GetAcreageMin() {
	return 8000.f;
}

float CommerceMiddleBuilding::GetAcreageMax() {
	return 16000.f;
}

float CommerceMiddleBuilding::GetPower(AREA_TYPE area) {
	// 只在商店中密度分区上有权重，和其余类型的分区互斥，见building_commerce_middle.md。
	if (area == AREA_COMMERCE_MIDDLE) {
		return 1.f;
	}
	return 0.f;
}
