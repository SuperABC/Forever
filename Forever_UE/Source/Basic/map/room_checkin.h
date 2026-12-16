#pragma once

#include "map/room_mod.h"

#include <string>


// 机场自助值机厅，设计见room_checkin.md。
class CheckinRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	CheckinRoom();

	static const char* GetId() { return "room_checkin"; }
	virtual const char* GetType() const override { return "room_checkin"; }
	virtual const char* GetName() override;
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
