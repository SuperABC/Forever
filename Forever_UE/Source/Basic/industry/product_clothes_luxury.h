#pragma once

#include "industry/product_mod.h"

#include <string>


// 高档服装(2026-12-12)：全靠进口，见product_clothes_luxury.md。
class LuxuryClothesProduct : public ProductMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("product")
	LuxuryClothesProduct();

	static const char* GetId() { return "product_clothes_luxury"; }
	virtual const char* GetType() const override { return "product_clothes_luxury"; }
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
