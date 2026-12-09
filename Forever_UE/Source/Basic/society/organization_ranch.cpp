#include "organization_ranch.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>
#include <cstdlib>

using namespace std;

int RanchOrganization::count = 0;

RanchOrganization::RanchOrganization() : id(count++) {
	// 有Script才会被Economy::RunServices写入每日变量(self.delivery.*)，脚本里每天上午指挥员工送货，见organization_ranch.script。
	milestoneNames = { "organization_ranch" };
	initialFunds = 20000000;                // 20万元
	shareholders = vector<float>(10, 0.1f); // 10个股东各占10%
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	wage = 10000;                           // 每个员工每日100元
}

const char* RanchOrganization::GetName() {
	name = "RanchOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& RanchOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_ranch", { 1, 1 } } };
	return requirements;
}

void RanchOrganization::DesignJobsForRoom(const string& componentType, const string&,
	const string& roomType, const string& roomTag, const string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 牧场房间按容纳量满编定员。
	if (componentType != "component_ranch") return;
	if (roomType == "room_ranch") {
		for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_ranch_worker" });
	}
}

void RanchOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 工人跟着利润扩缩；超编（房间容量的2倍以内）会提高工坊产能，所以岗位已满且利润高时才扩招。
	int workers = PlannedCount(vacancies, "job_ranch_worker");
	int delta = HeadcountDelta(state, workers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_ranch_worker", delta, 50, 200);
}
