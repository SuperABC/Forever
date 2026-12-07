#include "building_office_high.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

int OfficeHighBuilding::count = 0;

OfficeHighBuilding::OfficeHighBuilding() : id(count++) {
}

const char* OfficeHighBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void OfficeHighBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float OfficeHighBuilding::RandomAcreage() {
	return 8000.f + 8000.f * GetRandom(1000) / 1000.f; // 8000~16000线性随机
}

float OfficeHighBuilding::GetAcreageMin() {
	return 8000.f;
}

float OfficeHighBuilding::GetAcreageMax() {
	return 16000.f;
}

void OfficeHighBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 用户2026-12-07清空了这类楼的布局，等重新设计：0层，渲染层不生成Element、空隙不铺、不挂脚本，地块就是一块空地
	// (同building_residence_middle进深不够时的做法)。
	basements = 0;
	layers = 0;
	floorHeights.clear();
}

float OfficeHighBuilding::GetPower(AREA_TYPE area) {
	// 只在办公楼高密度分区上有权重，和其余类型的分区互斥，见building_office_high.md。
	if (area == AREA_OFFICE_HIGH) {
		return 1.f;
	}
	return 0.f;
}
