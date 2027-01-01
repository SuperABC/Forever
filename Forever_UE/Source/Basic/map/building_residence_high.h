#pragma once

#include "map/building_mod.h"


// 住宅(高密度)：只在住宅高密度分区(AREA_RESIDENCE_HIGH)上有权重。
class ResidenceHighBuilding : public BuildingMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("building")
	ResidenceHighBuilding();

	static const char* GetId() { return "building_residence_high"; }
	virtual const char* GetType() const override { return "building_residence_high"; }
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
	// 两种布局，由Layout()等概率挑选，见building_residence_high.md。
	void LayoutWing(int direction, const Quad& quad);
	void LayoutTwin(int direction, const Quad& quad);
	void LayoutArray(int direction, const Quad& quad);
	std::string groundTemplate; // 这一栋一楼用的模板，Layout*里写，室外布置用

	static int count;
	int id;
	std::string name;
};
