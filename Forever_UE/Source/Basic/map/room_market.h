#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>


// 超市营业room：低密度商业的超市一楼整个大厅。不带tag、不自带component，由超市楼整栋一个component_shop。
class MarketRoom : public RoomMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("room")
	MarketRoom();

	static const char* GetId() { return "room_market"; }
	virtual const char* GetType() const override { return "room_market"; }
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
