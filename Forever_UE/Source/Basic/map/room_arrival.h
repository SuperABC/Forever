#pragma once

#include "map/room_mod.h"

#include <string>


// 机场出站口(接机)，设计见room_arrival.md。
class ArrivalRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	ArrivalRoom();

	static const char* GetId() { return "room_arrival"; }
	virtual const char* GetType() const override { return "room_arrival"; }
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
