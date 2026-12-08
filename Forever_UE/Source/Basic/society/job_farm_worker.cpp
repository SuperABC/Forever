#include "job_farm_worker.h"

#include "common/json.h"

using namespace std;

int FarmWorkerJob::count = 0;

FarmWorkerJob::FarmWorkerJob() : id(count++) {
}

const char* FarmWorkerJob::GetName() {
	name = "FarmWorkerJob" + to_string(id);
	return name.data();
}

void FarmWorkerJob::SetProperty() {
	milestoneNames = { "job_farm_worker" };
}

void FarmWorkerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_farm_worker.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
