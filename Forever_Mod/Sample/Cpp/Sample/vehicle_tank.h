#pragma once

#include "traffic/vehicle_mod.h"

#include <string>


// 坦克(T-34-85)：测"一个复杂载具完全由外部mod提供"。这里只指定蓝图、尺寸、下车点和脚本，
// 操控(差速转向、炮塔跟镜头、履带动画、开炮)全在蓝图里，见vehicle_tank.md。
class TankVehicle : public VehicleMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("vehicle")
	TankVehicle();

	static const char* GetId() { return "vehicle_tank"; }
	// 种类是tank：现在没有收tank的车位，所以开局不会刷出来；等有了军事基地再往里放。
	static const char* GetCategory() { return "truck"; } // 2026-12-20 临时改回truck试第一视角，用户之后会让改回tank
	virtual const char* GetType() const override { return "vehicle_tank"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "坦克"; } // 给玩家看的名字(对话历史标题等)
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
