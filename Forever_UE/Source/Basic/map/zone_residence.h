#pragma once

#include "map/zone_mod.h"


// 住宅园区(唯一的一种，2026-12-06把高/中/低三个合成这一个)：只在高密度住宅区(AREA_RESIDENCE_HIGH)的lot里放，园区里放两栋中密度住宅楼。
class ResidenceZone : public ZoneMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("zone")
	ResidenceZone();

	static const char* GetId() { return "zone_residence"; }
	virtual const char* GetType() const override { return "zone_residence"; }
	virtual const char* GetName() override;

	static void Assign(const std::vector<const Lot*>& lots, PlacementEmitFunc emit, void* context);
	virtual void Layout(int direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;
	// 沿四面栅栏内侧每隔一段种一棵树，大门那一段让出来(按朝北坐标写，Core按大门方向旋转)。
	virtual void LayoutTrees(int direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
