#pragma once

#include "map/component_mod.h"

#include <string>


// 美容院的组件(2026-12-11)：room_beauty自带，organization_beauty认领。
class BeautyComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	BeautyComponent();

	static const char* GetId() { return "component_beauty"; }
	virtual const char* GetType() const override { return "component_beauty"; }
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
