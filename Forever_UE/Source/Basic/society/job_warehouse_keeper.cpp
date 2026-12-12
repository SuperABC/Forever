#include "job_warehouse_keeper.h"

#include "common/json.h"
#include "common/utility.h"

using namespace std;

namespace {
	// 向Core查occupant家/工位的房间地址(Get "citizen home"/"citizen workplace")，见job_warehouse_keeper.md。查询失败返回空字符串。
	string QueryAddress(RequestHandle* request, const string& occupantName, const char* type) {
		if (!request) return string();
		JsonValue params(DATA_OBJECT);
		params["name"] = occupantName;
		if (request->Get(type, params) != RequestStatus::Ok) return string();
		return request->GetResponse()["address"].AsString();
	}
}

int WarehouseKeeperJob::count = 0;

WarehouseKeeperJob::WarehouseKeeperJob() : id(count++) {
}

const char* WarehouseKeeperJob::GetName() {
	name = "WarehouseKeeperJob" + to_string(id);
	return name.data();
}

void WarehouseKeeperJob::DailyPlan(const Time& currentTime, RequestHandle*) {
	plans.clear();
	// 9点出门、18点回家，各在前后半小时内随机(2026-12-12)，和脚本职业一样每天重新随机。
	plans["leave_home"] = Time(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay(), 8, 30);
	plans["leave_home"].AddMinutes(GetRandom(61));
	plans["leave_work"] = Time(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay(), 17, 30);
	plans["leave_work"].AddMinutes(GetRandom(61));
}

void WarehouseKeeperJob::ExecNode(const string& node, RequestHandle* request) {
	for (Change* change : changes) delete change;
	changes.clear();

	if (node == "leave_home") {
		string workplaceAddress = QueryAddress(request, occupantName, "citizen workplace");
		if (workplaceAddress.empty()) return; // 查询失败，这次调度作废，不产出任何Change
		changes.push_back(new NPCNavigateChange(occupantName, workplaceAddress));
	}
	else if (node == "leave_work") {
		string homeAddress = QueryAddress(request, occupantName, "citizen home");
		if (homeAddress.empty()) return;
		changes.push_back(new NPCNavigateChange(occupantName, homeAddress));
	}
}
