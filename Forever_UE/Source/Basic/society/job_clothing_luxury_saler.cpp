#include "job_clothing_luxury_saler.h"

#include "common/json.h"

using namespace std;

int LuxuryClothingSalerJob::count = 0;

LuxuryClothingSalerJob::LuxuryClothingSalerJob() : id(count++) {
}

const char* LuxuryClothingSalerJob::GetName() {
	name = "LuxuryClothingSalerJob" + to_string(id);
	return name.data();
}

void LuxuryClothingSalerJob::SetProperty() {
	milestoneNames = { "job_clothing_luxury_saler" };
}

void LuxuryClothingSalerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_clothing_luxury_saler.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
