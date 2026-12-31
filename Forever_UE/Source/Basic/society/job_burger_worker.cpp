#include "job_burger_worker.h"

#include "common/json.h"

using namespace std;

int BurgerWorkerJob::count = 0;

BurgerWorkerJob::BurgerWorkerJob() : id(count++) {
}

const char* BurgerWorkerJob::GetName() {
	name = "BurgerWorkerJob" + to_string(id);
	return name.data();
}

void BurgerWorkerJob::SetProperty() {
	milestoneNames = { "job_burger_worker" };
}

void BurgerWorkerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_burger_worker.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
