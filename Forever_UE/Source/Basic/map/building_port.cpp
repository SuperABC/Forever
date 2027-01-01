#include "building_port.h"

#include "building_style.h"
#include "common/utility.h"

#include <string>

using namespace std;

namespace {
	// preset_station_ship_fg.layout里船位(parkings)的个数。
	constexpr int kBoatSlotCount = 8;

	// 成套外墙配色，每栋随机一套；结构划分见building_port.md"外观"。
	// 客运楼、插进水里的基座
	const std::initializer_list<building_style::Scheme> kSchemes = {
		{ { "port", "TileTeal" }, { "base", "ConcreteRough" } },
		{ { "port", "RenderWhite" }, { "base", "ConcreteRough" } },
		{ { "port", "TileWhite" }, { "base", "ConcreteBoard" } },
	};
}

int PortBuilding::count = 0;

PortBuilding::PortBuilding() : id(count++) {
}

const char* PortBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void PortBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 楼体占满整个Building区域(默认footprint)；建筑本身不重要，只是把船放出来：靠路一侧一间小房，
	// 远离路的一侧(水面)8个船位。模板preset_station_ship_fg(地上)/preset_station_ship_bg(地下)见Resource/Layouts。
	footprint = BuildingFootprintSpec();
	// 地下1层20米(2.0地图单位)只是一圈墙(layout里的corridor)，不是房间：让墙插到水面以下，一楼不会浮在水面上。
	// 这一层不AssignRoom、不分船位。
	basements = 1;
	layers = 1;
	floorHeights = { 2.0f, 0.6f }; // 下标=basements+level：地下1层、地上1层

	constexpr const char* kComponent = "component_port";
	constexpr int kComponentId = 0;
	building_style::ApplyInterior(*this, building_style::Interior::Station);
	building_style::ApplyScheme(*this, kSchemes);
	building_style::SetPavement(*this, "OutdoorConcrete");
	building_style::Set(*this, "pier", "Deck");
	AssignFloor(-1, "preset_station_ship_bg", direction);
	AssignFloor(0, "preset_station_ship_fg", direction);
	// 一楼5个single(preset_station_ship_fg)：0通栈桥的横厅=候船厅(船位归入它)、1西北角=售票厅、3临街主厅=大屏和安检、
	// 2东北角=超市、4是它的后仓(库存在后仓，没有它就没货卖)。
	AssignRoom(0, 0, "room_port", kComponent, kComponentId);
	AssignRoom(0, 1, "room_ticket_hall", kComponent, kComponentId);
	AssignRoom(0, 3, "room_port_hall", kComponent, kComponentId);
	AssignRoom(0, 2, "room_market", "component_market", 0);
	AssignRoom(0, 4, "room_warehouse", "component_market", 0);
	// 8个船位(fg layout的parkings 0~7)都归入这间小房；stocked：开局每个船位停一艘船(船没有主人，不走grant_vehicle)。
	// spacing=-1=整个矩形一个船位，矩形多大都只停一艘。offRoad：船位在水里，不接公路(layout里没有车行连接)。
	for (int parkingIndex = 0; parkingIndex < kBoatSlotCount; parkingIndex++) {
		ParkingSlotSpec spec;
		spec.parkingIndex = parkingIndex;
		spec.spacing = -1.f;
		spec.categories = { "boat" };
		spec.stocked = true;
		spec.offRoad = true;
		AssignParking(0, 0, spec);
	}
}

void PortBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 港口只靠路网预设落地(Map::PlacePresets)，不参与自动选址。
}

float PortBuilding::RandomAcreage() { return 2000.f; }

float PortBuilding::GetAcreageMin() { return 2000.f; }

float PortBuilding::GetAcreageMax() { return 2000.f; }

float PortBuilding::GetPower(AREA_TYPE area) { return 0.f; }
