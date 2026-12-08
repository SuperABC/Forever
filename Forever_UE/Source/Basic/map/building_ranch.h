#pragma once

#include "map/building_mod.h"


// 牧场(2026-12-08)：只在工厂低密度分区(AREA_INDUSTRY_LOW)上有权重，和农场同权重。
// 临街一角一间小屋(room_ranch)，地块其余部分随机铺满矮灌木，地里放两头奶牛(带动画的自定义模型)，见building_ranch.md。
class RanchBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	RanchBuilding();

	static const char* GetId() { return "building_ranch"; }
	virtual const char* GetType() const override { return "building_ranch"; }
	virtual const char* GetName() override;

	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;
	virtual void LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) override;

	static void Assign(const std::vector<Lot*>& lots, PlacementEmitFunc emit, void* context);
	static float RandomAcreage();
	static float GetAcreageMin();
	static float GetAcreageMax();
	static float GetPower(AREA_TYPE area);

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;

	// Layout定下的朝向和小屋位置(朝北坐标系，地图单位，原点在quad西北角，+X东+Y南)，LayoutTrees避开小屋铺灌木。
	// 植被进存档，读档不再调LayoutTrees，所以这些不用存。
	int facing = FACE_NORTH;
	float hutX0 = 0.f, hutX1 = 0.f, hutY0 = 0.f, hutY1 = 0.f;
};
