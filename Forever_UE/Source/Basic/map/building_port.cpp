#include "building_port.h"

#include "common/utility.h"

#include <string>

using namespace std;

namespace {
	// preset_station_ship_fg.layout里船位(parkings)的个数。
	constexpr int kBoatSlotCount = 8;
	// preset_station_ship_fg.layout里single(房间)的个数。

	// 材质(2026-12-09)：layout的tag由Saved/StationLayoutTags/tag_stations.py按几何自动打。地上外墙(outside_port)随机一种，
	// 地下插进水里那一圈墙(outside_base)长青苔的混凝土；内墙(inside)光面混凝土；室内地面污渍混凝土；屋顶(roof)粗混凝土；
	// 伸进水面的栈桥(pier)木地板。都是Megascans/Building下的素材文件夹。
	const char* const kPortWalls[] = { "Rusty_Boat_Hull_tdhidh0n", "Red_Brick_Wall_tgzpcj3bw", "Smooth_Concrete_Wall_uhnlfbvn" };
	constexpr const char* kBaseWall = "Mossy_Shuttered_Concrete_Wall_uitmebudy";
	constexpr const char* kInsideWall = "Smooth_Concrete_Wall_uhnlfbvn";
	constexpr const char* kFloor = "Stained_Concrete_Floor_ukfpacjcw";
	constexpr const char* kRoof = "Rough_Concrete_tjznfbrcw";
	constexpr const char* kPier = "Wooden_Floor_wdipfjw";

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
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
	FloorAssetSpec assets;
	assets.floorMaterial = MegascansMaterial(kFloor);   // 没打tag的室内地面
	SetSurfaceMaterial("outside_port", MegascansMaterial(Pick(kPortWalls)));
	SetSurfaceMaterial("outside_base", MegascansMaterial(kBaseWall));
	SetSurfaceMaterial("inside", MegascansMaterial(kInsideWall));
	SetSurfaceMaterial("roof", MegascansMaterial(kRoof));
	SetSurfaceMaterial("pier", MegascansMaterial(kPier));
	AssignFloor(-1, "preset_station_ship_bg", direction, assets);
	AssignFloor(0, "preset_station_ship_fg", direction, assets);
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

void PortBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 港口只靠路网预设落地(Map::PlacePresets)，不参与自动选址。
}

float PortBuilding::RandomAcreage() { return 2000.f; }

float PortBuilding::GetAcreageMin() { return 2000.f; }

float PortBuilding::GetAcreageMax() { return 2000.f; }

float PortBuilding::GetPower(AREA_TYPE area) { return 0.f; }
