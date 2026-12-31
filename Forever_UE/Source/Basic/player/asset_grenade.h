#pragma once

#include "player/asset_mod.h"

#include <string>
#include <vector>


class GrenadeAsset : public AssetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("asset")
	// args：config.json里这个mod条目的参数串，支持--script(见本mod的.md)。
	explicit GrenadeAsset(const std::string& args = "");

	static const char* GetId() { return "asset_grenade"; }
	virtual const char* GetType() const override { return "asset_grenade"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "手雷"; } // 投掷列表等界面显示
	virtual void SetProperty() override;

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
