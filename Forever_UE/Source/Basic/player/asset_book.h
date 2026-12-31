#pragma once

#include "player/asset_mod.h"

#include <string>
#include <vector>


// 书(2026-12-11)：玩家在书店买到的物品，见asset_book.md。
class BookAsset : public AssetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("asset")
	// args：config.json里这个mod条目的参数串，支持--script(同asset_burger)。
	explicit BookAsset(const std::string& args = "");

	static const char* GetId() { return "asset_book"; }
	virtual const char* GetType() const override { return "asset_book"; }
	virtual const char* GetDisplay() override { return "书"; }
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
	std::vector<std::string> extraScripts; // --script a,b：追加到milestoneNames后面的脚本
};
