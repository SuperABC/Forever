#include "common/implement.h"

#include "common/random.h"
#include "common/utility.h"

#include "common/config.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "player/player.h"
#include "society/job.h"
#include "map/room.h"
#include "map/map.h"
#include "map/zone.h"
#include "map/building.h"
#include "industry/industry.h"
#include "industry/product.h"

#include <algorithm>
#include <vector>


using namespace std;

PostImplement::PostImplement(Map* map, Populace* populace, Society* society, Story* story,
	Industry* industry, Traffic* traffic, Player* player) :
	map(map), populace(populace), society(society), story(story),
	industry(industry), traffic(traffic), player(player), result() {

}

void PostImplement::Post(const JsonValue& request) {
	CORE_RANDOM_SCOPE("core.story");
	result = JsonValue(DATA_OBJECT);

	if (request.IsObject() && request["post"].AsString() == "random citizen") {
		if (!populace) {
			result["result"] = "fail";
			result["msg"] = "no citizen available.";
			return;
		}

		// 只挑有家的：无Room的citizen会让UE层算不出世界坐标、玩家无报错地卡在飞行相机上，见implement.md
		vector<Citizen*> housed;
		for (Citizen* citizen : populace->GetCitizens()) {
			if (citizen && citizen->GetRoom()) housed.push_back(citizen);
		}
		if (housed.empty()) {
			result["result"] = "fail";
			result["msg"] = "no housed citizen available.";
			return;
		}

		Citizen* citizen = housed[GetRandom(static_cast<int>(housed.size()))];
		result["result"] = "success";
		result["name"] = citizen->GetName();
		return;
	}

	if (request.IsObject() && request["post"].AsString() == "product info") {
		Product* product = industry ? industry->FindProduct(request["type"].AsString()) : nullptr;
		if (!product) {
			result["result"] = "fail";
			result["msg"] = "product not found: " + request["type"].AsString();
			return;
		}

		result["result"] = "success";
		result["retail price"] = static_cast<long long>(product->GetRetailPrice());
		result["import price"] = static_cast<long long>(product->GetImportPrice());
		result["export price"] = static_cast<long long>(product->GetExportPrice());
		result["service type"] = product->GetServiceType();
		result["service quality"] = static_cast<double>(product->GetServiceQuality());
		return;
	}

	if (request.IsObject() && request["post"].AsString() == "game time") {
		if (!player || !player->GetTime()) {
			result["result"] = "fail";
			result["msg"] = "no game time available.";
			return;
		}

		result["result"] = "success";
		result["date"] = player->GetTime()->Format("YYYY-MM-DD");
		result["time"] = player->GetTime()->Format("HH:mm");
		return;
	}

	// 两个post类型共用按姓名查citizen的逻辑
	if (request.IsObject() && (request["post"].AsString() == "citizen home address" ||
		request["post"].AsString() == "citizen workplace address")) {
		bool wantHome = request["post"].AsString() == "citizen home address";
		string name = request["name"].AsString();

		if (!populace) {
			result["result"] = "fail";
			result["msg"] = "no populace available.";
			return;
		}

		Citizen* citizen = nullptr;
		for (Citizen* candidate : populace->GetCitizens()) {
			if (candidate && candidate->GetName() == name) {
				citizen = candidate;
				break;
			}
		}
		if (!citizen) {
			result["result"] = "fail";
			result["msg"] = "citizen not found: " + name;
			return;
		}

		Room* room = wantHome ? citizen->GetRoom()
			: (citizen->GetJob() ? citizen->GetJob()->GetPosition() : nullptr);
		if (!room) {
			result["result"] = "fail";
			result["msg"] = wantHome ? "citizen has no home room." : "citizen has no job/workplace room.";
			return;
		}

		result["result"] = "success";
		result["address"] = room->GetAddress();
		return;
	}

	if (request.IsObject() && (request["post"].AsString() == "list zones" ||
		request["post"].AsString() == "list buildings" || request["post"].AsString() == "list rooms")) {
		string kind = request["post"].AsString();
		string type = request["type"].AsString();

		if (!map) {
			result["result"] = "fail";
			result["msg"] = "no map available.";
			return;
		}

		JsonValue addresses(DATA_ARRAY);
		if (kind == "list zones") {
			for (const auto& [name, zone] : map->GetZones()) {
				if (zone && zone->GetType() == type) addresses.append(JsonValue(zone->GetAddress()));
			}
		} else if (kind == "list buildings") {
			for (const auto& [name, building] : map->GetBuildings()) {
				if (building && building->GetType() == type) addresses.append(JsonValue(building->GetAddress()));
			}
		} else {
			for (const auto& [name, building] : map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (room && room->GetType() == type) addresses.append(JsonValue(room->GetAddress()));
				}
			}
		}
		result["result"] = "success";
		result["addresses"] = addresses;
		return;
	}

	// "random room"：从指定type的房间里随机挑一间，返回它的地址。先按地址排序再用当前随机流抽(底层容器无序，
	// 不排序同种子结果就不可复现)。党派mod选会议室用，见polit/polit.md。
	if (request.IsObject() && request["post"].AsString() == "random room") {
		string type = request["type"].AsString();
		if (!map) {
			result["result"] = "fail";
			result["msg"] = "no map available.";
			return;
		}
		vector<string> addresses;
		for (const auto& [name, building] : map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (room && room->GetType() == type) addresses.push_back(room->GetAddress());
			}
		}
		if (addresses.empty()) {
			result["result"] = "fail";
			result["msg"] = "no room of type: " + type;
			return;
		}
		sort(addresses.begin(), addresses.end());
		result["result"] = "success";
		result["address"] = addresses[static_cast<size_t>(GetRandom(static_cast<int>(addresses.size())))];
		return;
	}

	if (request.IsObject() && request["post"].AsString() == "resource path") {
		string path = Config::GetResourceFilePath(request["name"].AsString());
		if (path.empty()) {
			result["result"] = "fail";
			result["msg"] = "resource not found: " + request["name"].AsString();
			return;
		}

		result["result"] = "success";
		result["path"] = path;
		return;
	}

	// 资源文件列表：每个resource_paths根目录下的<folder>(不递归)里扩展名匹配的文件，现场扫磁盘，UTF-8文件名排好序；
	// 扫到的顺手登记进文件名索引(GetResourceFilePath能查到)。extensions省略=不限，见Core/common/config.md。
	if (request.IsObject() && request["post"].AsString() == "list resource files") {
		vector<string> extensions;
		if (request["extensions"].IsArray()) {
			for (unsigned int i = 0; i < request["extensions"].size(); i++) extensions.push_back(request["extensions"][i].AsString());
		}
		JsonValue files(DATA_ARRAY);
		for (const string& name : Config::ListResourceFiles(request["folder"].AsString(), extensions)) files.append(JsonValue(name));
		result["result"] = "success";
		result["files"] = files;
		return;
	}

	// 音乐音轨：{"post":"music","track","op":"play|pause|resume|stop|seek","asset","loop","position"}，
	// 和music change同一套(Core/player/music.md)；{"post":"music status","track"}取UE回写的状态。
	if (request.IsObject() && request["post"].AsString() == "music") {
		if (!player) {
			result["result"] = "fail";
			result["msg"] = "no player available.";
			return;
		}
		const string error = player->GetMusic().Apply(request["op"].AsString(), request["track"].AsString(), request["asset"].AsString(),
			request["loop"].IsBool() && request["loop"].AsBool(), request["position"].IsNumeric() ? request["position"].AsDouble() : 0.0);
		result["result"] = error.empty() ? "success" : "fail";
		if (!error.empty()) result["msg"] = error;
		return;
	}
	if (request.IsObject() && request["post"].AsString() == "music status") {
		const MusicTracks::Track* track = player ? player->GetMusic().Find(request["track"].AsString()) : nullptr;
		if (!track) {
			result["result"] = "fail";
			result["msg"] = "no track named \"" + request["track"].AsString() + "\"";
			return;
		}
		result["result"] = "success";
		result["asset"] = track->asset;
		result["state"] = MusicTracks::StatusName(track->status, track->paused);
		result["position"] = track->position;
		result["duration"] = track->duration;
		result["loop"] = track->loop;
		return;
	}

	// 短信(手机短信app用，见Core/player/sms.md)：owner一律是当前操控的市民player->GetControlledName()。
	{
		const string post = request.IsObject() ? request["post"].AsString() : string();
		if (post == "sms threads" || post == "sms thread" || post == "sms read" || post == "sms reply" ||
			post == "sms unread" || post == "sms changes") {
			if (!player) {
				result["result"] = "fail";
				result["msg"] = "no player available.";
				return;
			}
			SmsStore& sms = player->GetSms();
			const string& owner = player->GetControlledName();
			auto messageJson = [&](const SmsMessage& message) {
				JsonValue item(DATA_OBJECT);
				item["id"] = static_cast<int>(message.id);
				item["from"] = message.from;
				item["to"] = message.to;
				item["content"] = message.content;
				item["label"] = message.label;
				item["mine"] = message.from == owner;
				item["read"] = message.read;
				item["reply"] = message.reply;
				item["reply_to"] = static_cast<int>(message.replyTo);
				item["date"] = message.time.Format("YYYY-MM-DD");
				item["time"] = message.time.Format("HH:mm");
				item["stamp"] = message.time.IsValid() ? static_cast<double>(Time::DaysBetween(Time(2000), message.time)) * 1440.0 +
					message.time.GetHour() * 60 + message.time.GetMinute() : 0.0;
				JsonValue options(DATA_ARRAY);
				for (const string& option : message.options) options.append(JsonValue(option));
				item["options"] = options;
				return item;
			};

			if (post == "sms changes") {
				result["result"] = "success";
				result["changes"] = static_cast<long long>(sms.ChangeCount());
				result["owner"] = owner;
				return;
			}
			if (post == "sms unread") {
				result["result"] = "success";
				result["count"] = sms.Unread(owner);
				return;
			}
			if (owner.empty()) {
				result["result"] = "fail";
				result["msg"] = "no controlled citizen.";
				return;
			}
			if (post == "sms threads") {
				JsonValue threads(DATA_ARRAY);
				for (const SmsStore::Thread& thread : sms.Threads(owner)) {
					JsonValue item(DATA_OBJECT);
					item["with"] = thread.other;
					item["unread"] = thread.unread;
					item["pending"] = thread.pending;
					item["last"] = messageJson(*thread.last);
					threads.append(item);
				}
				result["result"] = "success";
				result["owner"] = owner;
				result["threads"] = threads;
				return;
			}
			if (post == "sms thread") {
				JsonValue messages(DATA_ARRAY);
				for (const SmsMessage* message : sms.Conversation(owner, request["with"].AsString())) messages.append(messageJson(*message));
				result["result"] = "success";
				result["owner"] = owner;
				result["messages"] = messages;
				return;
			}
			if (post == "sms read") {
				result["result"] = "success";
				result["count"] = sms.MarkRead(owner, request["with"].AsString());
				return;
			}
			// sms reply
			if (!player->GetTime()) {
				result["result"] = "fail";
				result["msg"] = "no game time available.";
				return;
			}
			int64_t replyId = -1;
			const string error = sms.Reply(request["id"].AsInt(), request["option"].AsInt(), owner, *player->GetTime(), &replyId);
			result["result"] = error.empty() ? "success" : "fail";
			if (error.empty()) result["id"] = static_cast<int>(replyId);
			else result["msg"] = error;
			return;
		}
	}

	if (request.IsObject() && request["post"].AsString() == "screenshot") {
		if (!screenshotHandler) {
			result["result"] = "fail";
			result["msg"] = "screenshot not supported.";
			return;
		}

		string path = screenshotHandler(request["name"].AsString());
		if (path.empty()) {
			result["result"] = "fail";
			result["msg"] = "screenshot failed.";
			return;
		}

		result["result"] = "success";
		result["path"] = path;
		return;
	}

	result["result"] = "fail";
	result["msg"] = "post not found.";
}

const JsonValue& PostImplement::GetResult() const {
	return result;
}
