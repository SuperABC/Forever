#pragma once

#include "society/job_mod.h"

#include "story/change.h"


// 手机维修工(2026-12-11)：organization_phone给room_phone配的岗位，上下班由脚本驱动。
class PhoneRepairerJob : public JobMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("job")
	PhoneRepairerJob();

	static const char* GetId() { return "job_phone_repairer"; }
	virtual const char* GetType() const override { return "job_phone_repairer"; }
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
