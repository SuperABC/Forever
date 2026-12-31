#include "organization_video_company.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>

using namespace std;

namespace {
	constexpr int64_t kVideoPrice = 1500;     // 每份视频15元(分)，2026-12-12从10元调高(试过20元，出口收入太多、城里钱膨胀太快)
	constexpr float kVideoQuality = 0.1f;
	constexpr int kVideosPerWorkerPerDay = 100; // 每个在岗视频制作员每天能做的份数(2026-12-11从20调到40，2026-12-12调到100：内销需求固定，多出的产能按Core公式出口，40份时人均产出约73元付不起150元日薪)
}

int VideoCompanyOrganization::count = 0;

VideoCompanyOrganization::VideoCompanyOrganization() : id(count++) {
	milestoneNames = { "organization_video_company" };

	initialFunds = 10000000;         // 10万元(2026-12-12从20万降下来：重启要10个股东各出1/10，2万元门槛全城只有约10人够)
	shareholders = vector<float>(10, 0.1f); // 10个股东各占10%
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	exportServices = true;                  // 视频可以卖到城外：市内卖不完的产能按Core的公式出口(单价同市内)
	wage = 25000;                    // 每个员工每日250元(2026-12-12用户定)
}

const char* VideoCompanyOrganization::GetName() {
	name = "VideoCompanyOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& VideoCompanyOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_office", { 1, 2 } } };
	return requirements;
}

void VideoCompanyOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按房间容纳量满编定员。
	// 高/中密度办公楼每层一个component_office，里面是按office tag抽到的各种办公房间：按tag认；低密度按id分的room_office按类型认。
	if (componentType != "component_office" || (roomTag != "office" && roomType != "room_office")) return;
	for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_video_maker" });
}

void VideoCompanyOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 视频制作员跟着利润扩缩（每个房间满编的20%~2倍之间：亏钱时一个月一个月缩编，尽量不走到倒闭一次裁光）。
	int makers = PlannedCount(vacancies, "job_video_maker");
	int delta = HeadcountDelta(state, makers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_video_maker", delta, 20, 200);
}

void VideoCompanyOrganization::CollectServices(Container* script, const vector<string>&, RequestHandle*) {
	services.clear();
	if (!script) return;
	// 系统每天把在岗人数写进self.employees；产能=在岗视频制作员数x每人每天份数。
	const ValueType* value = script->FindValue("employees");
	int employees = value ? ToInt(*value) : 0;
	if (employees <= 0) return;

	ServiceOffer offer;
	offer.name = "video";
	offer.type = "video";
	offer.unitPrice = kVideoPrice;
	offer.quality = kVideoQuality;
	offer.capacity = employees * kVideosPerWorkerPerDay;
	services.push_back(offer);
}
