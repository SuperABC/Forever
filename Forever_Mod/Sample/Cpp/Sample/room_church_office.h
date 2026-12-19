#pragma once

#include "map/room_mod.h"

#include <string>


// 教堂的办公室(钟楼下面的侧室)：陈设在建筑的成品模型里，不摆家具，见room_church_office.md。
class ChurchOfficeRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	ChurchOfficeRoom();

	static const char* GetId() { return "room_church_office"; }
	virtual const char* GetType() const override { return "room_church_office"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "教堂办公室"; }

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
