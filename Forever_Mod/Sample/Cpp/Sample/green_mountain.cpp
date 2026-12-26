#include "green_mountain.h"

#include "common/utility.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>


using namespace std;

namespace {
	// 所有资产都在 Sample 插件里(/Sample/Model/...)，路径和主工程的资产不能互相引用。
	constexpr const char* kOakL = "/Sample/Model/Mesh/SM_Tree_MountainOak_L.SM_Tree_MountainOak_L";
	constexpr const char* kOakM = "/Sample/Model/Mesh/SM_Tree_MountainOak_M.SM_Tree_MountainOak_M";
	constexpr const char* kPineL = "/Sample/Model/Mesh/SM_Tree_MountainPine_L.SM_Tree_MountainPine_L";
	constexpr const char* kPineS = "/Sample/Model/Mesh/SM_Tree_MountainPine_S.SM_Tree_MountainPine_S";
	constexpr const char* kHeath = "/Sample/Model/Mesh/SM_Shrub_MountainHeath.SM_Shrub_MountainHeath";
	constexpr const char* kBoulderA = "/Sample/Model/Mesh/SM_Rock_MountainBoulder_A.SM_Rock_MountainBoulder_A";
	constexpr const char* kBoulderB = "/Sample/Model/Mesh/SM_Rock_MountainBoulder_B.SM_Rock_MountainBoulder_B";
	constexpr const char* kBoulderC = "/Sample/Model/Mesh/SM_Rock_MountainBoulder_C.SM_Rock_MountainBoulder_C";
	constexpr const char* kOutcrop = "/Sample/Model/Mesh/SM_Rock_MountainOutcrop_A.SM_Rock_MountainOutcrop_A";
	constexpr const char* kLog = "/Sample/Model/Mesh/SM_Deadwood_MountainLog_A.SM_Deadwood_MountainLog_A";
	constexpr const char* kStump = "/Sample/Model/Mesh/SM_Deadwood_MountainStump_A.SM_Deadwood_MountainStump_A";
	// 主程序的树是所有 mod 共用的，不复制一份进 Sample：松、槐、梧桐补进新种的山区林。
	constexpr const char* kGamePineL = "/Game/Asset/Vegetation/Mesh/SM_Tree_Pine_L.SM_Tree_Pine_L";
	constexpr const char* kGamePineS = "/Game/Asset/Vegetation/Mesh/SM_Tree_Pine_S.SM_Tree_Pine_S";
	constexpr const char* kGameSophoraL = "/Game/Asset/Vegetation/Mesh/SM_Tree_Sophora_L.SM_Tree_Sophora_L";
	constexpr const char* kGameSophoraS = "/Game/Asset/Vegetation/Mesh/SM_Tree_Sophora_S.SM_Tree_Sophora_S";
	constexpr const char* kGamePlaneL = "/Game/Asset/Vegetation/Mesh/SM_Tree_Plane_L.SM_Tree_Plane_L";
	constexpr const char* kGamePlaneS = "/Game/Asset/Vegetation/Mesh/SM_Tree_Plane_S.SM_Tree_Plane_S";

	struct Foot {
		float x, y, r;
	};

	float UnitRandom() {
		return static_cast<float>(GetRandom(1000000)) / 1000000.f;
	}

	float Range(float lo, float hi) {
		return lo + (hi - lo) * UnitRandom();
	}

	// 布景密度权重：树、灌丛、石头共用；只看坡度，不按海拔衰减。
	float TerrainDensity(const GreenTerrain& terrain, float x, float y) {
		if (terrain.IsEmpty()) return 1.f;
		const float slope = terrain.SampleSlope(x, y);                  // 高/水平，0=平，1=45°
		return powf(max(0.f, 1.f - slope / 1.1f), 1.6f);
	}

	// 点到多边形所有边的最近距离。地图单位1=10m，边界内缩0.5就是离边5m。
	float DistanceToBoundary(const vector<float>& polygon, float x, float y) {
		float best = 1e30f;
		const int n = static_cast<int>(polygon.size() / 2);
		for (int i = 0; i < n; i++) {
			const int j = (i + 1) % n;
			const float ax = polygon[2 * i], ay = polygon[2 * i + 1];
			const float bx = polygon[2 * j], by = polygon[2 * j + 1];
			const float dx = bx - ax, dy = by - ay;
			const float len = dx * dx + dy * dy;
			const float t = len > 1e-12f ? max(0.f, min(1.f, ((x - ax) * dx + (y - ay) * dy) / len)) : 0.f;
			const float ex = x - (ax + dx * t), ey = y - (ay + dy * t);
			best = min(best, ex * ex + ey * ey);
		}
		return sqrtf(best);
	}

	PointParams BoundsPoint(const GreenMod& green, float x, float y) {
		return { (x - green.minX) / max(green.maxX - green.minX, 1e-6f), 0.f,
			(y - green.minY) / max(green.maxY - green.minY, 1e-6f), 0.f };
	}

	// 在多边形内取一个离所有已放物件脚部足够远的点。脚半径只防实体交叉，树冠仍可自然叠在一起。
	bool TakeSpot(GreenMod& green, vector<Foot>& feet, float radius, float reach, float& outX, float& outY) {
		for (int attempt = 0; attempt < 96; attempt++) {
			float x, y;
			green.RandomPoint(x, y);
			// 拒绝采样：不消耗放置位，只在平缓低处接受更多候选，密度随坡度/海拔变化。
			if (TerrainDensity(green.terrain, x, y) < UnitRandom()) continue;
			// 所有物件的外沿都离多边形边至少5m：中心除了内缩5m(0.5地图单位)，还要留出自身最大水平半径。
			if (DistanceToBoundary(green.polygon, x, y) < 0.5f + reach) continue;
			bool clear = true;
			for (const Foot& other : feet) {
				const float dx = x - other.x, dy = y - other.y;
				const float min = radius + other.r;
				if (dx * dx + dy * dy < min * min) { clear = false; break; }
			}
			if (!clear) continue;
			outX = x;
			outY = y;
			feet.push_back({ x, y, radius });
			return true;
		}
		return false;
	}

	void PlaceTree(GreenMod& green, vector<Foot>& feet, const char* asset, float radius, float reach, float scale = 1.f) {
		float x, y;
		if (!TakeSpot(green, feet, radius, reach, x, y)) return;
		green.AddTreeSingle(BoundsPoint(green, x, y), scale, asset);
	}

	void PlaceDecoration(GreenMod& green, vector<Foot>& feet, const char* asset, float radius, float reach, float z, float scaleMin, float scaleMax) {
		float x, y;
		if (!TakeSpot(green, feet, radius, reach, x, y)) return;
		DecorationSpec spec;
		spec.assetPath = asset;
		spec.position = BoundsPoint(green, x, y);
		spec.z = z;
		const float scale = Range(scaleMin, scaleMax);
		spec.scaleX = spec.scaleY = spec.scaleZ = scale;
		spec.yaw = Range(0.f, 360.f);
		green.AddDecoration(spec);
	}
}

int MountainGreen::count = 0;

MountainGreen::MountainGreen() : id(count++) {
}

const char* MountainGreen::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void MountainGreen::LayoutGreen() {
	// 山体不铺地面，也不产生活动圆：这块区域只提供地貌和植被。

	// 先放主景露岩和倒木，占住林间空地；再按面积撒树、灌丛和散石。所有抽取都走当前 Layout 的随机作用域。
	// 用户看过几版后定稿：树、灌丛、石头都是初版的1倍，再由坡度和海拔权重往下调；倒木和树桩仍是少量点缀。
	const float area = max(GetPolygonArea(), 1.f);
	constexpr float kDensityScale = 1.f;
	constexpr float kForestScale = 1.f;
	auto countForDensity = [area](float areaPerItem, int minimum, float scale = 1.f) {
		return max(minimum, static_cast<int>(roundf(area / areaPerItem * scale)));
	};

	vector<Foot> feet;
	feet.reserve(static_cast<size_t>(area / 3.f) + 32);

	const int outcrops = countForDensity(165.f, 1, kDensityScale);
	for (int i = 0; i < outcrops; i++) PlaceDecoration(*this, feet, kOutcrop, 0.36f, 0.44f, -0.05f, 0.82f, 1.18f);

	const int logs = countForDensity(340.f, 2);
	for (int i = 0; i < logs; i++) PlaceDecoration(*this, feet, kLog, 0.27f, 0.31f, -0.03f, 0.82f, 1.15f);
	const int stumps = countForDensity(340.f, 2);
	for (int i = 0; i < stumps; i++) PlaceDecoration(*this, feet, kStump, 0.07f, 0.08f, -0.03f, 0.72f, 1.1f);

	const int largeRocks = countForDensity(82.f, 2, kDensityScale);
	for (int i = 0; i < largeRocks; i++) PlaceDecoration(*this, feet, kBoulderA, 0.22f, 0.25f, -0.06f, 0.86f, 1.14f);
	const int mediumRocks = countForDensity(47.f, 3, kDensityScale);
	for (int i = 0; i < mediumRocks; i++) PlaceDecoration(*this, feet, kBoulderB, 0.14f, 0.16f, -0.04f, 0.82f, 1.18f);

	// 成树：大树先定骨架，再补中下层。橡树是主冠层；主程序的松、槐、梧桐混进去增加冠形和叶色层次。
	const int broadLarge = countForDensity(10.5f, 4, kForestScale);
	const int oakLarge = broadLarge * 75 / 100;
	const int gameSophoraLarge = broadLarge * 15 / 100;
	const int gamePlaneLarge = broadLarge - oakLarge - gameSophoraLarge;
	for (int i = 0; i < oakLarge; i++) PlaceTree(*this, feet, kOakL, 0.115f, 0.90f, 1.f);
	for (int i = 0; i < gameSophoraLarge; i++) PlaceTree(*this, feet, kGameSophoraL, 0.10f, 0.58f, 1.f);
	for (int i = 0; i < gamePlaneLarge; i++) PlaceTree(*this, feet, kGamePlaneL, 0.11f, 0.47f, 1.f);

	const int broadMid = countForDensity(7.5f, 5, kForestScale);
	const int oakMid = broadMid * 70 / 100;
	const int gameSophoraSmall = broadMid * 20 / 100;
	const int gamePlaneSmall = broadMid - oakMid - gameSophoraSmall;
	for (int i = 0; i < oakMid; i++) PlaceTree(*this, feet, kOakM, 0.085f, 0.56f, 1.f);
	for (int i = 0; i < gameSophoraSmall; i++) PlaceTree(*this, feet, kGameSophoraS, 0.06f, 0.25f, 1.f);
	for (int i = 0; i < gamePlaneSmall; i++) PlaceTree(*this, feet, kGamePlaneS, 0.055f, 0.29f, 1.f);

	const int pineLarge = countForDensity(20.f, 2, kForestScale);
	const int gamePineLarge = pineLarge / 2;
	for (int i = 0; i < pineLarge - gamePineLarge; i++) PlaceTree(*this, feet, kPineL, 0.08f, 0.44f, 1.f);
	for (int i = 0; i < gamePineLarge; i++) PlaceTree(*this, feet, kGamePineL, 0.08f, 0.38f, 1.f);
	const int pineSmall = countForDensity(15.f, 2, kForestScale);
	const int gamePineSmall = pineSmall * 4 / 10;
	for (int i = 0; i < pineSmall - gamePineSmall; i++) PlaceTree(*this, feet, kPineS, 0.05f, 0.19f, 1.f);
	for (int i = 0; i < gamePineSmall; i++) PlaceTree(*this, feet, kGamePineS, 0.05f, 0.17f, 1.f);

	const int heaths = countForDensity(5.5f, 4, kForestScale);
	for (int i = 0; i < heaths; i++) PlaceTree(*this, feet, kHeath, 0.05f, 0.21f, 1.f);

	// 小碎石走树的静态网格管线：低于3m，自动按矮植被分格、剔除、不参与碰撞。
	const int smallRocks = countForDensity(13.f, 4, kDensityScale);
	for (int i = 0; i < smallRocks; i++) PlaceTree(*this, feet, kBoulderC, 0.035f, 0.04f, 1.f);

	float low = 0.f, high = 0.f;
	if (!terrain.IsEmpty()) {
		low = high = terrain.heights.front();
		for (float h : terrain.heights) { low = min(low, h); high = max(high, h); }
	}
	int summitPlants = 0;
	const float w = maxX - minX, h = maxY - minY;
	for (const TreeSingleSpec& req : trees.singles) {
		if (req.assetPath.find("/SM_Rock_") != string::npos) continue;
		const float x = minX + req.position[0] * w + req.position[1];
		const float y = minY + req.position[2] * h + req.position[3];
		if (terrain.SampleHeight(x, y) * 10.f >= 200.f) summitPlants++;
	}
	debugf(DebugLevel::Log, "MountainGreen %s: terrain %.1f..%.1f m, plants>=200m=%d; %d trees+shrubs+small rocks, %d large decorations (targets %d/%d/%d/%d/%d/%d/%d/%d/%d).\n",
		name.c_str(), low * 10.f, high * 10.f,
		summitPlants, static_cast<int>(trees.singles.size()), static_cast<int>(decorations.size()),
		broadLarge, broadMid, pineLarge, pineSmall, heaths, outcrops, largeRocks, mediumRocks, smallRocks);
}

float MountainGreen::GetPowerFree() {
	return 0.f;
}

float MountainGreen::GetPowerLinked() {
	return 0.f;
}
