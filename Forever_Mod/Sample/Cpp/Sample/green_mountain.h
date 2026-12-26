#pragma once

#include "map/green_mod.h"


// 山区绿化：不铺地面，只在手绘的 green_mountain 多边形里成片布置高山橡、松、灌丛、岩石、露岩和倒木。
// 仅由路网里的显式 id 使用（权重都是0），不会随机落到普通绿化区。资产都在 Sample 插件里。
class MountainGreen : public GreenMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("green")
	MountainGreen();

	static const char* GetId() { return "green_mountain"; }
	virtual const char* GetType() const override { return "green_mountain"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "山岭"; }

	virtual void LayoutGreen() override;

	// 都是0：不能被随机选进别的绿化区；地图里显式写green_mountain时仍然能创建。
	static float GetPowerFree();
	static float GetPowerLinked();

	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
