#pragma once

#include "traffic/vehicle_mod.h"

#include <string>
#include <vector>


class SedanGenericVehicle : public VehicleMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("vehicle")
	// args：config.json里这个mod条目的参数串，支持--script(见本mod的.md)。
	explicit SedanGenericVehicle(const std::string& args = "");

	static const char* GetId() { return "vehicle_sedan_generic"; }
	static const char* GetCategory() { return "car"; }
	virtual const char* GetType() const override { return "vehicle_sedan_generic"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "轿车"; } // 给玩家看的名字(对话历史标题等)
	virtual void SetProperty() override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
	std::vector<std::string> extraScripts; // --script a,b：追加到milestoneNames后面的脚本
};
