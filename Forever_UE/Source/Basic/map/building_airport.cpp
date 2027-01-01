#include "building_airport.h"

#include "building_style.h"
#include "../traffic/station_common.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 成套外墙配色，每栋随机一套；结构划分见building_airport.md"外观"。
	// 航站主体、二楼候机厅、西翼、东翼(停机库并在各自的翼里)
	const std::initializer_list<building_style::Scheme> kSchemes = {
		{ { "main", "AluWhite" }, { "lounge", "GlassNavy" }, { "west", "PorcelainLight" }, { "east", "PorcelainLight" } },
		{ { "main", "PorcelainLight" }, { "lounge", "GlassGreen" }, { "west", "AluSilver" }, { "east", "AluSilver" } },
		{ { "main", "AluSilver" }, { "lounge", "GlassNavy" }, { "west", "PorcelainDark" }, { "east", "PorcelainDark" } },
	};

	// AddDecoration的position是模板朝北坐标(face=2)，Core再按direction做InversePoint；这里把它反推回去。
	// 和building_farm.cpp的NorthRatioToLocal是同一张表。qx/qy是整块quad的局部坐标(原点左上、地图单位)。
	PointParams DecorationPointForQuad(const BuildingFootprintSpec& fp, int face,
		float qx, float qy, float quadW, float quadH) {
		const float bodyW = fp.sizeRatioX * quadW, bodyH = fp.sizeRatioY * quadH;
		const float offsetX = (fp.centerRatioX - .5f) * quadW, offsetY = (fp.centerRatioY - .5f) * quadH;
		const float lx = (qx - quadW * .5f + bodyW * .5f - offsetX) / bodyW;
		const float ly = (qy - quadH * .5f + bodyH * .5f - offsetY) / bodyH;
		float nx = lx, ny = ly;
		switch (face) {
			case FACE_WEST: nx = 1.f - ly; ny = lx; break;
			case FACE_EAST: nx = ly; ny = 1.f - lx; break;
			case FACE_SOUTH: nx = 1.f - lx; ny = 1.f - ly; break;
			default: break;
		}
		return { nx, 0.f, ny, 0.f };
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
	// 航站楼只占贴路的前60%进深，后40%交给gap铺成机场停机坪；跑道中心线仍以整块quad为准(AirStation::Layout)。
	// 前60%与模板本身占用0..0.6的相对范围一致；缩进后剩余部分由BuildingElement的gap条带铺Asphalt。
	stationMod = "station_air";
	const int face = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;
	constexpr float kTerminalDepth = 0.6f;
	footprint = BuildingFootprintSpec();
	if (face == FACE_WEST || face == FACE_EAST) {
		footprint.sizeRatioX = kTerminalDepth;
		footprint.centerRatioX = face == FACE_WEST ? kTerminalDepth * 0.5f : 1.f - kTerminalDepth * 0.5f;
	} else {
		footprint.sizeRatioY = kTerminalDepth;
		footprint.centerRatioY = face == FACE_NORTH ? kTerminalDepth * 0.5f : 1.f - kTerminalDepth * 0.5f;
	}
	basements = 0;
	layers = 2;
	floorHeights = { 0.6f, 0.6f };

	constexpr const char* kComponent = "component_airport";
	constexpr int kComponentId = 0;
	building_style::ApplyInterior(*this, building_style::Interior::Station);
	building_style::ApplyScheme(*this, kSchemes);
	// 后身是机场停机坪：gap和layout里补的1楼室外pavement用同一张沥青材质，和航站楼里的地面区分开。
	building_style::SetPavement(*this, "Asphalt");
	// 两条跑道的两侧白线：长度/位置沿用AirStation的跑道(沿路0.3~0.7、进深0.7/0.9)，不另造一套坐标。
	// 线宽用进深的7.5%做中心线偏置：内线0.625、外线0.975(相对进深)，都在0.6~1.0的后身apron内。
	constexpr float kLineOffsetDepth = 0.075f, kLineWidth = 0.08f; // 地图单位: 线宽0.08=0.8m
	constexpr float kLineMeshLength = 0.2f, kLineMeshWidth = 0.012f; // 2m×0.12m的自制白线网格
	const float quadW = quad.GetSizeX(), quadH = quad.GetSizeY();
	const float lineLength = (face == FACE_WEST || face == FACE_EAST) ? quadH : quadW; // 通到整块quad的左右两端
	for (int runway = 0; runway < 2; runway++) {
		for (int side = -1; side <= 1; side += 2) {
			const float depth = kAirRunwayDepth[runway] + side * kLineOffsetDepth;
			const PointParams q = NearRoadPoint(face, 0.5f * (kAirRunwayAlong[0] + kAirRunwayAlong[1]), depth);
			DecorationSpec line;
			line.assetPath = "/Game/Asset/Basic/Building/Mesh/SM_Airport_RunwayEdge.SM_Airport_RunwayEdge";
			line.position = DecorationPointForQuad(footprint, face, q[0] * quadW + q[1], q[2] * quadH + q[3], quadW, quadH);
			// outdoor摆件的z是相对铺地顶面再加的；填0，白线网格自己的底面(z=0)就正贴地面，厚度往上长。
			line.z = 0.0f;
			line.scaleX = lineLength / kLineMeshLength;
			line.scaleY = kLineWidth / kLineMeshWidth;
			line.outdoor = true; // 常驻外壳，远看/从楼上俯瞰不会因楼体LOD被拆掉
			AddDecoration(line);
		}
	}
	// 1楼大厅airport_fg+(10间房+2个停机坪+2台电梯井+楼梯)，2楼airport_fu-(2间房+2台电梯井)。
	AssignFloor(0, "preset_station_plane_fg+", direction);
	AssignFloor(1, "preset_station_plane_fu-", direction);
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
	// 宽花岗岩直跑楼梯 + 加大不锈钢轿厢。
	building_style::ApplyParts(*this, { building_style::Stair::Residence, building_style::LineStair::Public, building_style::Stair::Industrial, building_style::Ramp::Concrete, building_style::Cabin::Public });
}

void AirportBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 已放机场的中心点，低密度商业区之间要互相离开kMinAirportDistance才再放一座。
	vector<pair<float, float>> airports;

	// jing路网的AREA_TEST中心地块固定放一座：FindAdaptivePlacement会看到先处理的建筑留下的最新freeLots状态
	// (处理顺序由BuildingFactory::GetRegisteredIds()决定，这里不关心)。占地(沿路x纵深)优先12x8，放不下退回7x4。
	constexpr float kFrontages[] = { 12.f, 7.f };
	constexpr float kDepths[] = { 8.f, 4.f };
	for (const Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_TEST) continue;

		bool placed = false;
		for (int size = 0; size < 2 && !placed; size++)
		for (int dir = FACE_WEST; dir <= FACE_SOUTH && !placed; dir++) {
			const Lot* targetLot;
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
	for (const Lot* lot : lots) {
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
