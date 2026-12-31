#include "job_photographer.h"

#include "common/json.h"

using namespace std;

int PhotographerJob::count = 0;

PhotographerJob::PhotographerJob() : id(count++) {
}

const char* PhotographerJob::GetName() {
	name = "PhotographerJob" + to_string(id);
	return name.data();
}

void PhotographerJob::SetProperty() {
	milestoneNames = { "job_photographer" };
}

void PhotographerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_photographer.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
