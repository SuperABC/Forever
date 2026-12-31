#pragma once

#include "industry/storage_mod.h"

#include <string>


// 高档服装店的仓库(2026-12-12)：room_clothing_luxury的storageType。
class LuxuryClothingStorage : public StorageMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("storage")
	LuxuryClothingStorage();

	static const char* GetId() { return "storage_clothing_luxury"; }
	virtual const char* GetType() const override { return "storage_clothing_luxury"; }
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
