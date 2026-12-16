#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// 路边摊摊位room：低密度商业的路边摊每个摊位一间。tag stall，自带component_stall(每个摊位各一个)。
// 它也是stall tag的退化房间：以后加了别的摊位房间，想让它们取代这个通用摊位就把权重改成0。
class StallRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	StallRoom();

	static const char* GetId() { return "room_stall"; }
	// 按tag分配(BuildingMod::AssignRoomTag/ArrangeRowTag)用的tag->权重和自带component，注册时交给RoomFactory，见room_factory.md。
	static const std::unordered_map<std::string, float>& GetTags() { static const std::unordered_map<std::string, float> tags = { { "stall", 1.f } }; return tags; }
	static const char* GetComponent() { return "component_stall"; }
	virtual const char* GetType() const override { return "room_stall"; }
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
