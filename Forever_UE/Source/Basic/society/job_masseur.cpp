#include "job_masseur.h"

#include "common/json.h"

using namespace std;

int MasseurJob::count = 0;

MasseurJob::MasseurJob() : id(count++) {
}

const char* MasseurJob::GetName() {
	name = "MasseurJob" + to_string(id);
	return name.data();
}

void MasseurJob::SetProperty() {
	milestoneNames = { "job_masseur" };
}

void MasseurJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_masseur.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
