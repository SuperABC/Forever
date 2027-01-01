#include "building_residence_middle.h"

#include "building_style.h"
#include "building_yard.h"
#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 楼体摆法(side)：朝向轴(进深)上最多maxDepth(地图单位)，地块没这么深就占满，更深就取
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
	// side：楼体开间/进深比超过这个值就改用side2(两份side左右并排)，免得房间被拉得太长。
	constexpr float kSideDoubleRatio = 4.f;
	// nshape：楼体进深(地图单位，1=10m)小于这个值就不盖楼，见LayoutNshape。
	constexpr float kNshapeMinDepth = 4.f;
	constexpr const char* kComponent = "component_residence";
	constexpr int kComponentId = 0;

	// 成套外墙配色，每栋随机一套；结构划分见building_residence_middle.md"外观"。
	// side：主体、两条门厅竖条、后凸的电梯间
	const std::initializer_list<building_style::Scheme> kSideSchemes = {
		{ { "main", "BrickRed" }, { "gate", "BrickWhite" }, { "elevator", "RenderDark" } },
		{ { "main", "RenderWhite" }, { "gate", "BrickBrown" }, { "elevator", "RenderGrey" } },
		{ { "main", "BrickYellow" }, { "gate", "RenderWhite" }, { "elevator", "BrickGrey" } },
		{ { "main", "RoughcastBeige" }, { "gate", "StoneDark" }, { "elevator", "RenderClay" } },
	};
	// nshape：前排中段、两翼、后凸的楼梯电梯、门廊
	const std::initializer_list<building_style::Scheme> kNshapeSchemes = {
		{ { "front", "BrickBrown" }, { "wing", "RenderWhite" }, { "stair", "RenderBlue" }, { "porch", "StoneLight" } },
		{ { "front", "BrickRed" }, { "wing", "RenderCream" }, { "stair", "RenderGrey" }, { "porch", "StoneBeige" } },
		{ { "front", "RenderWhite" }, { "wing", "BrickGrey" }, { "stair", "RenderDark" }, { "porch", "WoodSlat" } },
		{ { "front", "TileTeal" }, { "wing", "RenderWhite" }, { "stair", "RenderDark" }, { "porch", "StoneLight" } },
	};
}

int ResidenceMiddleBuilding::count = 0;

ResidenceMiddleBuilding::ResidenceMiddleBuilding() : id(count++) {
}

const char* ResidenceMiddleBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ResidenceMiddleBuilding::Layout(int& direction, const Quad& quad,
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

	// 室内、屋面、铺地两种布局共用；外墙配色在LayoutSide/LayoutNshape里各自选。
	building_style::ApplyInterior(*this, building_style::Interior::Residence);
	building_style::SetPavement(*this, "PaverRed");

	// 只有side/nshape两种布局，等概率选(原来在高密度住宅里，2026-12-05挪过来)。
	if (GetRandom(2) == 0) LayoutSide(direction, quad);
	else LayoutNshape(direction, quad);
	if (layers > 0) yard::Decorate(*this, quad, direction, groundTemplate, yard::Style::Garden);
}

void ResidenceMiddleBuilding::LayoutSide(int direction, const Quad& quad) {
	basements = 0; // 没有地下室
	layers = 5 + GetRandom(5);
	floorHeights.clear();
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	footprint = DepthLimitedFootprint(direction, quad, 3.f);

	building_style::ApplyScheme(*this, kSideSchemes);

	// 算完进深之后楼体开间/进深比大于kSideDoubleRatio：改用side2(side横向压缩一半+右半边镜像)。
	// side2里元素的序号是"原来的在前、镜像的在后"，single和电梯的数量都翻倍。
	const bool doubled = FrontageDepthRatio(direction, quad, footprint) > kSideDoubleRatio;
	const int copies = doubled ? 2 : 1;
	const std::string prefix = doubled ? "preset_residence_side2_" : "preset_residence_side_";

	// 1楼fg+，往上都是fu+-(顶层的楼梯通屋顶)；每份8个single、4个电梯井道，电梯贯穿全楼。
	groundTemplate = prefix + "fg+";
	for (int level = 0; level < layers; level++) {
		const char* suffix = level == 0 ? "fg+" : "fu+-";
		AssignFloor(level, prefix + suffix, direction);
		for (int slot = 0; slot < 8 * copies; slot++) {
			AssignRoomTag(level, slot, "flat", "room_flat", kComponent, kComponentId);
		}
	}
	for (int elevator = 0; elevator < 4 * copies; elevator++) {
		AssignElevator(elevator, 0, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, prefix + "fr", direction);
	AssignRoomTag(layers, 0, "roof", "room_roof", "component_empty", 0);
	layers++;
	// 直跑楼梯(混凝土贴砖、金属栏杆) + 拉丝不锈钢轿厢。
	building_style::ApplyParts(*this, { building_style::Stair::Residence, building_style::LineStair::Residence, building_style::Stair::Industrial, building_style::Ramp::Concrete, building_style::Cabin::Residence });
}

void ResidenceMiddleBuilding::LayoutNshape(int direction, const Quad& quad) {
	// 楼体贴着朝向的那一边占满，其余三边各留kSideGap的空隙(空隙铺gapMaterial)。
	// quad局部系里北边y=0、西边x=0：朝向的那一边起点/终点不收缩，对边和两侧各收缩kSideGap。
	constexpr float kSideGap = 0.2f;
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	float x0 = kSideGap, x1 = quadX - kSideGap, y0 = kSideGap, y1 = quadY - kSideGap;
	if (direction == FACE_WEST) x0 = 0.f;
	else if (direction == FACE_EAST) x1 = quadX;
	else if (direction == FACE_NORTH) y0 = 0.f;
	else if (direction == FACE_SOUTH) y1 = quadY;
	x1 = max(x0, x1);
	y1 = max(y0, y1);

	// 楼体进深(沿朝向的那条边)不到kNshapeMinDepth：两翼的联排和后排房间会被挤没，这块地不盖楼。
	// 0层、没有自定义模型的建筑渲染层不生成Element；空隙也不铺、脚本也不挂，就是一块空地。
	const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
	if ((depthAlongX ? x1 - x0 : y1 - y0) < kNshapeMinDepth) {
		basements = 0;
		layers = 0;
		floorHeights.clear();
		gapMaterial.clear();
		milestoneNames.clear();
		return;
	}
	footprint = BuildingFootprintSpec{ (x0 + x1) * 0.5f / quadX, (y0 + y1) * 0.5f / quadY, (x1 - x0) / quadX, (y1 - y0) / quadY };

	basements = 1;
	layers = 5 + GetRandom(5);
	floorHeights.clear();
	floorHeights.push_back(0.35f); // 地下室
	for (int i = 0; i < layers; i++) {
		floorHeights.push_back(0.4f);
	}
	constexpr float size = 300.f; // 联排房间面积

	building_style::ApplyScheme(*this, kNshapeSchemes);

	// 地下1层bg+(4个single、3个row)；1楼fg+-(4个single、4个row)；2楼起fu+-(4个single、3个row)。
	groundTemplate = "preset_residence_nshape_fg+-";
	AssignFloor(-1, "preset_residence_nshape_bg+", direction);
	for (int slot = 0; slot < 4; slot++) {
		AssignRoomTag(-1, slot, "flat", "room_flat", kComponent, kComponentId);
	}
	for (int row = 0; row < 3; row++) {
		ArrangeRowTag(-1, row, "flat", size, "room_flat", kComponent, kComponentId);
	}
	for (int level = 0; level < layers; level++) {
		AssignFloor(level, level == 0 ? "preset_residence_nshape_fg+-" : "preset_residence_nshape_fu+-", direction);
		for (int slot = 0; slot < 4; slot++) {
			AssignRoomTag(level, slot, "flat", "room_flat", kComponent, kComponentId);
		}
		const int rows = level == 0 ? 4 : 3;
		for (int row = 0; row < rows; row++) {
			ArrangeRowTag(level, row, "flat", size, "room_flat", kComponent, kComponentId);
		}
	}
	for (int elevator = 0; elevator < 2; elevator++) {
		AssignElevator(elevator, -basements, layers - 1, "", "", { "elevator_cabin_basic" }, "", { "elevator_front_basic" });
	}
	// 屋顶：再加一层屋面(女儿墙、楼梯间、设备)，人走楼梯上去，电梯只到下面一层。模板的single都是屋顶房。
	floorHeights.push_back(0.4f);
	AssignFloor(layers, "preset_residence_nshape_fr", direction);
	for (int slot = 0; slot < 5; slot++) AssignRoomTag(layers, slot, "roof", "room_roof", "component_empty", 0);
	layers++;
	// 水磨石折返楼梯，地下车库用工业楼梯 + 拉丝不锈钢轿厢。
	building_style::ApplyParts(*this, { building_style::Stair::Residence, building_style::LineStair::None, building_style::Stair::Industrial, building_style::Ramp::Concrete, building_style::Cabin::Residence });
}

void ResidenceMiddleBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float ResidenceMiddleBuilding::RandomAcreage() {
	return 2000.f * powf(1.f + GetRandom(1000) / 1000.f * 2.f, 2);
}

float ResidenceMiddleBuilding::GetAcreageMin() {
	return 2000.f;
}

float ResidenceMiddleBuilding::GetAcreageMax() {
	return 18000.f;
}

float ResidenceMiddleBuilding::GetPower(AREA_TYPE area) {
	// 只在住宅中密度分区上有权重，和其余类型的分区互斥，见building_residence_middle.md。
	if (area == AREA_RESIDENCE_MIDDLE) {
		return 1.f;
	}
	return 0.f;
}
