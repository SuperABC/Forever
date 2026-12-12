#pragma once

#include "map/component_mod.h"

#include <string>


// 理发店的组件(2026-12-11)：room_barber自带，organization_barber认领。
class BarberComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	BarberComponent();

	static const char* GetId() { return "component_barber"; }
	virtual const char* GetType() const override { return "component_barber"; }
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
