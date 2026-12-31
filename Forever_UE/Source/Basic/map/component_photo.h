#pragma once

#include "map/component_mod.h"

#include <string>


// 照相馆的组件(2026-12-11)：room_photo自带，organization_photo认领。
class PhotoComponent : public ComponentMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("component")
	PhotoComponent();

	static const char* GetId() { return "component_photo"; }
	virtual const char* GetType() const override { return "component_photo"; }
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
