#include "organization_storage.h"

#include "organization_common.h"

using namespace std;

int StorageOrganization::count = 0;

StorageOrganization::StorageOrganization() : id(count++) {
	// 仓储公司(2026-12-08)：经营固体仓库建筑里的库房。目前只有支出(工资、房租)，没有专门的收入：
	// 货物进出库时Society按批发价自动付款/收款，同价买进卖出不赚钱。仓储费之类的收入见TODO.md。
	initialFunds = 20000000;                // 20万元
	shareholders = vector<float>(10, 0.1f); // 10个股东各占10%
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
	// 没有收入，亏损时照通用规则增发股票补钱；仓管员固定每间1人，不随利润扩缩。
	issueShares = DistressIssue(state);
}
