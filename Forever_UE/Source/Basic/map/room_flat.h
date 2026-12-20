#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// Room域默认内容：各类型的属性和设计见room_flat.md。
class FlatRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	FlatRoom();

	static const char* GetId() { return "room_flat"; }
	// 按tag分配用的tag->权重(注册时交给RoomFactory，见room_factory.md)。不自带component：住宅楼按tag分配时给component_residence(整栋一个)。
	// 它也是flat tag的退化房间：以后加了别的flat房间，想让它们取代这个通用房间就把这里的权重改成0。
	static const std::unordered_map<std::string, float>& GetTags() { static const std::unordered_map<std::string, float> tags = { { "flat", 1.f } }; return tags; }
	virtual const char* GetType() const override { return "room_flat"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;
	virtual float GetLightBrightness(const RoomLightInfo& info) const override; // 半夜关灯
	// 随机户型+家具布局，设计见room_flat.md"家具布局"。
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
