#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// 办公室room：OfficeBuilding(三档密度)的房间。
class OfficeRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	OfficeRoom();

	static const char* GetId() { return "room_office"; }
	// 按tag分配用的tag->权重(注册时交给RoomFactory，见room_factory.md)。不自带component：办公楼按tag分配时每层给一个component_office。
	// 它也是office tag的退化房间：以后加了别的办公房间，想让它们取代这个通用办公室就把权重改成0。
	static const std::unordered_map<std::string, float>& GetTags() { static const std::unordered_map<std::string, float> tags = { { "office", 1.f } }; return tags; }
	virtual const char* GetType() const override { return "room_office"; }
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
