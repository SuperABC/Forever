#pragma once

#include "map/component_mod.h"

#include <string>


// 超市的组件(2026-12-11从component_shop独立出来)：building_commerce_low的超市大厅、仓库、地下停车场共用一个，organization_market认领。
class MarketComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	MarketComponent();

	static const char* GetId() { return "component_market"; }
	virtual const char* GetType() const override { return "component_market"; }
	virtual const char* GetName() override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
