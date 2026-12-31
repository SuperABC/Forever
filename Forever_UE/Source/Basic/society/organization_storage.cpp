#include "organization_storage.h"

#include "organization_common.h"

using namespace std;

int StorageOrganization::count = 0;

StorageOrganization::StorageOrganization() : id(count++) {
	// 仓储公司(2026-12-08)：经营固体仓库建筑里的库房。收入是进出库差价(2026-12-15)：工厂卖剩的货按出口价买进，
	// 工厂不够时按批发价卖出，由Settlement::SettleGoods自动结算。要先垫钱囤货，所以启动资金比别的组织多。
	initialFunds = 30000000;                      // 30万元
	shareholders = vector<float>(15, 1.f / 15.f); // 15个股东均分，每人2万元
	dividendPayoutRatio = 0.5f;             // 税后利润分一半，其余留在企业账户
	wage = 10000;                           // 每个员工每日100元
	// 开局分配3~6辆货车(organization_trucks.script)。有了Script也会被Economy当成卖家，但这个组织不提供服务，不卖任何东西。
	milestoneNames = { "organization_trucks" };
}

const char* StorageOrganization::GetName() {
	name = "StorageOrganization" + to_string(id);
	return name.data();
}

const unordered_map<string, pair<int, int>>& StorageOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_storage", { 1, 1 } } };
	return requirements;
}

void StorageOrganization::DesignJobsForRoom(const string& componentType, const string&,
	const string& roomType, const string& roomTag, const string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear(); // 必须由mod自己清空，见organization_mod.h
	// 每个库房固定1名仓管员(不按容纳量)。
	if (componentType != "component_storage") return;
	if (roomType == "room_storage_solid") vacancies.push_back({ roomName, "job_warehouse_keeper" });
}

void StorageOrganization::MonthlySettle(const OrganizationMonthlyState& state) {
	// 亏损时照通用规则增发股票补钱；仓管员固定每间1人，不随利润扩缩。
	issueShares = DistressIssue(state);
}
