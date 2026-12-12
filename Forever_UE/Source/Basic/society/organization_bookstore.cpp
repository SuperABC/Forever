#include "organization_bookstore.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>

using namespace std;

int BookstoreOrganization::count = 0;

BookstoreOrganization::BookstoreOrganization() : id(count++) {
	milestoneNames = { "organization_bookstore" };

	initialFunds = 10000000;              // 10万元
	shareholders = vector<float>(2, 0.5f); // 2个股东各占50%
	dividendPayoutRatio = 0.5f;            // 税后利润分一半，其余留在企业账户
	wage = 10000;                          // 每个员工每日100元
}

const char* BookstoreOrganization::GetName() {
	name = "BookstoreOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& BookstoreOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_bookstore", { 1, 1 } } };
	return requirements;
}

void BookstoreOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按房间容纳量满编定员：只认自己的组件里按shop tag抽到(或按id分到)的room_bookstore。
	if (componentType != "component_bookstore" || (roomTag != "shop" && roomType != "room_bookstore")) return;
	for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_bookseller" });
}

void BookstoreOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 书店店员跟着利润扩缩（每个房间满编到2倍之间，裁到一半为止），同商店。
	int workers = PlannedCount(vacancies, "job_bookseller");
	int delta = HeadcountDelta(state, workers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_bookseller", delta, 50, 200);
}

void BookstoreOrganization::CollectServices(Container* script, const vector<string>& stockTypes, RequestHandle* request) {
	services.clear();
	if (!script || !request) return;
	// 按库存卖(同超市)：只卖服务类型是book的货，单价=零售价，质量=商品自身的质量，能卖的份数就是库存。
	for (const string& type : stockTypes) {
		const ValueType* value = script->FindValue("stock." + type);
		if (!value || ToInt(*value) <= 0) continue;

		JsonValue params(DATA_OBJECT);
		params["type"] = type;
		if (request->Get("product info", params) != RequestStatus::Ok) continue;
		const JsonValue& info = request->GetResponse();
		if (info["service_type"].AsString() != "book") continue;

		ServiceOffer offer;
		offer.name = type; // 服务名只给自己看：直接用货物类型，ApplyServiceUsage时据此扣库存
		offer.type = "book";
		offer.unitPrice = static_cast<int64_t>(info["retail_price"].AsDouble());
		offer.quality = static_cast<float>(info["service_quality"].AsDouble());
		offer.capacity = ToInt(*value);
		services.push_back(offer);
	}
}

void BookstoreOrganization::ApplyServiceUsage(const string& name, int count, Container* script) {
	if (!script || count <= 0) return;
	const ValueType* value = script->FindValue("stock." + name);
	if (!value) return;
	script->SetValue("stock." + name, ValueType(max(0, ToInt(*value) - count)));
}
