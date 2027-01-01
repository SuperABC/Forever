#pragma once

#include "map/building_mod.h"


// 固体仓库(2026-12-08)：只在工厂中密度分区(AREA_INDUSTRY_MIDDLE)上有权重。
// 临街装卸场 + 一整排8m高的库房(room_storage_solid，每间一个storage_solid仓库)，见building_storage_solid.md。
class StorageSolidBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	StorageSolidBuilding();

	static const char* GetId() { return "building_storage_solid"; }
	virtual const char* GetType() const override { return "building_storage_solid"; }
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
	static int count;
	int id;
	std::string name;

};
