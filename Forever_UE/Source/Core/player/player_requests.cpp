// 玩家域请求：游戏时钟、音乐音轨、全局设置、短信、截屏，见request_implement.md。
#include "common/request_implement.h"

#include "common/utility.h"
#include "player/player.h"

#include <variant>


using namespace std;

namespace {
	// GET game time -> {date "YYYY-MM-DD", time "HH:mm"}
	RequestStatus GetGameTime(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		REQUIRE_DOMAIN(context.player->GetTime(), "game time", response);
		response["date"] = context.player->GetTime()->Format("YYYY-MM-DD");
		response["time"] = context.player->GetTime()->Format("HH:mm");
		return RequestStatus::Ok;
	}

	// ---- 音乐音轨(Core/player/music.md，和music change同一套) ----

	// GET music track {track} -> {asset, state(loading/playing/paused/ended/error), position, duration, loop}：UE回写的实际状态。
	RequestStatus GetMusicTrack(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string name = params["track"].AsString();
		const MusicTracks::Track* track = context.player->GetMusic().Find(name);
		if (!track) return Fail(response, RequestStatus::NotFound, "no track named \"" + name + "\"");
		response["asset"] = track->asset;
		response["state"] = MusicTracks::StatusName(track->status, track->paused);
		response["position"] = track->position;
		response["duration"] = track->duration;
		response["loop"] = track->loop;
		return RequestStatus::Ok;
	}

	// POST music track {track, op(play|pause|resume|stop|seek), asset?, loop?, position?}
	RequestStatus PostMusicTrack(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		MusicTracks& music = context.player->GetMusic();
		const string op = params["op"].AsString();
		const string track = params["track"].AsString();
		if (op != "play" && !music.Find(track)) return Fail(response, RequestStatus::NotFound, "no track named \"" + track + "\"");
		const string error = music.Apply(op, track, params["asset"].AsString(),
			params["loop"].IsBool() && params["loop"].AsBool(), params["position"].IsNumeric() ? params["position"].AsDouble() : 0.0);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		return RequestStatus::Ok;
	}

	// ---- 全局设置字典(Core/player/settings.md) ----

	// GET global setting {key} -> {value}(保留类型)
	RequestStatus GetGlobalSetting(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string key = params["key"].AsString();
		const ValueType* value = context.player->GetSettings().Find(key);
		if (!value) return Fail(response, RequestStatus::NotFound, "no global setting \"" + key + "\"");
		if (const int* i = get_if<int>(value)) response["value"] = *i;
		else if (const double* d = get_if<double>(value)) response["value"] = *d;
		else if (const bool* b = get_if<bool>(value)) response["value"] = *b;
		else response["value"] = get<string>(*value);
		return RequestStatus::Ok;
	}

	// POST global setting {key, value(JSON标量)}：Core认的键值不合法时400。
	RequestStatus PostGlobalSetting(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string key = params["key"].AsString();
		ValueType value;
		if (!GlobalSettings::FromJson(params["value"], value)) {
			return Fail(response, RequestStatus::BadRequest, "value of setting \"" + key + "\" must be a bool, number or string");
		}
		const string error = context.player->GetSettings().Set(key, value);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		return RequestStatus::Ok;
	}

	// ---- 短信(Core/player/sms.md)：owner一律是当前操控的市民 ----

	JsonValue MessageJson(const SmsMessage& message, const string& owner) {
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
			message.time.GetHour() * 60 + message.time.GetMinute() : 0.0; // 分钟数，app算相邻两条的间隔
		JsonValue options(DATA_ARRAY);
		for (const string& option : message.options) options.append(JsonValue(option));
		item["options"] = options;
		return item;
	}

	// 有操控的市民才能看会话/回复，没有返回503。
	#define REQUIRE_OWNER(owner, response) \
		do { if ((owner).empty()) return Fail((response), RequestStatus::Unavailable, "no controlled citizen"); } while (0)

	// GET sms changes -> {changes, owner}：变更计数，app每帧比较它决定要不要重新取数据。
	RequestStatus GetSmsChanges(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		response["changes"] = static_cast<long long>(context.player->GetSms().ChangeCount());
		response["owner"] = context.player->GetControlledName();
		return RequestStatus::Ok;
	}

	// GET sms unread -> {count}：桌面角标用，没有操控的市民时是0。
	RequestStatus GetSmsUnread(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		response["count"] = context.player->GetSms().Unread(context.player->GetControlledName());
		return RequestStatus::Ok;
	}

	// GET sms threads -> {owner, threads[{with, unread, pending, last}]}，最新在前。
	RequestStatus GetSmsThreads(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		JsonValue threads(DATA_ARRAY);
		for (const SmsStore::Thread& thread : context.player->GetSms().Threads(owner)) {
			JsonValue item(DATA_OBJECT);
			item["with"] = thread.other;
			item["unread"] = thread.unread;
			item["pending"] = thread.pending;
			item["last"] = MessageJson(*thread.last, owner);
			threads.append(item);
		}
		response["owner"] = owner;
		response["threads"] = threads;
		return RequestStatus::Ok;
	}

	// GET sms messages {with} -> {owner, messages[]}：和某人的全部短信，从旧到新。
	RequestStatus GetSmsMessages(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		JsonValue messages(DATA_ARRAY);
		for (const SmsMessage* message : context.player->GetSms().Conversation(owner, params["with"].AsString())) {
			messages.append(MessageJson(*message, owner));
		}
		response["owner"] = owner;
		response["messages"] = messages;
		return RequestStatus::Ok;
	}

	// POST sms read {with} -> {count}：把对方发来的标成已读。
	RequestStatus PostSmsRead(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		response["count"] = context.player->GetSms().MarkRead(owner, params["with"].AsString());
		return RequestStatus::Ok;
	}

	// POST sms reply {id, option} -> {id(新回复的id)}：没有这条404，回复过409，不是发给自己/没有选项/下标越界400。
	RequestStatus PostSmsReply(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.player, "player", response);
		REQUIRE_DOMAIN(context.player->GetTime(), "game time", response);
		const string& owner = context.player->GetControlledName();
		REQUIRE_OWNER(owner, response);
		SmsStore& sms = context.player->GetSms();
		const int id = params["id"].AsInt();
		const SmsMessage* original = sms.Find(id);
		if (!original) return Fail(response, RequestStatus::NotFound, "no sms with id " + to_string(id));
		if (original->reply >= 0) return Fail(response, RequestStatus::Conflict, "sms " + to_string(id) + " was already replied");
		int64_t replyId = -1;
		const string error = sms.Reply(id, params["option"].AsInt(), owner, *context.player->GetTime(), &replyId);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		response["id"] = static_cast<int>(replyId);
		return RequestStatus::Ok;
	}

	// ---- 截屏 ----

	// POST screen capture {name(文件名前缀)} -> {path}：UE层注入的截屏回调(RequestImplement::SetScreenshotHandler)，没注入503。
	RequestStatus PostScreenCapture(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		if (!context.screenshot) return Fail(response, RequestStatus::Unavailable, "screen capture is not supported here");
		const string path = context.screenshot(params["name"].AsString());
		if (path.empty()) return Fail(response, RequestStatus::Unavailable, "screen capture failed");
		response["path"] = path;
		return RequestStatus::Ok;
	}
}

void RegisterPlayerRequests(RequestRoutes& routes) {
	routes.Get("game time", &GetGameTime);
	routes.Get("music track", &GetMusicTrack);
	routes.Post("music track", &PostMusicTrack);
	routes.Get("global setting", &GetGlobalSetting);
	routes.Post("global setting", &PostGlobalSetting);
	routes.Get("sms changes", &GetSmsChanges);
	routes.Get("sms unread", &GetSmsUnread);
	routes.Get("sms threads", &GetSmsThreads);
	routes.Get("sms messages", &GetSmsMessages);
	routes.Post("sms read", &PostSmsRead);
	routes.Post("sms reply", &PostSmsReply);
	routes.Post("screen capture", &PostScreenCapture);
}
