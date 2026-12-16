#pragma once

#include "map/room_mod.h"

#include <string>


// 售票厅(火车站、港口共用)，设计见room_ticket_hall.md。
class TicketHallRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	TicketHallRoom();

	static const char* GetId() { return "room_ticket_hall"; }
	virtual const char* GetType() const override { return "room_ticket_hall"; }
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
