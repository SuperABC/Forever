#pragma once

#include "populace/scheduler_mod.h"

#include <string>


// 新手教学向导(林夏)专用的Scheduler：只挂tut_guide.script，不带schedule_empty(测试选项)和citizen_common(受伤逃跑)，
// 没有日程。权重为0，开局/人口变化随机分配Scheduler时永远抽不到，只有spawn_npc显式写scheduler才会用。见scheduler_tutorial_guide.md。
class TutorialGuideScheduler : public SchedulerMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("scheduler")
	TutorialGuideScheduler();

	static const char* GetId() { return "scheduler_tutorial_guide"; }
	virtual const char* GetType() const override { return "scheduler_tutorial_guide"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;

	// 注册时作为权重传给SchedulerFactory::RegisterScheduler：0=不参与随机分配。
	static float GetPower() { return 0.f; }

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
