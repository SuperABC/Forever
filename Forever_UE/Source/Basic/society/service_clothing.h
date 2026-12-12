#pragma once

#include "society/service_mod.h"

#include <string>


// 服装店的服务(大类clothing，状态"着装"，2026-12-11)：设计见service_clothing.md。
class ClothingService : public ServiceMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("service")
	ClothingService();

	static const char* GetId() { return "service_clothing"; }
	static const char* GetCategory() { return "clothing"; }
	static float GetPower() { return 1.f; }
	virtual const char* GetType() const override { return "service_clothing"; }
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
