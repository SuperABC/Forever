#include "organization_market.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>

using namespace std;

int MarketOrganization::count = 0;

MarketOrganization::MarketOrganization() : id(count++) {
	milestoneNames = { "organization_market" };

	initialFunds = 20000000;         // 20万元
	shareholders = vector<float>(10, 0.1f); // 10个股东各占10%
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	wage = 10000;                    // 每个员工每日100元
}

const char* MarketOrganization::GetName() {
	name = "MarketOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& MarketOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_market", { 1, 1 } } };
	return requirements;
}

void MarketOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string&, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按房间容纳量满编定员：超市大厅配收银员，后排仓库配仓库管理员。
	if (componentType != "component_market") return;
	if (roomType == "room_market") {
		for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_market_saler" });
	}
	else if (roomType == "room_warehouse") {
		for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_warehouse_keeper" });
	}
}

void MarketOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 收银员跟着利润扩缩（每个房间满编到2倍之间，裁到一半为止）。
	int salers = PlannedCount(vacancies, "job_market_saler");
	int delta = HeadcountDelta(state, salers, wage);
	if (delta != 0) AdjustPlan(vacancies, state, "job_market_saler", delta, 50, 200);
	// 仓库管理员单独处理：平时保持满编，吃紧的月份缩到一半。
	if (Distress(state)) AdjustPlan(vacancies, state, "job_warehouse_keeper", -1000, 50, 100);
	else AdjustPlan(vacancies, state, "job_warehouse_keeper", 1000, 50, 100);
}

void MarketOrganization::CollectServices(Container* script, const vector<string>& stockTypes, RequestHandle* request) {
	services.clear();
	if (!script || !request) return;

	for (const string& type : stockTypes) {
		const ValueType* value = script->FindValue("stock." + type);
		if (!value || ToInt(*value) <= 0) continue;

		JsonValue params(DATA_OBJECT);
		params["type"] = type;
		if (request->Get("product info", params) != RequestStatus::Ok) continue;
		const JsonValue& info = request->GetResponse();

		// 服务类型为空的货物(小麦/牛肉)不开放给市民直接购买。
		string serviceType = info["service_type"].AsString();
		if (serviceType.empty()) continue;

		ServiceOffer offer;
		offer.name = type; // 服务名只给自己看：直接用货物类型，ApplyServiceUsage时据此扣库存
		offer.type = serviceType;
		offer.unitPrice = static_cast<int64_t>(info["retail_price"].AsDouble()); // 超市单价固定为零售价，不参与市场调控
		offer.quality = static_cast<float>(info["service_quality"].AsDouble());
		offer.capacity = ToInt(*value); // 能卖的份数就是库存
		services.push_back(offer);
	}
}

void MarketOrganization::ApplyServiceUsage(const string& name, int count, Container* script) {
	if (!script || count <= 0) return;

	const ValueType* value = script->FindValue("stock." + name);
	if (!value) return;
	script->SetValue("stock." + name, ValueType(max(0, ToInt(*value) - count)));
}
