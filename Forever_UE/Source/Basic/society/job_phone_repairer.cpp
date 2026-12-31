#include "job_phone_repairer.h"

#include "common/json.h"

using namespace std;

int PhoneRepairerJob::count = 0;

PhoneRepairerJob::PhoneRepairerJob() : id(count++) {
}

const char* PhoneRepairerJob::GetName() {
	name = "PhoneRepairerJob" + to_string(id);
	return name.data();
}

void PhoneRepairerJob::SetProperty() {
	milestoneNames = { "job_phone_repairer" };
}

void PhoneRepairerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_phone_repairer.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
