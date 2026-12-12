#include "job_market_saler.h"

#include "common/json.h"

using namespace std;

int MarketSalerJob::count = 0;

MarketSalerJob::MarketSalerJob() : id(count++) {
}

const char* MarketSalerJob::GetName() {
	name = "MarketSalerJob" + to_string(id);
	return name.data();
}

void MarketSalerJob::SetProperty() {
	milestoneNames = { "job_market_saler" };
}

void MarketSalerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_market_saler.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
