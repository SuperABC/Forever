#pragma once

#include "traffic/vehicle_mod.h"

#include <string>


class TruckDumpVehicle : public VehicleMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("vehicle")
	TruckDumpVehicle();

	static const char* GetId() { return "vehicle_truck_dump"; }
	static const char* GetCategory() { return "truck"; }
	virtual const char* GetType() const override { return "vehicle_truck_dump"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "自卸车"; } // 给玩家看的名字(对话历史标题等)
	virtual void SetProperty() override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
