#include "common/implement.h"

#include "common/random.h"
#include "common/error.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>
#include <vector>


using namespace std;

namespace {
	using RouteTable = unordered_map<string_view, RequestHandler>;

	struct Routes : RequestRoutes {
		RouteTable gets;
		RouteTable posts;

		void Add(RouteTable& table, const char* method, const char* type, RequestHandler handler) {
			if (!type || !handler) THROW_EXCEPTION(DataException, string("Request route with empty type or handler (") + method + ").\n");
			if (!table.emplace(string_view(type), handler).second) {
				THROW_EXCEPTION(DataException, string("Request route registered twice: ") + method + " \"" + type + "\".\n");
			}
		}
		virtual void Get(const char* type, RequestHandler handler) override { Add(gets, "GET", type, handler); }
		virtual void Post(const char* type, RequestHandler handler) override { Add(posts, "POST", type, handler); }
	};

	// 进程内只建一次(函数内static，C++11起线程安全)，所有RequestImplement共用。
	const Routes& GetRoutes() {
		static const Routes routes = [] {
			Routes built;
			RegisterConfigRequests(built);
			RegisterMapRequests(built);
			RegisterPopulaceRequests(built);
			RegisterSocietyRequests(built);
			RegisterIndustryRequests(built);
			RegisterPlayerRequests(built);
			return built;
		}();
		return routes;
	}

	vector<string> SortedTypes(const RouteTable& table) {
		vector<string> types;
		for (const auto& [type, handler] : table) types.emplace_back(type);
		sort(types.begin(), types.end());
		return types;
	}
}

RequestStatus Fail(JsonValue& response, RequestStatus status, const string& error) {
	response = JsonValue(DATA_OBJECT);
	response["error"] = error;
	return status;
}

RequestImplement::RequestImplement(Map* map, Populace* populace, Society* society, Story* story,
	Industry* industry, Traffic* traffic, Player* player) :
	response(DATA_OBJECT) {
	context.map = map;
	context.populace = populace;
	context.society = society;
	context.story = story;
	context.industry = industry;
	context.traffic = traffic;
	context.player = player;
}

RequestStatus RequestImplement::Get(const char* type, const JsonValue& params) {
	return Dispatch(false, type, params);
}

RequestStatus RequestImplement::Post(const char* type, const JsonValue& params) {
	return Dispatch(true, type, params);
}

RequestStatus RequestImplement::Dispatch(bool isPost, const char* type, const JsonValue& params) {
	CORE_RANDOM_SCOPE("core.story");
	response = JsonValue(DATA_OBJECT);
	const string_view key(type ? type : "");
	const Routes& routes = GetRoutes();
	const RouteTable& table = isPost ? routes.posts : routes.gets;
	auto it = table.find(key);
	if (it != table.end()) return it->second(context, params, response);
	const RouteTable& other = isPost ? routes.gets : routes.posts;
	if (other.find(key) != other.end()) {
		return Fail(response, RequestStatus::MethodNotAllowed,
			string("request type \"") + string(key) + "\" does not support " + (isPost ? "Post" : "Get"));
	}
	return Fail(response, RequestStatus::NotFound, string("unknown request type: ") + string(key));
}

vector<string> RequestImplement::GetTypes() {
	return SortedTypes(GetRoutes().gets);
}

vector<string> RequestImplement::PostTypes() {
	return SortedTypes(GetRoutes().posts);
}
