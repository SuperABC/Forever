#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// 屋顶设备区，设计见room_roof.md。
class RoofRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	RoofRoom();

	static const char* GetId() { return "room_roof"; }
	// 按tag分配(BuildingMod::AssignRoomTag)用的tag->权重，component由建筑给，见room_factory.md。
	static const std::unordered_map<std::string, float>& GetTags() { static const std::unordered_map<std::string, float> tags = { { "roof", 1.f } }; return tags; }
	virtual const char* GetType() const override { return "room_roof"; }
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
