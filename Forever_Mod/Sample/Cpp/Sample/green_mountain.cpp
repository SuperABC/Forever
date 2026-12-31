#include "green_mountain.h"

#include "common/utility.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>


using namespace std;

namespace {
	// 所有资产都在 Sample 插件里(/Sample/...)，路径和主工程的资产不能互相引用。
	constexpr const char* kOakL = "/Sample/Mesh/SM_Tree_MountainOak_L.SM_Tree_MountainOak_L";
	constexpr const char* kPineL = "/Sample/Mesh/SM_Tree_MountainPine_L.SM_Tree_MountainPine_L";
	// 主程序的树是所有 mod 共用的，不复制一份进 Sample：松、槐、梧桐补进新种的山区林。
	constexpr const char* kGamePineL = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Pine_L.SM_Tree_Pine_L";
	constexpr const char* kGamePineS = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Pine_S.SM_Tree_Pine_S";
	constexpr const char* kGameSophoraL = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Sophora_L.SM_Tree_Sophora_L";
	constexpr const char* kGameSophoraS = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Sophora_S.SM_Tree_Sophora_S";
	constexpr const char* kGamePlaneL = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Plane_L.SM_Tree_Plane_L";
	constexpr const char* kGamePlaneS = "/Game/Asset/Core/Vegetation/Mesh/SM_Tree_Plane_S.SM_Tree_Plane_S";

	struct Foot {
		float x, y, r;
	};

	float UnitRandom() {
		return static_cast<float>(GetRandom(1000000)) / 1000000.f;
	}

	// 布景密度权重：只按坡度，不按海拔衰减。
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

	// 按面积撒树，所有抽取都走当前 Layout 的随机作用域。石头、灌木、倒木、树桩、中橡树和小高山松
	// 已按用户要求全部去掉(资产文件保留，以后要加再恢复摆放)；其余树保持原有的种类配比，整体密度为原来的4倍。
	const float area = max(GetPolygonArea(), 1.f);
	constexpr float kForestScale = 4.f;
	auto countForDensity = [area](float areaPerItem, int minimum, float scale = 1.f) {
		return max(minimum, static_cast<int>(roundf(area / areaPerItem * scale)));
	};

	vector<Foot> feet;
	feet.reserve(static_cast<size_t>(area / 3.f) + 32);

	// 成树：大树先定骨架，再补中下层。山区橡树是主冠层；主程序的松、槐、梧桐混进去增加冠形和叶色层次。
	const int broadLarge = countForDensity(10.5f, 4, kForestScale);
	const int oakLarge = broadLarge * 75 / 100;
	const int gameSophoraLarge = broadLarge * 15 / 100;
	const int gamePlaneLarge = broadLarge - oakLarge - gameSophoraLarge;
	for (int i = 0; i < oakLarge; i++) PlaceTree(*this, feet, kOakL, 0.115f, 0.90f, 1.f);
	for (int i = 0; i < gameSophoraLarge; i++) PlaceTree(*this, feet, kGameSophoraL, 0.10f, 0.58f, 1.f);
	for (int i = 0; i < gamePlaneLarge; i++) PlaceTree(*this, feet, kGamePlaneL, 0.11f, 0.47f, 1.f);

	// 中橡树去掉后，中层只保留原来占 20% 的小槐树和 10% 的小悬铃木，不把空出来的数量补到别的树上。
	const int broadMidFull = countForDensity(7.5f, 5, kForestScale);
	const int gameSophoraSmall = broadMidFull * 20 / 100;
	const int gamePlaneSmall = broadMidFull * 10 / 100;
	const int broadMid = gameSophoraSmall + gamePlaneSmall;
	for (int i = 0; i < gameSophoraSmall; i++) PlaceTree(*this, feet, kGameSophoraS, 0.06f, 0.25f, 1.f);
	for (int i = 0; i < gamePlaneSmall; i++) PlaceTree(*this, feet, kGamePlaneS, 0.055f, 0.29f, 1.f);

	const int pineLarge = countForDensity(20.f, 2, kForestScale);
	const int gamePineLarge = pineLarge / 2;
	for (int i = 0; i < pineLarge - gamePineLarge; i++) PlaceTree(*this, feet, kPineL, 0.08f, 0.44f, 1.f);
	for (int i = 0; i < gamePineLarge; i++) PlaceTree(*this, feet, kGamePineL, 0.08f, 0.38f, 1.f);
	// 小高山松去掉后，只保留原来占 40% 的主程序小松树，不补种。
	const int pineSmallFull = countForDensity(15.f, 2, kForestScale);
	const int gamePineSmall = pineSmallFull * 4 / 10;
	for (int i = 0; i < gamePineSmall; i++) PlaceTree(*this, feet, kGamePineS, 0.05f, 0.17f, 1.f);

	float low = 0.f, high = 0.f;
	if (!terrain.IsEmpty()) {
		low = high = terrain.heights.front();
		for (float h : terrain.heights) { low = min(low, h); high = max(high, h); }
	}
	int summitPlants = 0;
	const float w = maxX - minX, h = maxY - minY;
	for (const TreeSingleSpec& req : trees.singles) {
		const float x = minX + req.position[0] * w + req.position[1];
		const float y = minY + req.position[2] * h + req.position[3];
		if (terrain.SampleHeight(x, y) * 10.f >= 200.f) summitPlants++;
	}
	debugf(DebugLevel::Log, "MountainGreen %s: terrain %.1f..%.1f m, plants>=200m=%d; %d trees (targets %d/%d/%d/%d).\n",
		name.c_str(), low * 10.f, high * 10.f,
		summitPlants, static_cast<int>(trees.singles.size()),
		broadLarge, broadMid, pineLarge, gamePineSmall);
}

float MountainGreen::GetPowerFree() {
	return 0.f;
}

float MountainGreen::GetPowerLinked() {
	return 0.f;
}
