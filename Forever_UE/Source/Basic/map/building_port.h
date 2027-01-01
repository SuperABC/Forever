#pragma once

#include "map/building_mod.h"


// 港口：只靠路网里的预设(roadnet presets，id"building_port")落地，不自己选地块。
// 靠路一侧是客运楼(候船厅、售票厅、主厅、超市和后仓)，远离路的一侧(水面上)有8个船位，开局各停一艘船。
class PortBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	PortBuilding();

	static const char* GetId() { return "building_port"; }
	virtual const char* GetType() const override { return "building_port"; }
	virtual const char* GetName() override;

	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

	static void Assign(const std::vector<const Lot*>& lots, PlacementEmitFunc emit, void* context);
	static float RandomAcreage();
	static float GetAcreageMin();
	static float GetAcreageMax();
	static float GetPower(AREA_TYPE area); // 恒0，不参与CDF

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
