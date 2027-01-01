#pragma once

#include "map/building_mod.h"


// 商店(高密度)：只在商店高密度分区(AREA_COMMERCE_HIGH)上有权重。
class CommerceHighBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	CommerceHighBuilding();

	static const char* GetId() { return "building_commerce_high"; }
	virtual const char* GetType() const override { return "building_commerce_high"; }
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
	// 商场(preset_commerce_mall_*)；楼体放不下商场时用LayoutCompact(双内街小楼，preset_commerce_twinlane_*)。
	void LayoutMall(int direction);
	void LayoutCompact(int direction);

	static int count;
	int id;
	std::string name;
};
