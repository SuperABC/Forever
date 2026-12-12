#include "organization_phone.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>

using namespace std;

namespace {
	constexpr int64_t kPrice = 8000;          // 每份80元(分)
	constexpr float kQuality = 0.3f;
	constexpr int kServicesPerWorkerPerDay = 5; // 每个在岗员工每天能做的份数：满产时每人每天营业额400元
}

int PhoneOrganization::count = 0;

PhoneOrganization::PhoneOrganization() : id(count++) {
	milestoneNames = { "organization_phone" };

	initialFunds = 10000000;              // 10万元
	shareholders = vector<float>(2, 0.5f); // 2个股东各占50%
	dividendPayoutRatio = 0.5f;            // 税后利润分一半，其余留在企业账户
	wage = 15000;                          // 每个员工每日150元(2026-12-12用户定)
}

const char* PhoneOrganization::GetName() {
	name = "PhoneOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& PhoneOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_phone", { 1, 1 } } };
	return requirements;
}

void PhoneOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按房间容纳量满编定员：只认自己的组件里按shop tag抽到(或按id分到)的room_phone。
	if (componentType != "component_phone" || (roomTag != "shop" && roomType != "room_phone")) return;
	for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_phone_repairer" });
}

void PhoneOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 手机维修工跟着利润扩缩（每个房间满编到2倍之间，裁到一半为止），同商店。
	int workers = PlannedCount(vacancies, "job_phone_repairer");
	int delta = HeadcountDelta(state, workers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_phone_repairer", delta, 50, 200);
}

void PhoneOrganization::CollectServices(Container* script, const vector<string>&, RequestHandle*) {
	services.clear();
	if (!script) return;
	// 系统每天把在岗人数写进self.employees；产能=在岗人数x每人每天份数(同视频公司)。
	const ValueType* value = script->FindValue("employees");
	const int employees = value ? ToInt(*value) : 0;
	if (employees <= 0) return;

	ServiceOffer offer;
	offer.name = "phone";
	offer.type = "phone";
	offer.unitPrice = kPrice;
	offer.quality = kQuality;
	offer.capacity = employees * kServicesPerWorkerPerDay;
	services.push_back(offer);
}
