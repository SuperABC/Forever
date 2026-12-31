#include "job_barber.h"

#include "common/json.h"

using namespace std;

int BarberJob::count = 0;

BarberJob::BarberJob() : id(count++) {
}

const char* BarberJob::GetName() {
	name = "BarberJob" + to_string(id);
	return name.data();
}

void BarberJob::SetProperty() {
	milestoneNames = { "job_barber" };
}

void BarberJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_barber.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
