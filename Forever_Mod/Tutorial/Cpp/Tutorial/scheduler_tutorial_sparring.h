#pragma once

#include "populace/scheduler_mod.h"

#include <string>


// 新手教学练枪陪练(周强/吴明)专用的Scheduler：只挂tut_sparring.script(打倒后几秒在停车场站起来)，不带schedule_empty
// (测试选项、复活回家——陪练没有家)和citizen_common(受伤逃跑)，没有日程。权重为0，只有spawn_npc显式写scheduler才会用。
// 见scheduler_tutorial_sparring.md。
class TutorialSparringScheduler : public SchedulerMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("scheduler")
	TutorialSparringScheduler();

	static const char* GetId() { return "scheduler_tutorial_sparring"; }
	virtual const char* GetType() const override { return "scheduler_tutorial_sparring"; }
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
