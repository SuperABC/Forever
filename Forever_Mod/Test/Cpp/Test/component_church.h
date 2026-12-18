#pragma once

#include "map/component_mod.h"

#include <string>


// 教堂：一栋教堂的房间(礼拜堂、办公室)挂在同一个组合下，见component_church.md。
class ChurchComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	ChurchComponent();

	static const char* GetId() { return "component_church"; }
	virtual const char* GetType() const override { return "component_church"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "教堂"; }

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
