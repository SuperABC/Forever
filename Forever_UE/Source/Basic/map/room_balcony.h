#pragma once

#include "map/room_mod.h"

#include <string>


// 阳台：高密度住宅array布局里fg+-/fu+-的4~7号single，目前是空房间，设计见room_balcony.md。
class BalconyRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	BalconyRoom();

	static const char* GetId() { return "room_balcony"; }
	virtual const char* GetType() const override { return "room_balcony"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;
	virtual void Layout(const RoomLayoutInfo& info) override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
