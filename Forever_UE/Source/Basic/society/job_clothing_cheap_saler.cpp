#include "job_clothing_cheap_saler.h"

#include "common/json.h"

using namespace std;

int CheapClothingSalerJob::count = 0;

CheapClothingSalerJob::CheapClothingSalerJob() : id(count++) {
}

const char* CheapClothingSalerJob::GetName() {
	name = "CheapClothingSalerJob" + to_string(id);
	return name.data();
}

void CheapClothingSalerJob::SetProperty() {
	milestoneNames = { "job_clothing_cheap_saler" };
}

void CheapClothingSalerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_clothing_cheap_saler.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
