#include "building_ranch.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	constexpr const char* kComponent = "component_ranch";
	constexpr int kComponentId = 0;
	constexpr const char* kRanchRoom = "room_ranch";
	constexpr const char* kHutLayout = "preset_farm_hut_fg";   // 和农场共用小屋模板

	// 小屋(地图单位，1=10m)：同农场，沿街宽kHutWidth、进深kHutDepth，离街边和侧边各kHutInset，随机靠西角或东角。
	constexpr float kHutWidth = 1.0f, kHutDepth = 0.8f, kHutInset = 0.2f;
	constexpr float kHutFloorHeight = 0.4f;
	// 草场：离地块边kFieldMargin、离小屋kHutClearance不铺；每平方米kPlantsPerSquareMeter株，
	// 四种矮丛按kPlants里的权重分配，在避开小屋的几个矩形里各自均匀随机散布(AddTreeArea)。
	constexpr float kFieldMargin = 0.3f, kHutClearance = 0.3f;
	constexpr float kPlantsPerSquareMeter = 2.f;
	constexpr float kPlantScale = 1.f;

	// 卫矛灌木最矮的四个变体(F 30cm、G 50cm、H 65cm、I 1.1m高)，资产说明见building_farm.md。
	struct PlantVariant { const char* name; float weight; };
	const PlantVariant kPlants[] = { { "F", 0.35f }, { "G", 0.3f }, { "H", 0.2f }, { "I", 0.15f } };

	std::string PlantMesh(const char* variant) {
		std::string asset = std::string("SM_wk1ncbxja_Var") + variant;
		return "/Game/3rdParty/European_Spindle_wk1ncbxja/Low/wk1ncbxja_tier_3/StaticMeshes/" + asset + "." + asset;
	}

	// 奶牛(Realistic_Cow，骨骼网格+原地循环动画)：kCowCount头，离草场边kCowMargin、彼此至少kCowSpacing，
	// 朝向随机，统一循环播放"吃草+待机小动作"组合动画(A_Cow_EatIdleBreak_01，2026-12-08用户要求只播这一段，
	// 由A_Cow_Eating_01和A_Cow_IdleBreak_01首尾烘焙拼成，接缝处做了过渡)。资产原尺寸偏小(长2m高0.93m)，统一放大kCowScale。
	constexpr int kCowCount = 2;
	constexpr float kCowMargin = 0.3f, kCowSpacing = 0.4f;
	constexpr float kCowScale = 2.f;   // 2026-12-08用户从1.3改
	constexpr const char* kCowMesh = "/Game/3rdParty/Realistic_Cow/Models/Cow/SK_Cow_01.SK_Cow_01";
	constexpr const char* kCowAnimation = "/Game/3rdParty/Realistic_Cow/Animations/Cow/A_Cow_EatIdleBreak_01.A_Cow_EatIdleBreak_01";

	// 小屋外墙/屋顶/室外地面同农场。
	const char* const kHutWalls[] = { "Mud_Wall_tiikebxn", "Old_Plaster_Wall_tihgbicfw", "Roughcast_Wall_ulmkcf3g", "Stucco_pgcffjp0" };
	constexpr const char* kHutRoof = "Rough_Concrete_tjznfbrcw";
	constexpr const char* kFieldGround = "Soil_ompjR0";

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

	struct Rect { float x0, y0, x1, y1; };

	// 草场(地块减去边距)再挖掉小屋避让区，拆成不重叠的矩形：避让区以南整条 + 避让区东西两侧。
	std::vector<Rect> FieldRects(float width, float depth, float hutX0, float hutX1, float hutY0, float hutY1) {
		const Rect field{ kFieldMargin, kFieldMargin, width - kFieldMargin, depth - kFieldMargin };
		const Rect clear{ hutX0 - kHutClearance, hutY0 - kHutClearance, hutX1 + kHutClearance, hutY1 + kHutClearance };
		std::vector<Rect> rects;
		auto add = [&rects](Rect r) { if (r.x1 > r.x0 && r.y1 > r.y0) rects.push_back(r); };
		const float splitY = std::min(std::max(clear.y1, field.y0), field.y1);
		add({ field.x0, splitY, field.x1, field.y1 });
		add({ field.x0, field.y0, std::min(clear.x0, field.x1), splitY });
		add({ std::max(clear.x1, field.x0), field.y0, field.x1, splitY });
		return rects;
	}
}

int RanchBuilding::count = 0;

RanchBuilding::RanchBuilding() : id(count++) {
}

const char* RanchBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void RanchBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 朝向同农场：有路的边里随机挑一条(排序后随机，同seed可复现)，都没路按原样朝北。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		std::sort(candidates.begin(), candidates.end());
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	facing = (direction >= 0 && direction < 4) ? direction : FACE_NORTH;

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
	gapMaterial = MegascansMaterial(kFieldGround);

	FloorAssetSpec assets;
	assets.wallMaterial = "/Game/Asset/Building/Material/White.White";
	AssignFloor(0, kHutLayout, direction, assets);
	AssignRoom(0, 0, kRanchRoom, kComponent, kComponentId);

	// 空调外机：贴着小屋背面(南墙)外侧、靠西角，坐在室外地面上(空地的板比层底高2cm单位=20cm)。屋里的挂机由房间mod摆。
	DecorationSpec outdoor;
	outdoor.meshPath = "/Game/Asset/Room/Mesh/AcOutdoor.AcOutdoor";
	outdoor.position = PointParams{ 0.f, 0.13f, 1.f, 0.034f };
	outdoor.z = 0.02f;
	outdoor.yaw = 90.f; // 正面朝南(离开墙)
	outdoor.scaleX = outdoor.scaleY = outdoor.scaleZ = 1.5f;
	AddDecoration(outdoor);

	// 奶牛：放在最大的草场矩形里(内缩kCowMargin)，随机撒点，和已放的牛离得太近就重试几次，实在放不下就少放。
	// 装饰的position是楼体(小屋)局部朝北坐标，所以用相对小屋西北角的偏移(可以在楼体外)。
	std::vector<Rect> rects = FieldRects(width, depth, hutX0, hutX1, hutY0, hutY1);
	if (rects.empty()) return;
	Rect pasture = *std::max_element(rects.begin(), rects.end(), [](const Rect& a, const Rect& b) {
		return (a.x1 - a.x0) * (a.y1 - a.y0) < (b.x1 - b.x0) * (b.y1 - b.y0);
		});
	pasture = { pasture.x0 + kCowMargin, pasture.y0 + kCowMargin, pasture.x1 - kCowMargin, pasture.y1 - kCowMargin };
	if (pasture.x1 <= pasture.x0 || pasture.y1 <= pasture.y0) return;
	std::vector<std::pair<float, float>> cows;
	for (int attempt = 0; attempt < kCowCount * 10 && static_cast<int>(cows.size()) < kCowCount; attempt++) {
		const float x = pasture.x0 + (pasture.x1 - pasture.x0) * GetRandom(1000) / 1000.f;
		const float y = pasture.y0 + (pasture.y1 - pasture.y0) * GetRandom(1000) / 1000.f;
		bool tooClose = false;
		for (auto& [ox, oy] : cows) {
			if ((x - ox) * (x - ox) + (y - oy) * (y - oy) < kCowSpacing * kCowSpacing) tooClose = true;
		}
		if (tooClose) continue;
		cows.push_back({ x, y });
		DecorationSpec cow;
		cow.meshPath = kCowMesh;
		cow.animationPath = kCowAnimation;
		cow.position = NorthPoint(x - hutX0, y - hutY0);
		cow.yaw = static_cast<float>(GetRandom(360));
		cow.scaleX = cow.scaleY = cow.scaleZ = kCowScale;
		AddDecoration(cow);
	}
}

void RanchBuilding::LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) {
	trees = TreeRequests();
	const bool swap = (facing == FACE_WEST || facing == FACE_EAST);
	const float width = swap ? quad.GetSizeY() : quad.GetSizeX();
	const float depth = swap ? quad.GetSizeX() : quad.GetSizeY();

	// 每个矩形里每种矮丛各一个AddTreeArea，株数=面积(平方米)×密度×权重。
	for (const Rect& r : FieldRects(width, depth, hutX0, hutX1, hutY0, hutY1)) {
		const float squareMeters = (r.x1 - r.x0) * (r.y1 - r.y0) * 100.f;
		for (const PlantVariant& plant : kPlants) {
			const int num = static_cast<int>(squareMeters * kPlantsPerSquareMeter * plant.weight);
			if (num > 0) AddTreeArea(NorthPoint(r.x0, r.y0), NorthPoint(r.x1, r.y1), num, kPlantScale, PlantMesh(plant.name));
		}
	}
}

void RanchBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float RanchBuilding::RandomAcreage() {
	return 2000.f * powf(1.f + GetRandom(1000) / 1000.f, 2); // 2000~8000，平方随机(同农场)
}

float RanchBuilding::GetAcreageMin() {
	return 2000.f;
}

float RanchBuilding::GetAcreageMax() {
	return 8000.f;
}

float RanchBuilding::GetPower(AREA_TYPE area) {
	// 只在工厂低密度分区上有权重，和农场一样是1，两者各占一半。
	return area == AREA_INDUSTRY_LOW ? 1.f : 0.f;
}
