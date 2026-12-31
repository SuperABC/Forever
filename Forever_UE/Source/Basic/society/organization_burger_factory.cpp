#include "organization_burger_factory.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>
#include <cstdlib>

using namespace std;

int BurgerFactoryOrganization::count = 0;

BurgerFactoryOrganization::BurgerFactoryOrganization() : id(count++) {
	// 有Script才会被Economy::RunServices写入每日变量(self.delivery.*)，脚本里每天上午指挥员工送货，见organization_burger_factory.script。
	// organization_trucks：开局分配3~6辆货车。
	milestoneNames = { "organization_burger_factory", "organization_trucks" };
	initialFunds = 20000000;                // 20万元
	shareholders = vector<float>(10, 0.1f); // 10个股东各占10%
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	wage = 12000;                           // 每个员工每日120元(2026-12-12用户定)
}

const char* BurgerFactoryOrganization::GetName() {
	name = "BurgerFactoryOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& BurgerFactoryOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_burger_factory", { 1, 1 } } };
	return requirements;
}

void BurgerFactoryOrganization::DesignJobsForRoom(const string& componentType, const string&,
	const string& roomType, const string& roomTag, const string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 汉堡厂房间按容纳量满编定员。
	if (componentType != "component_burger_factory") return;
	if (roomType == "room_burger_factory") {
		for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_burger_worker" });
	}
}

void BurgerFactoryOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 工人跟着利润扩缩；超编（房间容量的2倍以内）会提高工坊产能，所以岗位已满且利润高时才扩招。
	int workers = PlannedCount(vacancies, "job_burger_worker");
	int delta = HeadcountDelta(state, workers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_burger_worker", delta, 50, 200);
}
