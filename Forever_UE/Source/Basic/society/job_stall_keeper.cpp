#include "job_stall_keeper.h"

#include "common/json.h"

using namespace std;

int StallKeeperJob::count = 0;

StallKeeperJob::StallKeeperJob() : id(count++) {
}

const char* StallKeeperJob::GetName() {
	name = "StallKeeperJob" + to_string(id);
	return name.data();
}

void StallKeeperJob::SetProperty() {
	milestoneNames = { "job_stall_keeper" };
}

void StallKeeperJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_stall_keeper.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
