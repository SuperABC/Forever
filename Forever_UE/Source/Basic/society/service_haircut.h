#pragma once

#include "society/service_mod.h"

#include <string>


// 理发店的服务(大类haircut，状态"发型"，2026-12-11)：设计见service_haircut.md。
class HaircutService : public ServiceMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("service")
	HaircutService();

	static const char* GetId() { return "service_haircut"; }
	static const char* GetCategory() { return "haircut"; }
	static float GetPower() { return 1.f; }
	virtual const char* GetType() const override { return "service_haircut"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;

	virtual float DailyDemand(int64_t wealth, int age) const override;
	virtual int64_t Budget(int64_t wealth) const override;
	virtual float DemandToPercent(float demand, float dailyDemand) const override;
	virtual float PercentToDemand(float percent, float dailyDemand) const override;
	virtual float DecayPercent(float percent, double seconds, float dailyDemand) const override;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
