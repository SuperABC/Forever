#include "job_ranch_worker.h"

#include "common/json.h"

using namespace std;

int RanchWorkerJob::count = 0;

RanchWorkerJob::RanchWorkerJob() : id(count++) {
}

const char* RanchWorkerJob::GetName() {
	name = "RanchWorkerJob" + to_string(id);
	return name.data();
}

void RanchWorkerJob::SetProperty() {
	milestoneNames = { "job_ranch_worker" };
}

void RanchWorkerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_ranch_worker.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
