#pragma once

#include "player/asset_mod.h"

#include <string>


class ShotgunAmmoAsset : public AssetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("asset")
	ShotgunAmmoAsset();

	static const char* GetId() { return "asset_ammo_shotgun"; }
	virtual const char* GetType() const override { return "asset_ammo_shotgun"; }
	virtual const char* GetDisplay() override { return "霰弹枪子弹"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
