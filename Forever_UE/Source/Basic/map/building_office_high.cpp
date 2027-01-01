#include "building_office_high.h"

#include "building_style.h"
#include "building_yard.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 两种布局(2026-12-08，设计见building_office_high.md)，模板北=临街面，都由Saved/OfficeHighLayoutGen/gen_oh.py生成：
	//   L型      preset_common_lshape_*(通用模板，不限办公楼)：北翼+西翼，转角正方形外面一圈方框；北翼东头让出10m车道，院子东侧、南侧是车库坡道；
	//   底座塔楼 preset_office_t_*：1、2楼占满楼体，3楼往上是0.15~0.85的塔楼；1楼北边左右两侧是车库坡道。
	// 地下室奇数层(B1/B3)用po、偶数层(B2/B4)用pe，最底层用"+"版本(不往下开洞、楼梯不往下)。
	constexpr const char* kComponent = "component_office";
	constexpr const char* kOfficeRoom = "room_office"; // office tag的退化房间
	constexpr const char* kOfficeTag = "office";
	constexpr const char* kParkingRoom = "room_parking";
	constexpr float kOfficeAcreage = 300.f;        // 联排小办公室一间的面积(2026-12-08用户从100改成200，2026-12-11改成300：间数少了，房租也少)
	constexpr float kSideGap = 0.2f;               // 楼体四周和地块边线之间的空隙
	// L型两翼是固定宽度(外侧3m+联排10m+走廊4m+联排10m=27m，楼梯电梯也在这27m里)，北翼东头让出16m、西翼南头让出10m；
	// 院子里的车库坡道(8m宽)是固定距离：东侧在离南边24~48m、南侧在离东边24~48m(东南角留给车掉头、进停车位)。
	// 楼体开间、进深都大于6.0(地图单位，用户定)时这些都在楼体范围里，检查脚本check_oh.py从6.01验起。
	// 放不下L型就用底座塔楼(塔楼从5.5x5.5验起)。
	constexpr float kLMinSize = 6.f;
	constexpr float kTowerMinSize = 5.5f;          // 塔楼模板只在这个尺寸以上验过；再窄核心筒会和1楼车道重叠
	constexpr int kLElevators = 4;                 // L型：东北组2台 + 西南组2台
	constexpr int kTowerElevators = 8;             // 塔楼：核心东西各4台
	// 车位：两种布局每层地下室都是两个停车位矩形(layout "parkings" 0/1，用户2026-12-08在编辑器里画的，连同车行导航)，
	// 按4m一个切成小汽车位，车由Traffic按市民/组织所有权分配。(测完车行导航后去掉了开局预置的测试车辆)
	constexpr float kParkingSpacing = 0.4f;

	void AssignParkingRect(BuildingMod& mod, int level, int slot, int parkingIndex) {
		mod.AssignParking(level, slot, parkingIndex, kParkingSpacing, { "car" });
	}

	// 成套外墙配色，每栋随机一套；结构划分见building_office_high.md"外观"。
	// L型：转角块、北翼、西翼、外围方框、坡道口顶棚
	const std::initializer_list<building_style::Scheme> kLSchemes = {
		{ { "corner", "GlassNavy" }, { "north", "StoneLight" }, { "west", "StoneLight" }, { "frame", "ConcreteFair" }, { "canopy", "AluSilver" } },
		{ { "corner", "GlassGreen" }, { "north", "PorcelainDark" }, { "west", "PorcelainDark" }, { "frame", "ConcreteFair" }, { "canopy", "AluDark" } },
		{ { "corner", "StoneDark" }, { "north", "LongBrickBeige" }, { "west", "LongBrickBeige" }, { "frame", "AluWhite" }, { "canopy", "AluWhite" } },
		{ { "corner", "AluChampagne" }, { "north", "PorcelainBeige" }, { "west", "StoneBeige" }, { "frame", "ConcreteBoard" }, { "canopy", "AluChampagne" } },
	};
	// 塔楼：两层底座、塔身、屋顶的核心筒小屋
	const std::initializer_list<building_style::Scheme> kTowerSchemes = {
		{ { "podium", "StoneDark" }, { "tower", "GlassNavy" }, { "core", "AluDark" } },
		{ { "podium", "StoneLight" }, { "tower", "AluSilver" }, { "core", "RenderGrey" } },
		{ { "podium", "MarbleBlack" }, { "tower", "GlassGreen" }, { "core", "AluDark" } },
		{ { "podium", "PorcelainBeige" }, { "tower", "AluChampagne" }, { "core", "RenderWhite" } },
	};

	// 模板朝向face时，模板西边落在哪个世界方向(BuildingLayoutLibrary::InverseDirection(FACE_WEST, face))。
	// L型的西翼要对着第二条路，所以挑方向时要看这一边。
	int TemplateWest(int face) {
		switch (face) {
		case FACE_WEST: return FACE_SOUTH;
		case FACE_EAST: return FACE_NORTH;
		case FACE_SOUTH: return FACE_EAST;
		default: return FACE_WEST;
		}
	}

	bool HasRoad(const std::unordered_map<int, Road*>& roads, int dir) {
		auto it = roads.find(dir);
		return it != roads.end() && it->second;
	}

	// 地下第k层(1=B1)的模板后缀：奇偶层两套坡道位置，最底层不开洞。
	std::string BasementTemplate(const char* prefix, int k, int basements) {
		return std::string(prefix) + (k % 2 == 1 ? "po" : "pe") + (k == basements ? "+" : "+-");
	}
}

int OfficeHighBuilding::count = 0;

OfficeHighBuilding::OfficeHighBuilding() : id(count++) {
}

const char* OfficeHighBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void OfficeHighBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float OfficeHighBuilding::RandomAcreage() {
	return 8000.f + 8000.f * GetRandom(1000) / 1000.f; // 8000~16000线性随机
}

float OfficeHighBuilding::GetAcreageMin() {
	return 8000.f;
}

float OfficeHighBuilding::GetAcreageMax() {
	return 16000.f;
}

void OfficeHighBuilding::Layout(int& direction, const Quad& quad,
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

	// 楼体占满地块，四周各留kSideGap。
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	const float sizeRatioX = max(0.f, quadX - 2.f * kSideGap) / quadX;
	const float sizeRatioY = max(0.f, quadY - 2.f * kSideGap) / quadY;
	const float bodyX = sizeRatioX * quadX, bodyY = sizeRatioY * quadY;

	// L型能用的朝向：这一边有路、楼体开间和进深都够；其中西翼那一边也有路的(转角地块)优先。
	std::vector<int> lFaces, lCorner;
	if (bodyX > kLMinSize && bodyY > kLMinSize) {
		for (int face = 0; face < 4; face++) {
			if (!HasRoad(boundaryRoads, face)) continue;
			lFaces.push_back(face);
			if (HasRoad(boundaryRoads, TemplateWest(face))) lCorner.push_back(face);
		}
	}
	if (!lCorner.empty()) lFaces = lCorner;
	// 两种模板都放不下就留空地(和别的建筑mod一样把basements/layers置0)：不能硬套塔楼模板，
	// 否则窄长地块上居中的12m核心筒会和贴两边的8m车道重叠。
	const bool towerFits = bodyX >= kTowerMinSize && bodyY >= kTowerMinSize;
	if (lFaces.empty() && !towerFits) {
		basements = 0;
		layers = 0;
		return;
	}
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f, sizeRatioX, sizeRatioY };

	building_style::ApplyInterior(*this, building_style::Interior::Office);
	building_style::SetPavement(*this, GetRandom(2) == 0 ? "PaverGrey" : "OutdoorConcrete");

	basements = 2 + GetRandom(3);                  // 地下2~4层
	const int officeFloors = 8 + GetRandom(15);    // 地上8~22层
	if (!lFaces.empty() && GetRandom(2) == 0) {
		direction = lFaces[GetRandom(static_cast<int>(lFaces.size()))];
		LayoutL(direction, officeFloors);
		// 花岗岩折返楼梯(玻璃栏板)，地下车库用工业楼梯、环氧坡道 + 木饰面轿厢。
		building_style::ApplyParts(*this, { building_style::Stair::Office, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Epoxy, building_style::Cabin::Office });
		yard::Decorate(*this, quad, direction, "preset_common_lshape_fg+-", yard::Style::Office);
		return;
	}
	// 底座塔楼：短边朝路(2026-12-08用户改，原来长边朝路)，只有那条边确实有路时才采用。
	int preferredDirection = quadX > quadY ? FACE_WEST + GetRandom(2) : FACE_NORTH + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;
	LayoutTower(direction, officeFloors);
	// 同上。
	building_style::ApplyParts(*this, { building_style::Stair::Office, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Epoxy, building_style::Cabin::Office });
	yard::Decorate(*this, quad, direction, "preset_office_t_fg+-", yard::Style::Office);
}

void OfficeHighBuilding::LayoutL(int direction, int officeFloors) {
	// 地上officeFloors层办公 + 顶上多加一层屋面(fr：方框、女儿墙、楼梯间，3间屋顶房：转角、北翼、西翼)，所以layers比办公层多1。
	layers = officeFloors + 1;
	building_style::ApplyScheme(*this, kLSchemes);
	floorHeights.clear();
	for (int k = 0; k < basements; k++) floorHeights.push_back(0.4f);
	floorHeights.push_back(0.5f);                                    // 1楼门厅
	for (int level = 1; level < layers; level++) floorHeights.push_back(0.4f);

	for (int k = 1; k <= basements; k++) {
		AssignFloor(-k, BasementTemplate("preset_common_lshape_", k, basements), direction);
		AssignRoom(-k, 0, kParkingRoom, kComponent, 0);              // 整层一个停车大厅，归1楼那家公司(componentId 0)
		for (int parking = 0; parking < 2; parking++) AssignParkingRect(*this, -k, 0, parking);
	}
	for (int level = 0; level < officeFloors; level++) {
		AssignFloor(level, level == 0 ? "preset_common_lshape_fg+-" : "preset_common_lshape_fu+-", direction);
		// 4排联排办公室：0北翼北排、1北翼南排、2西翼西排、3西翼东排。按office tag逐间抽房间(退化成room_office)，
		// 每层一个component_office(componentId=层号，1楼那家带地下停车)。
		for (int row = 0; row < 4; row++) ArrangeRowTag(level, row, kOfficeTag, kOfficeAcreage, kOfficeRoom, kComponent, level);
	}
	AssignFloor(officeFloors, "preset_common_lshape_fr", direction);
	for (int slot = 0; slot < 3; slot++) AssignRoomTag(officeFloors, slot, "roof", "room_roof", "component_empty", 0);

	// 电梯井道：0/1东北组(北、南)，2/3西南组(西、东)，从最底层车库通到顶层办公层(不到fr)。
	for (int elevator = 0; elevator < kLElevators; elevator++) {
		AssignElevator(elevator, -basements, officeFloors - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
}

void OfficeHighBuilding::LayoutTower(int direction, int officeFloors) {
	layers = officeFloors;
	building_style::ApplyScheme(*this, kTowerSchemes);
	floorHeights.clear();
	for (int k = 0; k < basements; k++) floorHeights.push_back(0.4f);
	floorHeights.push_back(0.6f);                                    // 1楼大厅(北侧和2楼挑空连成两层高)
	for (int level = 1; level < layers; level++) floorHeights.push_back(0.4f);

	for (int k = 1; k <= basements; k++) {
		AssignFloor(-k, BasementTemplate("preset_office_t_", k, basements), direction);
		// 核心在正中，停车大厅按核心东西边线分成西(single 0)、东(single 1)两半，都归2楼那家公司(componentId 1，1楼没有办公室)。
		AssignRoom(-k, 0, kParkingRoom, kComponent, 1);
		AssignRoom(-k, 1, kParkingRoom, kComponent, 1);
		// 两个停车位矩形各在一半大厅里：用户画的顺序奇数层是0西1东、偶数层是0东1西。
		for (int parking = 0; parking < 2; parking++) AssignParkingRect(*this, -k, k % 2 == 1 ? parking : 1 - parking, parking);
	}
	AssignFloor(0, "preset_office_t_fg+-", direction);                // 1楼：整层大厅，没有房间
	AssignFloor(1, "preset_office_t_f2+-", direction);
	// 办公室按office tag逐间抽房间(退化成room_office)，每层一个component_office(componentId=层号)。
	AssignRoomTag(1, 0, kOfficeTag, kOfficeRoom, kComponent, 1);    // 2楼南侧大公共办公区
	for (int row = 0; row < 2; row++) ArrangeRowTag(1, row, kOfficeTag, kOfficeAcreage, kOfficeRoom, kComponent, 1);   // 2楼最外侧西、东小办公室
	for (int level = 2; level < layers; level++) {
		AssignFloor(level, "preset_office_t_fu+-", direction);
		AssignRoomTag(level, 0, kOfficeTag, kOfficeRoom, kComponent, level);     // 北侧大公共办公区
		AssignRoomTag(level, 1, kOfficeTag, kOfficeRoom, kComponent, level);     // 南侧大公共办公区
		for (int row = 0; row < 2; row++) ArrangeRowTag(level, row, kOfficeTag, kOfficeAcreage, kOfficeRoom, kComponent, level);
	}

	// 电梯井道：0~3西列(北->南)，4~7东列，从最底层车库通到顶层。
	for (int elevator = 0; elevator < kTowerElevators; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。核心筒在正中，分成南北两间屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, "preset_office_t_fr", direction);
	for (int slot = 0; slot < 2; slot++) AssignRoomTag(layers, slot, "roof", "room_roof", "component_empty", 0);
	layers++;
}

float OfficeHighBuilding::GetPower(AREA_TYPE area) {
	// 只在办公楼高密度分区上有权重，和其余类型的分区互斥，见building_office_high.md。
	if (area == AREA_OFFICE_HIGH) {
		return 1.f;
	}
	return 0.f;
}
