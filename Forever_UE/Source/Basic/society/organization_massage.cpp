#include "organization_massage.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>

using namespace std;

namespace {
	constexpr int64_t kPrice = 10000;          // 每份100元(分)
	constexpr float kQuality = 0.3f;
	constexpr int kServicesPerWorkerPerDay = 4; // 每个在岗员工每天能做的份数：满产时每人每天营业额400元
}

int MassageOrganization::count = 0;

MassageOrganization::MassageOrganization() : id(count++) {
	milestoneNames = { "organization_massage" };

	initialFunds = 10000000;              // 10万元
	shareholders = vector<float>(2, 0.5f); // 2个股东各占50%
	dividendPayoutRatio = 0.5f;            // 税后利润分一半，其余留在企业账户
	wage = 20000;                          // 每个员工每日200元(2026-12-12用户定)
}

const char* MassageOrganization::GetName() {
	name = "MassageOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& MassageOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_massage", { 1, 1 } } };
	return requirements;
}

void MassageOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按房间容纳量满编定员：只认自己的组件里按shop tag抽到(或按id分到)的room_massage。
	if (componentType != "component_massage" || (roomTag != "shop" && roomType != "room_massage")) return;
	for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_masseur" });
}

void MassageOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 按摩师跟着利润扩缩（每个房间满编到2倍之间，裁到一半为止），同商店。
	int workers = PlannedCount(vacancies, "job_masseur");
	int delta = HeadcountDelta(state, workers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_masseur", delta, 50, 200);
}

void MassageOrganization::CollectServices(Container* script, const vector<string>&, RequestHandle*) {
	services.clear();
	if (!script) return;
	// 系统每天把在岗人数写进self.employees；产能=在岗人数x每人每天份数(同视频公司)。
	const ValueType* value = script->FindValue("employees");
	const int employees = value ? ToInt(*value) : 0;
	if (employees <= 0) return;

	ServiceOffer offer;
	offer.name = "massage";
	offer.type = "massage";
	offer.unitPrice = kPrice;
	offer.quality = kQuality;
	offer.capacity = employees * kServicesPerWorkerPerDay;
	services.push_back(offer);
}
