#pragma once

#include "society/job_mod.h"

#include "story/change.h"


// 书店店员(2026-12-11)：organization_bookstore给room_bookstore配的岗位，上下班由脚本驱动。
class BooksellerJob : public JobMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("job")
	BooksellerJob();

	static const char* GetId() { return "job_bookseller"; }
	virtual const char* GetType() const override { return "job_bookseller"; }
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
