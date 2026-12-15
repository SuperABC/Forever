#include "organization_stall.h"

#include "organization_common.h"

#include "common/json.h"

#include <algorithm>
#include <cstdlib>

using namespace std;

int StallOrganization::count = 0;

StallOrganization::StallOrganization() : id(count++) {
	milestoneNames = { "organization_stall" };

	// 小本经营(2026-12-09用户定)：一个摊位一个组织、一个股东独资。
	initialFunds = 2000000;          // 2万元
	shareholders = { 1.f };          // 1个股东占100%
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	wage = 12000;                    // 每个员工每日120元(2026-12-12用户定)
}

const char* StallOrganization::GetName() {
	name = "StallOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& StallOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_stall", { 1, 1 } } };
	return requirements;
}

void StallOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 按tag分到的摊位(stall tag)，或者按id分的room_stall：按房间容纳量满编摊主(room_stall容纳量1，即每个摊位一个摊主)。
	if (componentType != "component_stall" || (roomTag != "stall" && roomType != "room_stall")) return;
	for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_stall_keeper" });
}

void StallOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	issueShares = DistressIssue(state);
	// 摊主固定1个(2026-12-09用户定)：不按利润扩招也不裁员，vacancies保持DesignJobsForRoom排的样子。
}

void StallOrganization::CollectServices(Container* script, const vector<string>& stockTypes, RequestHandle* request) {
	services.clear();
	if (!script || !request) return;

	for (const string& type : stockTypes) {
		const ValueType* value = script->FindValue("stock." + type);
		if (!value || ToInt(*value) <= 0) continue;

		JsonValue params(DATA_OBJECT);
		params["type"] = type;
		if (request->Get("product info", params) != RequestStatus::Ok) continue;
		const JsonValue& info = request->GetResponse();

		// 只开放food服务(汉堡)；小麦/牛肉等服务类型为空的货物不卖。
		string serviceType = info["service_type"].AsString();
		if (serviceType != "food") continue;

		ServiceOffer offer;
		offer.name = type; // 服务名只给自己看：直接用货物类型，ApplyServiceUsage时据此扣库存
		offer.type = serviceType;
		offer.unitPrice = static_cast<int64_t>(info["retail_price"].AsDouble() * 1.2); // 摊位按零售价1.2倍卖，比餐厅(1.6倍)便宜、比超市(零售价)贵
		offer.quality = static_cast<float>(info["service_quality"].AsDouble()) + 0.1f; // 商品自身的质量+0.1(现炒现卖比超市高一档；汉堡0.1 -> 0.2)
		offer.capacity = ToInt(*value); // 能卖的份数就是库存
		services.push_back(offer);
	}
}

void StallOrganization::ApplyServiceUsage(const string& name, int count, Container* script) {
	if (!script || count <= 0) return;

	const ValueType* value = script->FindValue("stock." + name);
	if (!value) return;
	script->SetValue("stock." + name, ValueType(max(0, ToInt(*value) - count)));
}
