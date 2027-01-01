#include "building_residence_high.h"

#include "building_style.h"
#include "building_yard.h"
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
	// 楼体(footprint)的开间/进深比：进深=沿朝向的边，开间=垂直于朝向的边。
	float FrontageDepthRatio(int direction, const Quad& quad, const BuildingFootprintSpec& spec) {
		const float sizeX = spec.sizeRatioX * quad.GetSizeX(), sizeY = spec.sizeRatioY * quad.GetSizeY();
		const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
		const float depth = depthAlongX ? sizeX : sizeY, frontage = depthAlongX ? sizeY : sizeX;
		return depth > 0.f ? frontage / depth : 0.f;
	}
	// array：楼体开间/进深比超过这个值就改用array2(两份array左右并排)，免得房间被拉得太长。
	constexpr float kArrayDoubleRatio = 4.f;
	constexpr const char* kComponent = "component_residence";
	constexpr int kComponentId = 0;

	// 成套外墙配色，每栋随机一套；结构划分见building_residence_high.md"外观"。
	// wing：两翼、中央核心、一二层门厅、顶部退台层
	const std::initializer_list<building_style::Scheme> kWingSchemes = {
		{ { "wing", "RenderWhite" }, { "center", "PorcelainDark" }, { "gate", "StoneLight" }, { "top", "WoodSlat" } },
		{ { "wing", "RenderCream" }, { "center", "BrickBrown" }, { "gate", "StoneBeige" }, { "top", "RenderWhite" } },
		{ { "wing", "PorcelainBeige" }, { "center", "RenderClay" }, { "gate", "StoneDark" }, { "top", "RenderWhite" } },
		{ { "wing", "RenderBlue" }, { "center", "RenderWhite" }, { "gate", "StoneLight" }, { "top", "AluSilver" } },
	};
	// twin：两层裙房、东西两塔、空中连廊
	const std::initializer_list<building_style::Scheme> kTwinSchemes = {
		{ { "podium", "StoneLight" }, { "west", "TileBrick" }, { "east", "TileBrick" }, { "bridge", "AluDark" } },
		{ { "podium", "StoneDark" }, { "west", "RenderWhite" }, { "east", "RenderWhite" }, { "bridge", "AluSilver" } },
		{ { "podium", "StoneBeige" }, { "west", "RenderCream" }, { "east", "RenderClay" }, { "bridge", "AluDark" } },
	};
	// array：首层基座、主体、阳台竖条、后部楼梯电梯塔
	const std::initializer_list<building_style::Scheme> kArraySchemes = {
		{ { "base", "StoneLight" }, { "main", "RenderCream" }, { "balcony", "RenderWhite" }, { "tower", "BrickGrey" } },
		{ { "base", "StoneDark" }, { "main", "RenderWhite" }, { "balcony", "AluDark" }, { "tower", "RenderGrey" } },
		{ { "base", "StoneBeige" }, { "main", "RenderSage" }, { "balcony", "RenderWhite" }, { "tower", "PorcelainDark" } },
		{ { "base", "RoughcastGrey" }, { "main", "RenderClay" }, { "balcony", "RenderWhite" }, { "tower", "BrickWhite" } },
	};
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

	// 室内、屋面、铺地三种布局共用；外墙配色在LayoutWing/LayoutTwin/LayoutArray里各自选。
	building_style::ApplyInterior(*this, building_style::Interior::Residence);
	building_style::SetPavement(*this, "PaverGrey");

	// wing/twin/array三种布局，等概率选(side/nshape归中密度住宅，见building_residence_middle)。
	const int pick = GetRandom(3);
	if (pick == 0) LayoutWing(direction, quad);
	else if (pick == 1) LayoutTwin(direction, quad);
	else LayoutArray(direction, quad);
	// 水磨石折返楼梯，地下车库用工业楼梯、混凝土坡道 + 拉丝不锈钢轿厢。
	building_style::ApplyParts(*this, { building_style::Stair::Residence, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Concrete, building_style::Cabin::Residence });
	yard::Decorate(*this, quad, direction, groundTemplate, yard::Style::Garden);
}

void ResidenceHighBuilding::LayoutWing(int direction, const Quad& quad) {
	basements = 1;
	layers = 12 + GetRandom(12); // 地上12~23层随机(含最顶上的屋面层fr)，另有地下1层
	floorHeights.clear();
	floorHeights.push_back(0.35f); // 地下室
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	constexpr float size = 300.f; // 房间面积
	footprint = DepthLimitedFootprint(direction, quad, 4.f);

	building_style::ApplyScheme(*this, kWingSchemes);

	// 地下1层pg+(停车库)，1楼fg+-，2楼fl+-，3楼及以上fu+-。
	AssignFloor(-1, "preset_residence_wing_pg+", direction);
	AssignRoom(-1, 0, "room_parking", kComponent, kComponentId);
	AssignParking(-1, 0, 0, 0.4f, { "car" });
	AssignParking(-1, 0, 1, 0.4f, { "car" });
	groundTemplate = "preset_residence_wing_fg+-";
	AssignFloor(0, groundTemplate, direction);
	AssignFloor(1, "preset_residence_wing_fl+-", direction);
	for (int level = 2; level < layers; level++) {
		// 最顶上是屋面层fr(女儿墙、楼梯间，一间屋顶房放设备)；其下一层(最高住人层)换成fr+-(四周退进、有楼梯上屋顶)，single/row数量与fu+-一致。
		if (level == layers - 1) {
			AssignFloor(level, "preset_residence_wing_fr", direction);
			AssignRoomTag(level, 0, "roof", "room_roof", "component_empty", 0);
			continue;
		}
		AssignFloor(level, level == layers - 2 ? "preset_residence_wing_fr+-" : "preset_residence_wing_fu+-", direction);
		AssignRoomTag(level, 0, "flat", "room_flat", kComponent, kComponentId); // fu+-多出的两个single
		AssignRoomTag(level, 1, "flat", "room_flat", kComponent, kComponentId);
	}
	for (int level = 0; level < layers - 1; level++) { // 最顶上的屋面层fr没有住宅
		for (int row = 0; row < 4; row++) {
			ArrangeRowTag(level, row, "flat", size, "room_flat", kComponent, kComponentId);
		}
	}
	// 电梯到最高住人层(fr+-)，不到屋面层。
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

	building_style::ApplyScheme(*this, kTwinSchemes);

	// 地下1层停车库pg+；1楼fg+-、2楼fl+-各2个single(room_meeting党派会议室)+1个row(row切成400㎡的房间，1楼的row是餐厅，每个房间独立一个component_restaurant)；3楼起奇数楼fo+-、偶数楼fe+-，各4个row(联排)。电梯贯穿地下到顶层。
	groundTemplate = "preset_residence_twin_fg+-";
	AssignFloor(-1, "preset_residence_twin_pg+", direction); // 楼梯由Layout最后的building_style::ApplyParts统一填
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
			if (level == 0) ArrangeRowTag(level, 0, "restaurant", lowSize, "room_restaurant"); // 每间用抽到的餐厅房间自己的component
			else ArrangeRowTag(level, 0, "flat", lowSize, "room_flat", kComponent, kComponentId);
		} else {
			for (int row = 0; row < 4; row++) {
				ArrangeRowTag(level, row, "flat", size, "room_flat", kComponent, kComponentId);
			}
		}
	}
	for (int elevator = 0; elevator < 2; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, "preset_residence_twin_fr", direction);
	for (int slot = 0; slot < 2; slot++) AssignRoomTag(layers, slot, "roof", "room_roof", "component_empty", 0);
	layers++;
}

void ResidenceHighBuilding::LayoutArray(int direction, const Quad& quad) {
	basements = 2; // 地下2层pu+、地下1层pg+-，都是停车库
	layers = 18 + GetRandom(11); // 地上18~28层随机
	floorHeights.clear();
	floorHeights.push_back(0.35f); // 地下2层
	floorHeights.push_back(0.35f); // 地下1层
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	// 和wing/twin一样进深≤4、居中，开间两侧各留0.2。
	footprint = DepthLimitedFootprint(direction, quad, 4.f);

	building_style::ApplyScheme(*this, kArraySchemes);

	// 算完进深之后楼体开间/进深比大于kArrayDoubleRatio：改用array2(array横向压缩一半+右半边镜像)。
	// array2里元素的序号是"原来的在前、镜像的在后"：single/车位矩形/电梯的第i个，镜像是i+原数量。
	const bool doubled = FrontageDepthRatio(direction, quad, footprint) > kArrayDoubleRatio;
	const int copies = doubled ? 2 : 1;
	const std::string prefix = doubled ? "preset_residence_array2_" : "preset_residence_array_";

	// 两层停车库：每份1个single(room_parking)，这一份的停车位矩形都归入它：地下2层pu+每份4个，
	// 地下1层pg+-每份2个。楼梯由Layout最后的building_style::ApplyParts统一填。
	groundTemplate = prefix + "fg+-";
	AssignFloor(-2, prefix + "pu+", direction);
	AssignFloor(-1, prefix + "pg+-", direction);
	for (int level = -2; level <= -1; level++) {
		const int rects = level == -2 ? 4 : 2;
		for (int copy = 0; copy < copies; copy++) {
			AssignRoom(level, copy, "room_parking", kComponent, kComponentId);
			for (int rect = 0; rect < rects; rect++) {
				AssignParking(level, copy, copy * rects + rect, 0.4f, { "car" });
			}
		}
	}
	// 1楼fg+-，2楼起fu+-：每份8个single，0~3号是住宅，4~7号是阳台(room_balcony，目前是空房间)。
	for (int level = 0; level < layers; level++) {
		AssignFloor(level, prefix + (level == 0 ? "fg+-" : "fu+-"), direction);
		for (int slot = 0; slot < 8 * copies; slot++) {
			if (slot % 8 < 4) AssignRoomTag(level, slot, "flat", "room_flat", kComponent, kComponentId);
			else AssignRoom(level, slot, "room_balcony", kComponent, kComponentId);
		}
	}
	for (int elevator = 0; elevator < 2 * copies; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, prefix + "fr", direction);
	AssignRoomTag(layers, 0, "roof", "room_roof", "component_empty", 0);
	layers++;
}

void ResidenceHighBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 在井字中心lot(AREA_TEST)的某个角上占一块12x8(沿路x纵深，地图单位)，保证开局就有住宅、有市民可控制。
	// 同TrainStationBuilding::Assign的自适应思路：依次尝试4个方向，先找到可用空间的方向就用；
	// 看到的是先处理的建筑(火车站/机场)留下的最新freeLots状态。
	constexpr float kFrontage = 12.f;
	constexpr float kDepth = 8.f;

	for (const Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_TEST) continue;

		for (int dir = FACE_WEST; dir <= FACE_SOUTH; dir++) {
			const Lot* targetLot;
			float marginStart, marginEnd, depth;
			if (!lot->FindAdaptivePlacement(dir, kFrontage, kDepth, targetLot, marginStart, marginEnd, depth)) continue;

			// FindAdaptivePlacement现在随机贴临街边的一端；这里仍固定要贴这条边的起点角。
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
