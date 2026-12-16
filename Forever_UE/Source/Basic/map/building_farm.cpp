#include "building_farm.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_farm";
	constexpr int kComponentId = 0;
	constexpr const char* kFarmRoom = "room_farm";
	constexpr const char* kHutLayout = "preset_farm_hut_fg";   // 整个楼体就是一间屋子，北墙正中开门

	// 小屋(地图单位，1=10m)：沿街宽kHutWidth、进深kHutDepth，离街边和侧边各kHutInset，随机靠西角或东角。
	constexpr float kHutWidth = 1.0f, kHutDepth = 0.8f, kHutInset = 0.2f;
	constexpr float kHutFloorHeight = 0.4f;
	// 灌木田：离地块边kFieldMargin、离小屋kHutClearance不种；一行里株距=max(冠径*kSpacingFactor, kMinSpacing)，
	// 行距=株距+kRowPath(行间留走道)。
	constexpr float kFieldMargin = 0.3f, kHutClearance = 0.3f;
	constexpr float kSpacingFactor = 1.1f, kMinSpacing = 0.1f, kRowPath = 0.1f;
	constexpr float kPlantScale = 1.f;

	// 卫矛灌木(European_Spindle_wk1ncbxja)十个变体和各自的水平半径(地图单位，取包围盒XY半长的较大值)。
	// 2026-12-08已原地减面+开Nanite，见building_farm.md。每个农场整块田只种一种。
	struct PlantVariant { const char* name; float radius; };
	const PlantVariant kPlants[] = {
		{ "A", 0.071f }, { "B", 0.096f }, { "C", 0.160f }, { "D", 0.149f }, { "E", 0.115f },
		{ "F", 0.015f }, { "G", 0.027f }, { "H", 0.033f }, { "I", 0.053f }, { "J", 0.079f },
	};

	std::string PlantMesh(const char* variant) {
		std::string asset = std::string("SM_wk1ncbxja_Var") + variant;
		return "/Game/3rdParty/European_Spindle_wk1ncbxja/Low/wk1ncbxja_tier_3/StaticMeshes/" + asset + "." + asset;
	}

	// 小屋外墙随机一种(乡土墙面)，屋顶固定。都是Megascans/Building下的素材文件夹。
	const char* const kHutWalls[] = { "Mud_Wall_tiikebxn", "Old_Plaster_Wall_tihgbicfw", "Roughcast_Wall_ulmkcf3g", "Stucco_pgcffjp0" };
	constexpr const char* kHutRoof = "Rough_Concrete_tjznfbrcw";
	constexpr const char* kFieldGround = "Soil_ompjR0";   // 小屋以外的室外地面(楼体空隙)

	template <size_t N>
	const char* Pick(const char* const (&pool)[N]) { return pool[GetRandom(static_cast<int>(N))]; }

	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}

	PointParams NorthPoint(float x, float y) { return { 0.f, x, 0.f, y }; }

	// 朝北坐标系的比例点换算到quad局部(未旋转、沿世界轴)比例，和BuildingLayoutLibrary::InversePoint同一套。
	void NorthRatioToLocal(int face, float nx, float ny, float& lx, float& ly) {
		switch (face) {
		case FACE_WEST: lx = ny; ly = 1.f - nx; break;
		case FACE_EAST: lx = 1.f - ny; ly = nx; break;
		case FACE_SOUTH: lx = 1.f - nx; ly = 1.f - ny; break;
		default: lx = nx; ly = ny; break;
		}
	}
}

int FarmBuilding::count = 0;

FarmBuilding::FarmBuilding() : id(count++) {
}

const char* FarmBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void FarmBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 有路的边里随机挑一条当正门朝向(小屋靠这条街)；没有路就按原样(朝北)。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		std::sort(candidates.begin(), candidates.end()); // unordered_map遍历顺序不定，排序后再随机，保证同seed可复现
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	facing = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;

	// 朝北坐标系里地块的宽(沿街)和深：朝西/东时和quad的X/Y互换。
	const bool swap = (facing == FACE_WEST || facing == FACE_EAST);
	const float width = swap ? quad.GetSizeY() : quad.GetSizeX();
	const float depth = swap ? quad.GetSizeX() : quad.GetSizeY();

	const bool east = GetRandom(2) == 1;
	hutX0 = east ? width - kHutInset - kHutWidth : kHutInset;
	hutX1 = hutX0 + kHutWidth;
	hutY0 = kHutInset;
	hutY1 = hutY0 + kHutDepth;

	float cx, cy;
	NorthRatioToLocal(facing, (hutX0 + hutX1) * 0.5f / width, (hutY0 + hutY1) * 0.5f / depth, cx, cy);
	const float sx = kHutWidth / width, sy = kHutDepth / depth;
	footprint = swap ? BuildingFootprintSpec{ cx, cy, sy, sx } : BuildingFootprintSpec{ cx, cy, sx, sy };

	basements = 0;
	layers = 1;
	floorHeights.assign(1, kHutFloorHeight);

	SetSurfaceMaterial("outside_hut", MegascansMaterial(Pick(kHutWalls)));
	SetSurfaceMaterial("roof", MegascansMaterial(kHutRoof));
	gapMaterial = MegascansMaterial(kFieldGround); // 小屋以外整块铺土壤，上面种灌木

	FloorAssetSpec assets;
	assets.wallMaterial = "/Game/Asset/Building/Material/White.White";
	AssignFloor(0, kHutLayout, direction, assets);
	AssignRoom(0, 0, kFarmRoom, kComponent, kComponentId);

	// 空调外机：贴着小屋背面(南墙)外侧、靠西角，坐在室外地面上(空地的板比层底高2cm单位=20cm)。屋里的挂机由房间mod摆。
	DecorationSpec outdoor;
	outdoor.meshPath = "/Game/Asset/Room/Mesh/AcOutdoor.AcOutdoor";
	outdoor.position = PointParams{ 0.f, 0.13f, 1.f, 0.034f };
	outdoor.z = 0.02f;
	outdoor.yaw = 90.f; // 正面朝南(离开墙)
	outdoor.scaleX = outdoor.scaleY = outdoor.scaleZ = 1.5f;
	AddDecoration(outdoor);
}

void FarmBuilding::LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) {
	trees = TreeRequests();
	const bool swap = (facing == FACE_WEST || facing == FACE_EAST);
	const float width = swap ? quad.GetSizeY() : quad.GetSizeX();
	const float depth = swap ? quad.GetSizeX() : quad.GetSizeY();

	const PlantVariant& plant = kPlants[GetRandom(static_cast<int>(sizeof(kPlants) / sizeof(kPlants[0])))];
	const std::string mesh = PlantMesh(plant.name);
	const float spacing = std::max(plant.radius * 2.f * kSpacingFactor, kMinSpacing);
	const float pitch = spacing + kRowPath;

	// 行方向随机：沿街(东西向)或垂直于街(南北向)。a是跨行方向、b是行内方向。
	const bool rowsAlongX = GetRandom(2) == 0;
	const float fieldX0 = kFieldMargin, fieldX1 = width - kFieldMargin;
	const float fieldY0 = kFieldMargin, fieldY1 = depth - kFieldMargin;
	const float clearX0 = hutX0 - kHutClearance, clearX1 = hutX1 + kHutClearance;
	const float clearY0 = hutY0 - kHutClearance, clearY1 = hutY1 + kHutClearance;
	const float a0 = rowsAlongX ? fieldY0 : fieldX0, a1 = rowsAlongX ? fieldY1 : fieldX1;
	const float b0 = rowsAlongX ? fieldX0 : fieldY0, b1 = rowsAlongX ? fieldX1 : fieldY1;
	const float ca0 = rowsAlongX ? clearY0 : clearX0, ca1 = rowsAlongX ? clearY1 : clearX1;
	const float cb0 = rowsAlongX ? clearX0 : clearY0, cb1 = rowsAlongX ? clearX1 : clearY1;
	if (a1 <= a0 || b1 <= b0) return;

	auto addSegment = [&](float a, float s0, float s1) {
		if (s1 < s0) return;
		int num = static_cast<int>((s1 - s0) / spacing) + 1;
		PointParams from = rowsAlongX ? NorthPoint(s0, a) : NorthPoint(a, s0);
		PointParams to = rowsAlongX ? NorthPoint(s1, a) : NorthPoint(a, s1);
		AddTreeLine(from, to, num, kPlantScale, mesh);
		};

	// 行在田里居中排布；和小屋避让区相交的行切成两段。
	const int rows = static_cast<int>((a1 - a0) / pitch) + 1;
	const float start = a0 + ((a1 - a0) - (rows - 1) * pitch) * 0.5f;
	for (int r = 0; r < rows; r++) {
		const float a = start + r * pitch;
		if (a >= ca0 && a <= ca1) {
			addSegment(a, b0, std::min(b1, cb0));
			addSegment(a, std::max(b0, cb1), b1);
		} else {
			addSegment(a, b0, b1);
		}
	}
}

void FarmBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float FarmBuilding::RandomAcreage() {
	return 2000.f * powf(1.f + GetRandom(1000) / 1000.f, 2); // 2000~8000，平方随机(同原低密度工业)
}

float FarmBuilding::GetAcreageMin() {
	return 2000.f;
}

float FarmBuilding::GetAcreageMax() {
	return 8000.f;
}

float FarmBuilding::GetPower(AREA_TYPE area) {
	// 只在工厂低密度分区上有权重，和其余类型的分区互斥。
	return area == AREA_INDUSTRY_LOW ? 1.f : 0.f;
}
