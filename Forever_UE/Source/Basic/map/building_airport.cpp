#include "building_airport.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 材质(2026-12-09)：layout的tag由Saved/StationLayoutTags/tag_stations.py按几何自动打。航站楼外墙(outside_terminal)随机一种，
	// 1楼两间停机库(single 0/1)外墙(outside_hangar)金属板/粗混凝土随机一种；内墙(inside)抹灰；室内地面大理石；屋顶(roof)粗混凝土。
	// 都是Megascans/Building下的素材文件夹。
	const char* const kTerminalWalls[] = { "Smooth_Concrete_Wall_uhnlfbvn", "Granite_Tiles_Facade_ukfkbbvfw", "Rough_Painted_Surface_sbzkzsp0" };
	const char* const kHangarWalls[] = { "Rusty_Boat_Hull_tdhidh0n", "Rough_Concrete_tjznfbrcw" };
	constexpr const char* kInsideWall = "Fresh_Wall_Plaster_wi0oadulw";
	constexpr const char* kFloor = "Rosso_Levanto_Marble_tgfwfcsc";
	constexpr const char* kRoof = "Rough_Concrete_tjznfbrcw";

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int AirportBuilding::count = 0;

AirportBuilding::AirportBuilding() : id(count++) {
}

const char* AirportBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void AirportBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 楼体占满整个Building区域(默认footprint，同火车站)，AirStation::Layout的两条跑道(depthRatio 0.7/0.9)因此落在楼体范围之内。
	stationMod = "station_air";
	footprint = BuildingFootprintSpec();   // 默认就是中心(0.5,0.5)、占满(1,1)
	basements = 0;
	layers = 2;
	floorHeights = { 0.6f, 0.6f };

	constexpr const char* kComponent = "component_airport";
	constexpr int kComponentId = 0;
	FloorAssetSpec assets;
	assets.stairMeshPath = "/Game/Asset/Building/Mesh/Stair_Line.Stair_Line";
	assets.floorMaterial = MegascansMaterial(kFloor);   // 没打tag的室内地面
	SetSurfaceMaterial("outside_terminal", MegascansMaterial(Pick(kTerminalWalls)));
	SetSurfaceMaterial("outside_hangar", MegascansMaterial(Pick(kHangarWalls)));
	SetSurfaceMaterial("inside", MegascansMaterial(kInsideWall));
	SetSurfaceMaterial("roof", MegascansMaterial(kRoof));
	// 1楼大厅airport_fg+(10间房+2个停机坪+2台电梯井+楼梯)，2楼airport_fu-(2间房+2台电梯井)。
	AssignFloor(0, "preset_station_plane_fg+", direction, assets);
	AssignFloor(1, "preset_station_plane_fu-", direction, assets);
	// 1楼10个single：0、1停机库；2、3西北、东北角是员工办公室；临街一排 5出站口、7自助值机、9安检；
	// 后排 4行李提取、6空着、8空着(安检之后上楼的地方)。2楼两间都是候机厅。
	const char* kGroundRooms[10] = { "room_empty", "room_empty", "room_airport_office", "room_airport_office", "room_baggage",
		"room_arrival", "room_empty", "room_checkin", "room_empty", "room_security" };
	for (int slot = 0; slot < 10; slot++) AssignRoom(0, slot, kGroundRooms[slot], kComponent, kComponentId);
	for (int slot = 0; slot < 2; slot++) AssignRoom(1, slot, "room_airport", kComponent, kComponentId);
	// 1楼2个停机坪(layout的parkings 0~1，各自和single 0~1同一个矩形)：spacing=-1=整个矩形就是一个机位，
	// 所以矩形多宽都只会有一架飞机(机场占地随地块变，不能靠固定间距凑)。机位归入矩形对应的空房。
	// stocked：开局每个机位停一架飞机(飞机没有主人，不走grant_vehicle)。offRoad：机位在停机坪上，不接公路(layout里没有车行连接)。
	for (int i = 0; i < 2; i++) {
		ParkingSlotSpec spec;
		spec.parkingIndex = i;
		spec.spacing = -1.f;
		spec.categories = { "plane" };
		spec.stocked = true;
		spec.offRoad = true;
		AssignParking(0, i, spec);
	}
	// 两层各2台电梯，3台电梯井编号同layout的elevators。
	AssignElevator(0, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	AssignElevator(1, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
}

void AirportBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 已放机场的中心点，低密度商业区之间要互相离开kMinAirportDistance才再放一座。
	vector<pair<float, float>> airports;

	// jing路网的AREA_TEST中心地块固定放一座：FindAdaptivePlacement会看到先处理的建筑留下的最新freeLots状态
	// (处理顺序由BuildingFactory::GetRegisteredIds()决定，这里不关心)。占地(沿路x纵深)优先12x8，放不下退回7x4。
	constexpr float kFrontages[] = { 12.f, 7.f };
	constexpr float kDepths[] = { 8.f, 4.f };
	for (Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_TEST) continue;

		bool placed = false;
		for (int size = 0; size < 2 && !placed; size++)
		for (int dir = FACE_WEST; dir <= FACE_SOUTH && !placed; dir++) {
			Lot* targetLot;
			float marginStart, marginEnd, depth;
			if (!lot->FindAdaptivePlacement(dir, kFrontages[size], kDepths[size], targetLot, marginStart, marginEnd, depth)) continue;

			// 余量全挪到marginStart，贴另一端的角(和火车站相反)，两者同在一条边时占两个对角。
			marginStart += marginEnd;
			marginEnd = 0.f;

			LotPlacementRequest request;
			request.lot = targetLot;
			request.adaptiveParent = (targetLot != lot) ? lot : nullptr;
			request.direction = dir;
			request.marginStart = marginStart;
			request.marginEnd = marginEnd;
			request.depth = depth;
			emit(context, request);
			airports.push_back({ lot->GetPosX(), lot->GetPosY() });
			placed = true;
		}
		break;
	}

	// 低密度商业区：取最长边为沿路方向，规则见building_airport.md。
	constexpr float kMinEdge = 20.f;        // 最长边小于它跳过
	constexpr float kFullEdgeMax = 40.f;    // 最长边小于它沿路占满，否则取一个角
	constexpr float kCornerFrontage = 30.f; // 取角时的沿路长度
	constexpr float kMinDepth = 10.f;       // 进深小于它跳过
	constexpr float kFullDepthMax = 20.f;   // 进深不超过它占满，超过只占kBigDepth
	constexpr float kBigDepth = 15.f;
	constexpr float kMinAirportDistance = 800.f;
	for (Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_COMMERCE_LOW) continue;

		bool alongX = lot->GetSizeX() >= lot->GetSizeY();
		float edge = alongX ? lot->GetSizeX() : lot->GetSizeY();
		float lotDepth = alongX ? lot->GetSizeY() : lot->GetSizeX();
		if (edge < kMinEdge || lotDepth < kMinDepth) continue;

		bool tooClose = false;
		for (const auto& airport : airports) {
			float dx = lot->GetPosX() - airport.first, dy = lot->GetPosY() - airport.second;
			if (dx * dx + dy * dy <= kMinAirportDistance * kMinAirportDistance) { tooClose = true; break; }
		}
		if (tooClose) continue;

		// 沿路方向的两侧里取有边界道路的一侧。
		int dirs[2] = { alongX ? FACE_NORTH : FACE_WEST, alongX ? FACE_SOUTH : FACE_EAST };
		int direction = -1;
		for (int dir : dirs) {
			if (lot->GetBoundaryRoad(dir)) { direction = dir; break; }
		}
		if (direction < 0) continue;

		LotPlacementRequest request;
		request.lot = lot;
		request.direction = direction;
		request.marginStart = 0.f;
		request.marginEnd = edge < kFullEdgeMax ? 0.f : edge - kCornerFrontage;
		request.depth = lotDepth <= kFullDepthMax ? lotDepth : kBigDepth;
		emit(context, request);
		airports.push_back({ lot->GetPosX(), lot->GetPosY() });
	}
}

float AirportBuilding::RandomAcreage() { return 2000.f; }

float AirportBuilding::GetAcreageMin() { return 2000.f; }

float AirportBuilding::GetAcreageMax() { return 2000.f; }

float AirportBuilding::GetPower(AREA_TYPE area) { return 0.f; }
