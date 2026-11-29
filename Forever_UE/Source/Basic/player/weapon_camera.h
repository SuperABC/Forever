#pragma once

#include "player/weapon_mod.h"

#include <string>
#include <vector>


class CameraWeapon : public WeaponMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("weapon")
	// args：config.json里这个mod条目的参数串，支持--script(见本mod的.md)。
	explicit CameraWeapon(const std::string& args = "");

	static const char* GetId() { return "weapon_camera"; }
	virtual const char* GetType() const override { return "weapon_camera"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;
	// 开火=拍照：向Core发Post "screen capture"请求。
	virtual void OnFire(RequestHandle* request) override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
	std::vector<std::string> extraScripts; // --script a,b：追加到milestoneNames后面的脚本
};
