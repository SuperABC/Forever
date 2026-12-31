#pragma once

#include "map/room_mod.h"

#include <string>


// 固体仓库的库房(2026-12-08)：生成一个storage_solid仓库，配1名仓管员，见room_storage_solid.md。
class SolidStorageRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	SolidStorageRoom();

	static const char* GetId() { return "room_storage_solid"; }
	virtual const char* GetType() const override { return "room_storage_solid"; }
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
