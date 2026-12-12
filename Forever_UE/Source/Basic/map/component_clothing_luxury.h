#pragma once

#include "map/component_mod.h"

#include <string>


// 高档服装店的组件(2026-12-12)：room_clothing_luxury自带，organization_clothing_luxury认领。
class LuxuryClothingComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	LuxuryClothingComponent();

	static const char* GetId() { return "component_clothing_luxury"; }
	virtual const char* GetType() const override { return "component_clothing_luxury"; }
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
