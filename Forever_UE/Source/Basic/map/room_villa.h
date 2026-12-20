#pragma once

#include "map/room_mod.h"

#include <string>


// 别墅：低密度住宅(building_residence_low)每栋里的一个房间(客厅)用它，一栋住6个人，设计见room_villa.md。
class VillaRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	VillaRoom();

	static const char* GetId() { return "room_villa"; }
	virtual const char* GetType() const override { return "room_villa"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;
	virtual float GetLightBrightness(const RoomLightInfo& info) const override; // 半夜关灯

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
