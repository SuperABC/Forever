#include "building_industry_high.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

int IndustryHighBuilding::count = 0;

IndustryHighBuilding::IndustryHighBuilding() : id(count++) {
}

const char* IndustryHighBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void IndustryHighBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 用户2026-12-07清空了这类楼的布局，等重新设计：0层，渲染层不生成Element、空隙不铺、不挂脚本，地块就是一块空地
	// (同building_residence_middle进深不够时的做法)。
	basements = 0;
	layers = 0;
	floorHeights.clear();
}

void IndustryHighBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float IndustryHighBuilding::RandomAcreage() {
	return 4000.f * powf(1.f + GetRandom(1000) / 1000.f, 2); // 4000~16000(平方随机，和Min/Max一致)
}

float IndustryHighBuilding::GetAcreageMin() {
	return 4000.f;
}

float IndustryHighBuilding::GetAcreageMax() {
	return 16000.f;
}

float IndustryHighBuilding::GetPower(AREA_TYPE area) {
	// 只在工厂高密度分区上有权重，和其余类型的分区互斥，见building_industry_high.md。
	if (area == AREA_INDUSTRY_HIGH) {
		return 1.f;
	}
	return 0.f;
}
