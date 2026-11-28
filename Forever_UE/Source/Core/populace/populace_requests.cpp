// 人口类请求，见request_implement.md。
#include "common/request_implement.h"

#include "common/utility.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "society/job.h"
#include "map/room.h"

#include <vector>


using namespace std;

namespace {
	// GET random citizen -> {name}：只挑有家的(没有房间的市民UE层算不出世界坐标，玩家会无报错地卡在飞行相机上)。
	RequestStatus GetRandomCitizen(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.populace, "populace", response);
		vector<Citizen*> housed;
		for (Citizen* citizen : context.populace->GetCitizens()) {
			if (citizen && citizen->GetRoom()) housed.push_back(citizen);
		}
		if (housed.empty()) return Fail(response, RequestStatus::NotFound, "no housed citizen available");
		response["name"] = housed[GetRandom(static_cast<int>(housed.size()))]->GetName();
		return RequestStatus::Ok;
	}

	// citizen home / citizen workplace共用：按姓名找市民，再取家或工位所在房间的地址。
	RequestStatus GetCitizenRoom(const RequestContext& context, const JsonValue& params, JsonValue& response, bool home) {
		REQUIRE_DOMAIN(context.populace, "populace", response);
		const string name = params["name"].AsString();
		if (name.empty()) return Fail(response, RequestStatus::BadRequest, "name is required");
		Citizen* citizen = context.populace->FindCitizenByName(name);
		if (!citizen) return Fail(response, RequestStatus::NotFound, "citizen not found: " + name);
		Room* room = home ? citizen->GetRoom() : (citizen->GetJob() ? citizen->GetJob()->GetPosition() : nullptr);
		if (!room) return Fail(response, RequestStatus::NotFound, home ? "citizen has no home room" : "citizen has no workplace room");
		response["address"] = room->GetAddress();
		return RequestStatus::Ok;
	}

	// GET citizen home {name} -> {address}
	RequestStatus GetCitizenHome(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		return GetCitizenRoom(context, params, response, true);
	}

	// GET citizen workplace {name} -> {address}
	RequestStatus GetCitizenWorkplace(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		return GetCitizenRoom(context, params, response, false);
	}
}

void RegisterPopulaceRequests(RequestRoutes& routes) {
	routes.Get("random citizen", &GetRandomCitizen);
	routes.Get("citizen home", &GetCitizenHome);
	routes.Get("citizen workplace", &GetCitizenWorkplace);
}
