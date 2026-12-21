#include "green_park.h"

#include "building_style.h"
#include "plant_style.h"

#include <algorithm>
#include <string>


using namespace std;

// 公园种树的mesh(和行道树同一棵测试树)和密度：每PARK_ELEMENTS_PER_TREE个element²一棵(约每200m²)。
#define PARK_TREE_SCALE 1.f
#define PARK_ELEMENTS_PER_TREE 2.f
// 活动圆取最大内切圆的这个比例(1=贴着多边形边界)。
#define PARK_CIRCLE_SCALE 1.f

int ParkGreen::count = 0;

ParkGreen::ParkGreen() : id(count++) {
}

const char* ParkGreen::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ParkGreen::LayoutGreen() {
	// 地面：跟着相邻建筑的楼体空隙材质铺(Core取最长的那种)，四周没有建筑时铺草地。
	addGround = true;
	defaultGroundMaterial = building_style::Material("Grass");

	// 只放一个活动圆：多边形能容纳的最大圆。
	float cx, cy, r;
	if (FindLargestCircle(cx, cy, r)) AddCircle(cx, cy, r * PARK_CIRCLE_SCALE);

	// 树：在包围盒里随机撒，Core会丢掉多边形外的点，所以按包围盒面积算数量，多边形内的密度才是设定值。
	float boxArea = (maxX - minX) * (maxY - minY);
	int num = max(1, static_cast<int>(boxArea / PARK_ELEMENTS_PER_TREE));
	// 小树五种、大树四种混着撒(杨树大树留给行道树)，每种一次AddTreeArea。
	const int each = max(1, num / (plant_style::kSmallTreeCount + plant_style::kLargeTreeCount));
	for (const char* tree : plant_style::kSmallTrees) {
		AddTreeArea({ 0.f, 0.f, 0.f, 0.f }, { 1.f, 0.f, 1.f, 0.f }, each, PARK_TREE_SCALE, plant_style::Mesh(tree));
	}
	for (const char* tree : plant_style::kLargeTrees) {
		AddTreeArea({ 0.f, 0.f, 0.f, 0.f }, { 1.f, 0.f, 1.f, 0.f }, each, PARK_TREE_SCALE, plant_style::Mesh(tree));
	}
}

float ParkGreen::GetPowerFree() {
	return 1.f;
}

float ParkGreen::GetPowerLinked() {
	return 1.f;
}
