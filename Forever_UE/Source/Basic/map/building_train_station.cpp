#include "building_train_station.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 材质(2026-12-09)：layout的tag由Saved/StationLayoutTags/tag_stations.py按几何自动打。两翼外墙(outside_wing)石材/砖随机一种，
	// 中间大厅外墙(outside_hall)混凝土/涂料随机一种；内墙(inside)抹灰；室内地面和2楼挑空里的楼板(floor)花岗岩；
	// 屋顶(roof)粗混凝土；楼前后的室外地面(pavement)地砖。都是Megascans/Building下的素材文件夹。
	const char* const kWingWalls[] = { "Granite_Tiles_Facade_ukfkbbvfw", "Red_Brick_Wall_tgzpcj3bw", "Decorative_Stone_Tiles_vctnaiwo", "Slate_Stone_Wall_vixiefh" };
	const char* const kHallWalls[] = { "Smooth_Concrete_Wall_uhnlfbvn", "Cast_In_Situ_Concrete_sdmicisb", "Rough_Painted_Surface_sbzkzsp0" };
	constexpr const char* kInsideWall = "Fresh_Wall_Plaster_wi0oadulw";
	constexpr const char* kFloor = "Juparana_Brown_Granite_thekdavv";
	constexpr const char* kRoof = "Rough_Concrete_tjznfbrcw";
	constexpr const char* kPavement = "Concrete_Floor_Tiles_vl0mfjzfw";

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int TrainStationBuilding::count = 0;

TrainStationBuilding::TrainStationBuilding() : id(count++) {
}

const char* TrainStationBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void TrainStationBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 楼体占满整个Building区域(不像机场只占贴路一侧)，TrainStation::Layout的两条轨道/四个接口
	// (depthRatio 0.45/0.55)因此落在楼体范围之内，见station_*.md。
	stationMod = "station_train";
	footprint = BuildingFootprintSpec();   // 默认就是中心(0.5,0.5)、占满(1,1)
	basements = 0;
	layers = 3;
	floorHeights = { 0.75f, 0.75f, 1.0f };   // 1楼0.75、2楼0.75、3楼1.0，没有地下层

	constexpr const char* kComponent = "component_train_station";
	constexpr int kComponentId = 0;
	FloorAssetSpec assets;
	assets.stairMeshPath = "/Game/Asset/Building/Mesh/Stair_Line.Stair_Line";
	assets.floorMaterial = MegascansMaterial(kFloor);   // 没打tag的室内地面
	// 三层layout用到的墙面/地面/屋顶标签 -> 材质实例(标签名要和layout里的tag/wallTags一致)。
	SetSurfaceMaterial("outside_wing", MegascansMaterial(Pick(kWingWalls)));
	SetSurfaceMaterial("outside_hall", MegascansMaterial(Pick(kHallWalls)));
	SetSurfaceMaterial("inside", MegascansMaterial(kInsideWall));
	SetSurfaceMaterial("floor", MegascansMaterial(kFloor));
	SetSurfaceMaterial("roof", MegascansMaterial(kRoof));
	SetSurfaceMaterial("pavement", MegascansMaterial(kPavement));
	// 1楼大厅fg+(东翼超市+后仓、西翼售票厅、南北门厅安检、正中大堂)+2楼fl+-+3楼fu-(南北两间候车厅)，三层各有4台电梯，没有地下层
	AssignFloor(0, "preset_station_train_fg+", direction, assets);
	AssignFloor(1, "preset_station_train_fl+-", direction, assets);
	AssignFloor(2, "preset_station_train_fu-", direction, assets);
	AssignRoom(0, 0, "room_market", "component_market", 0);       // 东翼：超市，后仓是single 5(库存在后仓，没有它就没货卖)
	AssignRoom(0, 5, "room_warehouse", "component_market", 0);
	AssignRoom(0, 1, "room_ticket_hall", kComponent, kComponentId);
	AssignRoom(0, 2, "room_security", kComponent, kComponentId);
	AssignRoom(0, 3, "room_security", kComponent, kComponentId);
	AssignRoom(0, 4, "room_station_lobby", kComponent, kComponentId);
	// 3楼南北两个大厅是候车室(2026-12-11从corridor改成single)，新手教学导航到这里(地址后缀" 20000"=3楼第一间)。
	AssignRoom(2, 0, "room_train_station", kComponent, kComponentId);
	AssignRoom(2, 1, "room_train_station", kComponent, kComponentId);
	AssignElevator(0, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	AssignElevator(1, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	AssignElevator(2, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	AssignElevator(3, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
}

void TrainStationBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 一个中央车站(最靠近地图中心的高密度商业区) + 东南西北各一座(中/低密度商业区)，规则见building_train_station.md。
	constexpr float kMinEdge = 15.f;        // 沿路边长小于它拒绝
	constexpr float kFullEdgeMax = 20.f;    // 沿路边长小于它占满，否则只取一个角
	constexpr float kCornerFrontage = 15.f; // 取角时的沿路长度
	constexpr float kMinLotDepth = 5.f;     // 进深小于它拒绝
	constexpr float kFullDepthMax = 10.f;   // 进深不超过它占满，超过只占kBigDepth
	constexpr float kBigDepth = 7.5f;
	constexpr float kMinStationDistance = 200.f; // 任意两座车站所在地块之间的最小距离(外围站到中央站、外围站之间都适用)
	constexpr float kCos45 = 0.70710678f;

	struct Option { int direction; float frontage; float depth; };
	// 车站沿路方向(世界坐标单位向量，按地块旋转换算)：车站的轨道就沿它走。
	auto alongOf = [](Lot* lot, int dir, float& ax, float& ay) {
		bool alongLocalX = (dir == FACE_NORTH || dir == FACE_SOUTH);
		float rotation = lot->GetRotation();
		ax = alongLocalX ? cosf(rotation) : -sinf(rotation);
		ay = alongLocalX ? sinf(rotation) : cosf(rotation);
	};
	// 这块地能放车站的(朝向，沿路边长，进深)选项：朝向必须贴着路。
	auto optionsOf = [&](Lot* lot) {
		vector<Option> result;
		for (int dir = FACE_WEST; dir <= FACE_SOUTH; dir++) {
			if (!lot->GetBoundaryRoad(dir)) continue;
			bool alongLocalX = (dir == FACE_NORTH || dir == FACE_SOUTH);
			float frontage = alongLocalX ? lot->GetSizeX() : lot->GetSizeY();
			float depth = alongLocalX ? lot->GetSizeY() : lot->GetSizeX();
			if (frontage < kMinEdge || depth < kMinLotDepth) continue;
			result.push_back({ dir, frontage, depth });
		}
		return result;
	};
	auto emitOption = [&](Lot* lot, const Option& option) {
		LotPlacementRequest request;
		request.lot = lot;
		request.direction = option.direction;
		// 取角贴沿路方向的末端(机场贴起端)，同一块地两者共存时不重叠。
		request.marginStart = option.frontage < kFullEdgeMax ? 0.f : option.frontage - kCornerFrontage;
		request.marginEnd = 0.f;
		request.depth = option.depth <= kFullDepthMax ? option.depth : kBigDepth;
		emit(context, request);
	};

	// 中央车站：最靠近地图中心的能放的高密度商业区。
	vector<Lot*> centralCandidates;
	for (Lot* lot : lots) {
		if (lot && lot->GetArea() == AREA_COMMERCE_HIGH && !optionsOf(lot).empty()) centralCandidates.push_back(lot);
	}
	if (centralCandidates.empty()) {
		// 中央车站放不了：退化成在随机一块中/低密度商业区放一座车站(朝向不限)，route里它两端直线连到地图外。
		vector<Lot*> fallbackCandidates;
		for (Lot* lot : lots) {
			if (lot && (lot->GetArea() == AREA_COMMERCE_MIDDLE || lot->GetArea() == AREA_COMMERCE_LOW) && !optionsOf(lot).empty()) fallbackCandidates.push_back(lot);
		}
		if (fallbackCandidates.empty()) return;
		Lot* lot = fallbackCandidates[GetRandom(static_cast<int>(fallbackCandidates.size()))];
		vector<Option> lotOptions = optionsOf(lot);
		emitOption(lot, lotOptions[GetRandom(static_cast<int>(lotOptions.size()))]);
		return;
	}
	// 中央车站选最靠近地图中心的那块(Assign拿不到地图尺寸，用所有地块的外包围盒中心近似地图中心)。
	float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
	for (Lot* lot : lots) {
		if (!lot) continue;
		minX = min(minX, lot->GetPosX()); maxX = max(maxX, lot->GetPosX());
		minY = min(minY, lot->GetPosY()); maxY = max(maxY, lot->GetPosY());
	}
	float mapCenterX = (minX + maxX) * 0.5f, mapCenterY = (minY + maxY) * 0.5f;
	Lot* central = centralCandidates[0];
	float bestCenterDistance = 1e30f;
	for (Lot* lot : centralCandidates) {
		float distance = hypotf(lot->GetPosX() - mapCenterX, lot->GetPosY() - mapCenterY);
		if (distance < bestCenterDistance) { bestCenterDistance = distance; central = lot; }
	}
	vector<Option> centralOptions = optionsOf(central);
	const Option& centralOption = centralOptions[GetRandom(static_cast<int>(centralOptions.size()))];
	emitOption(central, centralOption);
	// 中央车站的走向(世界坐标)：外围车站必须落在它某一端的正前方，不然轨道从中央出来再拐去外围站会是钝角。
	float centralAx, centralAy;
	alongOf(central, centralOption.direction, centralAx, centralAy);

	// 东南西北各一座：地块中心到中央地块中心的距离>=200，连线和该方向轴线夹角<=45度(x比中央大就是东，y比中央大就是南)，
	// 连线和中央车站走向夹角<=45度(落在中央车站某一端的正前方)；选边时东西站取沿路方向更贴近东西的边、南北站取更贴近南北的边。
	vector<Lot*> placedLots;   // 已放外围车站的地块，后面的外围站要和它们保持距离
	const float directionX[4] = { 1.f, 0.f, -1.f, 0.f };  // 东、南、西、北
	const float directionY[4] = { 0.f, 1.f, 0.f, -1.f };
	for (int d = 0; d < 4; d++) {
		struct Candidate { Lot* lot; Option option; };
		vector<Candidate> candidates;
		for (Lot* lot : lots) {
			if (!lot || (lot->GetArea() != AREA_COMMERCE_MIDDLE && lot->GetArea() != AREA_COMMERCE_LOW)) continue;
			float dx = lot->GetPosX() - central->GetPosX(), dy = lot->GetPosY() - central->GetPosY();
			float distance = sqrtf(dx * dx + dy * dy);
			if (distance < kMinStationDistance) continue;
			// 和本次已经放下的其他外围车站也不能近于kMinStationDistance。
			bool tooClose = false;
			for (Lot* placed : placedLots) {
				if (hypotf(lot->GetPosX() - placed->GetPosX(), lot->GetPosY() - placed->GetPosY()) < kMinStationDistance) { tooClose = true; break; }
			}
			if (tooClose) continue;
			float ux = dx / distance, uy = dy / distance;
			if (ux * directionX[d] + uy * directionY[d] < kCos45 - 1e-4f) continue;
			// 连线和中央车站走向的夹角<=45度(走向是无向轴，取靠近这座站的那一端)：西南-东北走向的话，西站只能在西南端前方。
			if (fabsf(ux * centralAx + uy * centralAy) < kCos45 - 1e-4f) continue;
			// 选边：东/西站取沿路方向更贴近东西走向的那条边，南/北站取更贴近南北走向的(directionX/Y就是该方向的轴)。
			const Option* best = nullptr;
			float bestAlign = -1.f;
			vector<Option> lotOptions = optionsOf(lot);
			for (const Option& option : lotOptions) {
				float ax, ay;
				alongOf(lot, option.direction, ax, ay);
				float align = fabsf(ax * fabsf(directionX[d]) + ay * fabsf(directionY[d]));
				if (align > bestAlign) { bestAlign = align; best = &option; }
			}
			if (best) candidates.push_back({ lot, *best });
		}
		if (candidates.empty()) continue;
		const Candidate& pick = candidates[GetRandom(static_cast<int>(candidates.size()))];
		emitOption(pick.lot, pick.option);
		placedLots.push_back(pick.lot);
	}
}

float TrainStationBuilding::RandomAcreage() { return 2000.f; }

float TrainStationBuilding::GetAcreageMin() { return 2000.f; }

float TrainStationBuilding::GetAcreageMax() { return 2000.f; }

float TrainStationBuilding::GetPower(AREA_TYPE area) { return 0.f; }
