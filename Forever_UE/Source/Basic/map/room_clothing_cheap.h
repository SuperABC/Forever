#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// 廉价服装店营业room(shop tag，2026-12-11)，设计见room_clothing_cheap.md。
class CheapClothingRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	CheapClothingRoom();

	static const char* GetId() { return "room_clothing_cheap"; }
	// 按tag分配(BuildingMod::AssignRoomTag/ArrangeRowTag)用的tag->权重和自带component，注册时交给RoomFactory，见room_factory.md。
	static const std::unordered_map<std::string, float>& GetTags() { static const std::unordered_map<std::string, float> tags = { { "shop", 0.5f } }; return tags; }
	static const char* GetComponent() { return "component_clothing_cheap"; }
	virtual const char* GetType() const override { return "room_clothing_cheap"; }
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
