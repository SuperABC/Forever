#include "building_office_low.h"

#include "building_style.h"
#include "building_yard.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_residence";
	constexpr int kComponentId = 0;

	// 成套外墙配色，每栋随机一套；结构划分见building_office_low.md"外观"。
	// 外环、朝中庭的内环、两个门厅、中庭里的楼梯
	const std::initializer_list<building_style::Scheme> kSchemes = {
		{ { "outer", "ConcreteFair" }, { "court", "WoodSlat" }, { "gate", "StoneLight" }, { "stair", "RenderGrey" } },
		{ { "outer", "BrickRed" }, { "court", "RenderWhite" }, { "gate", "ConcreteBoard" }, { "stair", "RenderDark" } },
		{ { "outer", "LongBrickDark" }, { "court", "RenderCream" }, { "gate", "StoneBeige" }, { "stair", "RenderClay" } },
		{ { "outer", "RenderWhite" }, { "court", "WoodSlatDark" }, { "gate", "Slate" }, { "stair", "RenderGrey" } },
	};
}

int OfficeLowBuilding::count = 0;

OfficeLowBuilding::OfficeLowBuilding() : id(count++) {
}

const char* OfficeLowBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void OfficeLowBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float OfficeLowBuilding::RandomAcreage() {
	return 6000.f + 6000.f * GetRandom(1000) / 1000.f; // 6000~12000线性随机(2026-12-09用户改，原4000~8000)
}

float OfficeLowBuilding::GetAcreageMin() {
	return 6000.f;
}

float OfficeLowBuilding::GetAcreageMax() {
	return 12000.f;
}

void OfficeLowBuilding::Layout(int& direction, const Quad& quad,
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
	// 以下原先是从building_office_high原样搬来的(2026-12-07，高密度随后被清空)；后来改了材质、面积(6000~12000)和朝向(长边临街)。
	// 偏好方向：长边朝向正对的路(门口对着长边，用户2026-12-07改；高密度是短边)，只有boundaryRoads里确实有非空条目时才采用，
	// 否则保留上面兜底出来的direction。
	int preferredDirection = quad.GetSizeX() > quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;

	footprint = BuildingFootprintSpec{ 0.5f, 0.5f, 0.8f, 0.8f }; // 楼体占地块80%，居中
	// office_circle：地下1层pg+(停车库)，地上2层(1楼fg+-、2楼fu+-)；一楼/地下室行人导航2026-12-07重做过(Saved/OfficeLowLayoutGen/gen_ol.py)，
	// 一楼北边的导航线2026-12-09拆成三段(中段走门厅侧门中心)，不再限制楼体进深(原来要求<=80m)；用Saved/OfficeLowLayoutGen/check_ol.py验。
	basements = 1;
	layers = 2;
	floorHeights.clear();
	floorHeights.push_back(0.4f); // 地下室
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	building_style::ApplyInterior(*this, building_style::Interior::Office);
	building_style::ApplyScheme(*this, kSchemes);
	building_style::SetPavement(*this, "PaverGrey");

	constexpr const char* kComponent = "component_office";
	constexpr int kComponentId = 0;
	constexpr float size = 300.f; // 联排房间面积(2026-12-11从120改成300：间数少了，房租也少)

	AssignFloor(-1, "preset_office_circle_pg+", direction);
	AssignRoom(-1, 0, "room_parking", kComponent, kComponentId);
	AssignParking(-1, 0, 0, 0.4f, { "car" });
	AssignParking(-1, 0, 1, 0.4f, { "car" });
	// 1楼：4个single——0、1是西、东两个门厅(有楼梯，空着)，2、3是西北、东北角房；6排联排。
	AssignFloor(0, "preset_office_circle_fg+-", direction);
	for (int slot = 0; slot < 4; slot++) {
		AssignRoom(0, slot, slot < 2 ? "room_empty" : "room_office", kComponent, kComponentId);
	}
	for (int row = 0; row < 6; row++) {
		ArrangeRow(0, row, "room_office", size, kComponent, kComponentId);
	}
	AssignFloor(1, "preset_office_circle_fu+-", direction); // 5个single + 7个row，全是办公室
	for (int slot = 0; slot < 5; slot++) {
		AssignRoom(1, slot, "room_office", kComponent, kComponentId);
	}
	for (int row = 0; row < 7; row++) {
		ArrangeRow(1, row, "room_office", size, kComponent, kComponentId);
	}
	// 屋顶：只有两层的矮楼，屋面一圈(4间)做成喝茶晒太阳的露台。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, "preset_office_circle_fr", direction);
	for (int slot = 0; slot < 4; slot++) AssignRoomTag(layers, slot, "terrace", "room_terrace", "component_empty", 0);
	layers++;
	// 花岗岩折返楼梯(玻璃栏板)，地下车库用工业楼梯、环氧坡道(没有电梯)。
	building_style::ApplyParts(*this, { building_style::Stair::Office, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Epoxy, building_style::Cabin::Office });
	yard::Decorate(*this, quad, direction, "preset_office_circle_fg+-", yard::Style::Office);
}

float OfficeLowBuilding::GetPower(AREA_TYPE area) {
	// 只在办公楼低密度分区上有权重，和其余类型的分区互斥，见building_office_low.md。
	if (area == AREA_OFFICE_LOW) {
		return 1.f;
	}
	return 0.f;
}
