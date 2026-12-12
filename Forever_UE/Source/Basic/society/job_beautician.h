#pragma once

#include "society/job_mod.h"

#include "story/change.h"


// 美容师(2026-12-11)：organization_beauty给room_beauty配的岗位，上下班由脚本驱动。
class BeauticianJob : public JobMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("job")
	BeauticianJob();

	static const char* GetId() { return "job_beautician"; }
	virtual const char* GetType() const override { return "job_beautician"; }
	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) override;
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
