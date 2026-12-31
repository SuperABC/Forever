#pragma once

#include "populace/scheduler_mod.h"

#include <string>


// 给市民指定自制人物模型的日程(外部mod用自己的骨骼网格当市民外观的例子)，见scheduler_sample.md。
class SampleScheduler : public SchedulerMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("scheduler")
	SampleScheduler();

	static const char* GetId() { return "scheduler_sample"; }
	virtual const char* GetType() const override { return "scheduler_sample"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;
	// 按性别指定avatar：男女各一个骨骼网格。
	virtual void SetCitizen(bool female, const Time& born) override;

	// 注册时作为权重传给SchedulerFactory::RegisterScheduler：和scheduler_basic一样是1，两个都启用时市民各占约一半。
	static float GetPower() { return 1.f; }

	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) override {}

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
