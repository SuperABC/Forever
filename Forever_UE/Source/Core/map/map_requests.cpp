// 地图类请求，见request_implement.md。
#include "common/request_implement.h"

#include "common/utility.h"
#include "map/map.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/room.h"

#include <algorithm>
#include <vector>


using namespace std;

namespace {
	// GET zone list {type} -> {addresses}：这个mod类型的全部园区地址(可能为空，顺序不保证)。
	RequestStatus GetZoneList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, zone] : context.map->GetZones()) {
			if (zone && zone->GetType() == type) addresses.append(JsonValue(zone->GetAddress()));
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET building list {type} -> {addresses}
	RequestStatus GetBuildingList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (building && building->GetType() == type) addresses.append(JsonValue(building->GetAddress()));
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET room list {type} -> {addresses}
	RequestStatus GetRoomList(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (room && room->GetType() == type) addresses.append(JsonValue(room->GetAddress()));
			}
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}

	// GET random room {type} -> {address}：从这个类型的房间里随机挑一间。先按地址排序再用当前随机流抽(底层容器无序，
	// 不排序同种子结果就不可复现)。党派mod选会议室用，见polit/polit.md。
	RequestStatus GetRandomRoom(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.map, "map", response);
		const string type = params["type"].AsString();
		vector<string> addresses;
		for (const auto& [name, building] : context.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (room && room->GetType() == type) addresses.push_back(room->GetAddress());
			}
		}
		if (addresses.empty()) return Fail(response, RequestStatus::NotFound, "no room of type: " + type);
		sort(addresses.begin(), addresses.end());
		response["address"] = addresses[static_cast<size_t>(GetRandom(static_cast<int>(addresses.size())))];
		return RequestStatus::Ok;
	}
}

void RegisterMapRequests(RequestRoutes& routes) {
	routes.Get("zone list", &GetZoneList);
	routes.Get("building list", &GetBuildingList);
	routes.Get("room list", &GetRoomList);
	routes.Get("random room", &GetRandomRoom);
}
