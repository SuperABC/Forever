#pragma once

#include "map/room_mod.h"

#include <string>


// 安检区(火车站、机场共用)，设计见room_security.md。
class SecurityRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	SecurityRoom();

	static const char* GetId() { return "room_security"; }
	virtual const char* GetType() const override { return "room_security"; }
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
