#pragma once

#include "map/component_mod.h"

#include <string>


// 住宅的component：高/中密度住宅整栋一个，低密度别墅一个；无字段、无逻辑的trivial占位，详见component_residence.md。
class ResidenceComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	ResidenceComponent();

	static const char* GetId() { return "component_residence"; }
	virtual const char* GetType() const override { return "component_residence"; }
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
