#pragma once

#include "society/job_mod.h"

#include "story/change.h"


class RanchWorkerJob : public JobMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("job")
	RanchWorkerJob();

	static const char* GetId() { return "job_ranch_worker"; }
	virtual const char* GetType() const override { return "job_ranch_worker"; }
	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) override;
	virtual const char* GetName() override;
	virtual void SetProperty() override;

public:
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
