#include "job_beautician.h"

#include "common/json.h"

using namespace std;

int BeauticianJob::count = 0;

BeauticianJob::BeauticianJob() : id(count++) {
}

const char* BeauticianJob::GetName() {
	name = "BeauticianJob" + to_string(id);
	return name.data();
}

void BeauticianJob::SetProperty() {
	milestoneNames = { "job_beautician" };
}

void BeauticianJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_beautician.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
