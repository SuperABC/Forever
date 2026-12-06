#include "building_residence_high.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 楼体摆法(wing/twin)：朝向轴(进深)上最多maxDepth(地图单位)，地块没这么深就占满，更深就取
	// maxDepth并居中；垂直于进深的方向(开间)居中，两侧各留kSideGap的空隙。
	BuildingFootprintSpec DepthLimitedFootprint(int direction, const Quad& quad, float maxDepth) {
		constexpr float kSideGap = 0.2f;
		BuildingFootprintSpec spec{ 0.5f, 0.5f, 1.f, 1.f };
		if (direction == FACE_WEST || direction == FACE_EAST) {
			spec.sizeRatioX = min(maxDepth, quad.GetSizeX()) / quad.GetSizeX();
			spec.sizeRatioY = max(0.f, quad.GetSizeY() - 2.f * kSideGap) / quad.GetSizeY();
		} else {
			spec.sizeRatioY = min(maxDepth, quad.GetSizeY()) / quad.GetSizeY();
			spec.sizeRatioX = max(0.f, quad.GetSizeX() - 2.f * kSideGap) / quad.GetSizeX();
		}
		return spec;
	}
	constexpr const char* kComponent = "component_residence";
	constexpr int kComponentId = 0;
	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int ResidenceHighBuilding::count = 0;

ResidenceHighBuilding::ResidenceHighBuilding() : id(count++) {
}

const char* ResidenceHighBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ResidenceHighBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 挂示例脚本entity_event(进出事件只发给这个实体自己的Script)，见Resource/Story/entity_event.script。
	milestoneNames = { "entity_event" };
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
	// 偏好方向(两种布局相同)：长边朝向正对的路，
	// 只有boundaryRoads里确实有非空条目时才采用，否则保留上面兜底出来的direction(否则outside端点会查不到路)。
	int preferredDirection = quad.GetSizeX() > quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;

	// 标签->材质在LayoutWing/LayoutTwin里各自登记。楼体与建筑范围之间的空隙铺人行道材质。
	gapMaterial = MegascansMaterial("Damaged_Asphalt_vb1jcedg"); // 和wing/twin的pavement一致

	// 只有wing/twin两种布局，等概率选(side/nshape归中密度住宅，见building_residence_middle)。
	if (GetRandom(2) == 0) LayoutWing(direction, quad);
	else LayoutTwin(direction, quad);
}

void ResidenceHighBuilding::LayoutWing(int direction, const Quad& quad) {
	basements = 1;
	layers = 12 + GetRandom(12); // 地上12~23层随机(含最顶上只有屋面的fr层)，另有地下1层
	floorHeights.clear();
	floorHeights.push_back(0.35f); // 地下室
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	constexpr float size = 300.f; // 房间面积
	footprint = DepthLimitedFootprint(direction, quad, 4.f);

	// wing各层layout里的标签 -> Megascans材质实例；inside_*不登记，退回默认材质。
	SetSurfaceMaterial("outside_center", MegascansMaterial("Stucco_pgcffjp0"));
	SetSurfaceMaterial("outside_gate", MegascansMaterial("Building_Wall_Brick_Yellow_thklcbdk"));
	SetSurfaceMaterial("outside_wing", MegascansMaterial("Rough_Painted_Surface_sbzkzsp0"));
	SetSurfaceMaterial("pavement", MegascansMaterial("Damaged_Asphalt_vb1jcedg"));
	SetSurfaceMaterial("roof", MegascansMaterial("Roughcast_Wall_ulmkcf3g"));

	// 地下1层pg+(停车库)，1楼fg+-，2楼fl+-，3楼及以上fu+-。
	AssignFloor(-1, "preset_residence_wing_pg+", direction);
	AssignRoom(-1, 0, "room_parking", kComponent, kComponentId);
	AssignParking(-1, 0, 0, 0.4f, { "car" });
	AssignParking(-1, 0, 1, 0.4f, { "car" });
	AssignFloor(0, "preset_residence_wing_fg+-", direction);
	AssignFloor(1, "preset_residence_wing_fl+-", direction);
	for (int level = 2; level < layers; level++) {
		// 最顶上再加一层屋面层fr(只有地面、没有房间)；其下一层(最高住人层)换成顶层模板fr-(没有楼梯、天花板是屋顶)，single/row数量与fu+-一致。
		if (level == layers - 1) {
			AssignFloor(level, "preset_residence_wing_fr", direction);
			continue;
		}
		AssignFloor(level, level == layers - 2 ? "preset_residence_wing_fr-" : "preset_residence_wing_fu+-", direction);
		AssignRoom(level, 0, "room_residence", kComponent, kComponentId); // fu+-多出的两个single
		AssignRoom(level, 1, "room_residence", kComponent, kComponentId);
	}
	for (int level = 0; level < layers - 1; level++) { // 最顶上的屋面层fr没有房间
		for (int row = 0; row < 4; row++) {
			ArrangeRow(level, row, "room_residence", size, kComponent, kComponentId);
		}
	}
	// 电梯到最高住人层(fr-)，不到屋面层。
	AssignElevator(0, -basements, layers - 2, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	AssignElevator(1, -basements, layers - 2, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
}

void ResidenceHighBuilding::LayoutTwin(int direction, const Quad& quad) {
	basements = 1;
	layers = 15 + GetRandom(12);
	floorHeights.clear();
	floorHeights.push_back(0.35f); // 地下室
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	constexpr float size = 200.f; // 联排房间面积
	constexpr float lowSize = 400.f; // 1、2楼联排房间面积
	footprint = DepthLimitedFootprint(direction, quad, 4.f);

	// twin各层layout里的标签 -> Megascans材质实例；inside_*不登记，退回默认材质。corridor是fe+-里中间走廊那块地面。
	SetSurfaceMaterial("outside_base", MegascansMaterial("Rough_Concrete_Floor_vknhaf3"));
	SetSurfaceMaterial("outside_stick", MegascansMaterial("Granite_Tiles_Facade_ukfkbbvfw"));
	SetSurfaceMaterial("outside_corridor", MegascansMaterial("Dirty_Concrete_Floor_tjencicew"));
	SetSurfaceMaterial("pavement", MegascansMaterial("Damaged_Asphalt_vb1jcedg"));
	SetSurfaceMaterial("corridor", MegascansMaterial("Rough_Concrete_Floor_vknhaf3"));

	// 地下1层停车库pg+；1楼fg+-、2楼fl+-各2个single(room_meeting党派会议室)+1个row(row切成400㎡的房间，1楼的row是餐厅，每个房间独立一个component_restaurant)；3楼起奇数楼fo+-、偶数楼fe+-，各4个row(联排)。电梯贯穿地下到顶层。
	AssignFloor(-1, "preset_residence_twin_pg+", direction); // 楼梯用默认的Stair_Return
	AssignRoom(-1, 0, "room_parking", kComponent, kComponentId);
	AssignParking(-1, 0, 0, 0.4f, { "car" });
	AssignParking(-1, 0, 1, 0.4f, { "car" });
	for (int level = 0; level < layers; level++) {
		// level 0是1楼：3楼(level 2)起奇数楼fo+-、偶数楼fe+-。
		const char* templateName = level == 0 ? "preset_residence_twin_fg+-"
			: level == 1 ? "preset_residence_twin_fl+-"
			: (level + 1) % 2 == 1 ? "preset_residence_twin_fo+-" : "preset_residence_twin_fe+-";
		AssignFloor(level, templateName, direction);
		if (level <= 1) {
			for (int slot = 0; slot < 2; slot++) {
				// 1、2楼的两个single是党派会议室(党派mod通过Get "random room"挑其中一间)，不再是住宅。
				AssignRoom(level, slot, "room_meeting", "component_meeting", 0);
			}
			if (level == 0) ArrangeRowEach(level, 0, "room_restaurant", lowSize, "component_restaurant");
			else ArrangeRow(level, 0, "room_residence", lowSize, kComponent, kComponentId);
		} else {
			for (int row = 0; row < 4; row++) {
				ArrangeRow(level, row, "room_residence", size, kComponent, kComponentId);
			}
		}
	}
	for (int elevator = 0; elevator < 2; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
}

void ResidenceHighBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 在井字中心lot(AREA_TEST)的某个角上占一块12x8(沿路x纵深，地图单位)，保证开局就有住宅、有市民可控制。
	// 同TrainStationBuilding::Assign的自适应思路：依次尝试4个方向，先找到可用空间的方向就用；
	// 看到的是先处理的建筑(火车站/机场)留下的最新freeLots状态。
	constexpr float kFrontage = 12.f;
	constexpr float kDepth = 8.f;

	for (Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_TEST) continue;

		for (int dir = FACE_WEST; dir <= FACE_SOUTH; dir++) {
			Lot* targetLot;
			float marginStart, marginEnd, depth;
			if (!lot->FindAdaptivePlacement(dir, kFrontage, kDepth, targetLot, marginStart, marginEnd, depth)) continue;

			// FindAdaptivePlacement给的是居中的margin：余量全挪到marginEnd，贴这条边的起点角。
			marginEnd += marginStart;
			marginStart = 0.f;

			LotPlacementRequest request;
			request.lot = targetLot;
			request.adaptiveParent = (targetLot != lot) ? lot : nullptr;
			request.direction = dir;
			request.marginStart = marginStart;
			request.marginEnd = marginEnd;
			request.depth = depth;
			emit(context, request);
			return;
		}
		return; // 中心lot只有一个
	}
}

float ResidenceHighBuilding::RandomAcreage() {
	const float r = GetRandom(1000) / 1000.f;
	return 4000.f + 12000.f * r * r; // 4000~16000按平方随机(偏向小面积)
}

float ResidenceHighBuilding::GetAcreageMin() {
	return 4000.f;
}

float ResidenceHighBuilding::GetAcreageMax() {
	return 16000.f;
}

float ResidenceHighBuilding::GetPower(AREA_TYPE area) {
	// 只在住宅高密度分区上有权重，和其余类型的分区互斥，见building_residence_high.md。
	if (area == AREA_RESIDENCE_HIGH) {
		return 1.f;
	}
	return 0.f;
}
