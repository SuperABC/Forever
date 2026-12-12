#pragma once

#include "industry/storage_mod.h"

#include <string>


// 书店的仓库(2026-12-11)：room_bookstore的storageType。
class BookstoreStorage : public StorageMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("storage")
	BookstoreStorage();

	static const char* GetId() { return "storage_bookstore"; }
	virtual const char* GetType() const override { return "storage_bookstore"; }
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
