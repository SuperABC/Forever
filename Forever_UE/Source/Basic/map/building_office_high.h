#pragma once

#include "map/building_mod.h"


// 办公楼(高密度)：只在办公楼高密度分区(AREA_OFFICE_HIGH)上有权重。
class OfficeHighBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	OfficeHighBuilding();

	static const char* GetId() { return "building_office_high"; }
	virtual const char* GetType() const override { return "building_office_high"; }
	virtual const char* GetName() override;

	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

	static void Assign(const std::vector<const Lot*>& lots, PlacementEmitFunc emit, void* context);
	static float RandomAcreage();
	static float GetAcreageMin();
	static float GetAcreageMax();
	static float GetPower(AREA_TYPE area);

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	// 两种布局(L型 / 底座塔楼)，basements已经在Layout()里定好，officeFloors=地上办公层数。
	void LayoutL(int direction, int officeFloors);
	void LayoutTower(int direction, int officeFloors);

	static int count;
	int id;
	std::string name;
};
