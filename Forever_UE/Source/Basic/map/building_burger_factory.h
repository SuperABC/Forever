#pragma once

#include "map/building_mod.h"


// 汉堡厂(2026-12-08)：只在工厂高密度分区(AREA_INDUSTRY_HIGH)上有权重。
// 地下一层车库(小车/货车) + 地上2~4层，每层一整间汉堡车间(room_burger_factory)，见building_burger_factory.md。
class BurgerFactoryBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	BurgerFactoryBuilding();

	static const char* GetId() { return "building_burger_factory"; }
	virtual const char* GetType() const override { return "building_burger_factory"; }
	virtual const char* GetName() override;

	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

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

};
