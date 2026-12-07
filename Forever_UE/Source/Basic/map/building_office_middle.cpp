#include "building_office_middle.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

int OfficeMiddleBuilding::count = 0;

OfficeMiddleBuilding::OfficeMiddleBuilding() : id(count++) {
}

const char* OfficeMiddleBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void OfficeMiddleBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float OfficeMiddleBuilding::RandomAcreage() {
	return 2000.f * powf(1.f + GetRandom(1000) / 1000.f * 2.f, 2);
}

float OfficeMiddleBuilding::GetAcreageMin() {
	return 2000.f;
}

float OfficeMiddleBuilding::GetAcreageMax() {
	return 18000.f;
}

void OfficeMiddleBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 用户2026-12-07清空了这类楼的布局，等重新设计：0层，渲染层不生成Element、空隙不铺、不挂脚本，地块就是一块空地
	// (同building_residence_middle进深不够时的做法)。
	basements = 0;
	layers = 0;
	floorHeights.clear();
}

float OfficeMiddleBuilding::GetPower(AREA_TYPE area) {
	// 只在办公楼中密度分区上有权重，和其余类型的分区互斥，见building_office_middle.md。
	if (area == AREA_OFFICE_MIDDLE) {
		return 1.f;
	}
	return 0.f;
}
