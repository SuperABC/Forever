#include "host_core.h"

#include "player/puzzle.h"
#include "player/phone.h"
#include "common/registry.h"
#include "story/event.h"
#include "common/path.h"
#include "common/mod.h"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <unordered_map>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif


using namespace std;

namespace {
	// "music track"的假实现：只记状态不出声，进度不走(固定报时长180秒)，够看Music app的播放界面。
	struct FakeTrack { string asset; bool loop = false; bool paused = false; double position = 0.0; };
	map<string, FakeTrack>& FakeTracks() {
		static map<string, FakeTrack> tracks;
		return tracks;
	}

	// "sms *"的假实现：Core的SmsStore(sms.cpp只依赖Dependence)预置几条短信，owner固定是"李明"。
	const string& FakeSmsOwner() {
		static const string owner = "\xE6\x9D\x8E\xE6\x98\x8E"; // 李明
		return owner;
	}

	SmsStore& FakeSms() {
		static SmsStore store = [] {
			SmsStore s;
			const string me = FakeSmsOwner();
			const string wang = "\xE7\x8E\x8B\xE8\x8A\xB3", zhao = "\xE8\xB5\xB5\xE5\xBC\xBA"; // 王芳 赵强
			s.Send("10086", me, "\xE6\x82\xA8\xE6\x9C\xAC\xE6\x9C\x88\xE8\xAF\x9D\xE8\xB4\xB9\xE4\xBD\x99\xE9\xA2\x9D\xE4\xB8\x8D\xE8\xB6\xB3\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x8F\x8A\xE6\x97\xB6\xE5\x85\x85\xE5\x80\xBC\xE3\x80\x82", {}, "", "", Time(2026, 1, 1, 9, 5)); // 您本月话费余额不足，请及时充值。
			s.Send(zhao, me, "\xE6\x98\x8E\xE5\xA4\xA9\xE5\xBC\x80\xE4\xBC\x9A\xE5\x88\xAB\xE8\xBF\x9F\xE5\x88\xB0", {}, "", "", Time(2026, 1, 2, 10, 0)); // 明天开会别迟到
			s.Send(me, zhao, "\xE5\xA5\xBD\xE7\x9A\x84", {}, "", "", Time(2026, 1, 2, 10, 1)); // 好的
			s.Send(zhao, me, "\xE6\x88\x91\xE4\xB8\x8D\xE5\x86\x8D\xE6\x98\xAF\xE5\x85\xB1\xE5\x92\x8C\xE5\x85\x9A\xE7\x9A\x84\xE5\x85\x9A\xE9\xA6\x96\xE4\xBA\x86\xEF\xBC\x8C\xE4\xBB\xA5\xE5\x90\x8E\xE5\xA4\x9A\xE5\xA4\x9A\xE5\x85\xB3\xE7\x85\xA7\xE3\x80\x82\xE8\xBF\x99\xE6\x98\xAF\xE4\xB8\x80\xE6\x9D\xA1\xE5\xBE\x88\xE9\x95\xBF\xE7\x9A\x84\xE7\x9F\xAD\xE4\xBF\xA1\xEF\xBC\x8C\xE7\x94\xA8\xE6\x9D\xA5\xE7\x9C\x8B\xE6\x8A\x98\xE8\xA1\x8C\xE3\x80\x82", {}, "", "", Time(2026, 1, 2, 15, 0)); // 我不再是共和党的党首了，以后多多关照。这是一条很长的短信，用来看折行。
			s.Send(wang, me, "\xE6\x88\x91\xE5\xBD\x93\xE9\x80\x89\xE6\xB0\x91\xE4\xB8\xBB\xE5\x85\x9A\xE5\x85\x9A\xE9\xA6\x96\xE4\xBA\x86", { "\xE6\x81\xAD\xE5\x96\x9C", "\xE6\x97\xA0\xE6\x89\x80\xE8\xB0\x93" }, "leader", "", Time(2026, 1, 2, 15, 0)); // 我当选民主党党首了 恭喜/无所谓
			const string xinyuan = "\xE9\x91\xAB\xE6\xBA\x90\xE5\x9C\xB0\xE4\xBA\xA7"; // 鑫源地产
			s.Send(xinyuan, me, "\xE6\x9D\x8E\xE6\x98\x8E\xE6\x82\xA8\xE5\xA5\xBD\xEF\xBC\x8C\xE5\x9F\x8E\xE4\xB8\x9C\xE9\x82\xA3\xE5\x9D\x97\xE5\x9C\xB0\xE7\x9A\x84\xE5\xAE\xA1\xE6\x89\xB9\xE8\xBF\x98\xE8\xAF\xB7\xE5\xA4\x9A\xE5\xA4\x9A\xE5\x85\xB3\xE7\x85\xA7\xEF\xBC\x8C\xE4\xB8\x80\xE7\x82\xB9\xE5\xBF\x83\xE6\x84\x8F\xE4\xB8\x8D\xE6\x88\x90\xE6\x95\xAC\xE6\x84\x8F\xEF\xBC\x8C\xE5\xB7\xB2\xE7\xBB\x8F\xE6\x94\xBE\xE5\x9C\xA8\xE6\x82\xA8\xE8\xBD\xA6\xE9\x87\x8C\xE4\xBA\x86\xE3\x80\x82", { "\xE6\x94\xB6\xE4\xB8\x8B\xEF\xBC\x8C\xE5\xA5\xBD\xE8\xAF\xB4", "\xE8\xBF\x99\xE4\xBA\x8B\xE5\xBE\x97\xE6\x8C\x89\xE7\xA8\x8B\xE5\xBA\x8F\xE8\xB5\xB0\xEF\xBC\x8C\xE7\xA4\xBC\xE5\xB0\xB1\xE4\xB8\x8D\xE5\xBF\x85\xE4\xBA\x86", "\xE4\xBD\xA0\xE5\x85\x88\xE6\x8A\x8A\xE6\x9D\x90\xE6\x96\x99\xE4\xBA\xA4\xE5\x88\xB0\xE5\x8A\x9E\xE5\x85\xAC\xE5\xAE\xA4\xEF\xBC\x8C\xE6\x88\x91\xE7\x9C\x8B\xE8\xBF\x87\xE5\x86\x8D\xE8\xAF\xB4\xE3\x80\x82\xE4\xBB\xA5\xE5\x90\x8E\xE5\x88\xAB\xE5\x86\x8D\xE5\x8F\x91\xE8\xBF\x99\xE7\xA7\x8D\xE7\x9F\xAD\xE4\xBF\xA1\xE4\xBA\x86\xEF\xBC\x8C\xE8\xAE\xA9\xE4\xBA\xBA\xE7\x9C\x8B\xE5\x88\xB0\xE5\xBD\xB1\xE5\x93\x8D\xE5\xBE\x88\xE4\xB8\x8D\xE5\xA5\xBD\xEF\xBC\x8C\xE4\xBD\xA0\xE6\x98\x8E\xE7\x99\xBD\xE6\x88\x91\xE7\x9A\x84\xE6\x84\x8F\xE6\x80\x9D\xE5\x90\xA7", "\xE8\xAE\xA9\xE6\x88\x91\xE8\x80\x83\xE8\x99\x91\xE4\xB8\x80\xE4\xB8\x8B\xEF\xBC\x8C\xE8\xBF\x87\xE4\xB8\xA4\xE5\xA4\xA9\xE7\xBB\x99\xE4\xBD\xA0\xE7\xAD\x94\xE5\xA4\x8D\xEF\xBC\x8C\xE5\x85\xB7\xE4\xBD\x93\xE7\x9A\x84\xE6\x9D\xA1\xE4\xBB\xB6\xE5\x88\xB0\xE6\x97\xB6\xE5\x80\x99\xE5\xBD\x93\xE9\x9D\xA2\xE8\xB0\x88", "\xE6\x88\x91\xE5\xB7\xB2\xE7\xBB\x8F\xE6\x8A\x8A\xE8\xBF\x99\xE6\x9D\xA1\xE7\x9F\xAD\xE4\xBF\xA1\xE8\xBD\xAC\xE7\xBB\x99\xE7\xBA\xAA\xE5\xA7\x94\xE4\xBA\x86" }, "", "", Time(2026, 1, 1, 20, 0)); // 李明您好，城东那块地的审批还请多多关照，一点心意不成敬意，已经放在您车里了。 / 收下，好说 / 这事得按程序走，礼就不必了 / 你先把材料交到办公室，我看过再说。以后别再发这种短信了，让人看到影响很不好，你明白我的意思吧 / 让我考虑一下，过两天给你答复，具体的条件到时候当面谈 / 我已经把这条短信转给纪委了
			s.MarkRead(me, "10086");
			s.ConsumeDeliveries();
			return s;
		}();
		return store;
	}

	RequestStatus Fail(JsonValue& response, RequestStatus status, const string& error) {
		response = JsonValue(DATA_OBJECT);
		response["error"] = error;
		return status;
	}

	// GET resource path {name} -> {path}：在ResourceRoot下递归按文件名找。
	RequestStatus GetResourcePath(const JsonValue& params, JsonValue& response) {
		const string name = params["name"].AsString();
		error_code ec;
		if (!StubRequest::ResourceRoot().empty()) {
			for (const auto& entry : filesystem::recursive_directory_iterator(
					StubRequest::ResourceRoot(), filesystem::directory_options::skip_permission_denied, ec)) {
				if (entry.is_regular_file() && entry.path().filename().string() == name) {
					response["path"] = entry.path().generic_string();
					return RequestStatus::Ok;
				}
			}
		}
		return Fail(response, RequestStatus::NotFound, "resource not found: " + name);
	}

	// GET resource files {folder, extensions?} -> {files}：和Core的Config::ListResourceFiles一样，列ResourceRoot下所有叫folder的
	// 文件夹里(不递归)扩展名匹配(不分大小写)的文件名，UTF-8，排序去重。
	RequestStatus GetResourceFiles(const JsonValue& params, JsonValue& response) {
		const string folder = params["folder"].AsString();
		vector<string> extensions;
		for (unsigned int i = 0; params["extensions"].IsArray() && i < params["extensions"].size(); i++) {
			string extension = params["extensions"][i].AsString();
			if (!extension.empty() && extension[0] == '.') extension.erase(0, 1);
			transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
			extensions.push_back(extension);
		}
		vector<string> names;
		error_code ec;
		if (!StubRequest::ResourceRoot().empty() && !folder.empty()) {
			for (const auto& entry : filesystem::recursive_directory_iterator(
					StubRequest::ResourceRoot(), filesystem::directory_options::skip_permission_denied, ec)) {
				if (!entry.is_regular_file() || PathToUtf8(entry.path().parent_path().filename()) != folder) continue;
				string extension = PathToUtf8(entry.path().extension());
				if (!extension.empty() && extension[0] == '.') extension.erase(0, 1);
				transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
				if (!extensions.empty() && find(extensions.begin(), extensions.end(), extension) == extensions.end()) continue;
				names.push_back(PathToUtf8(entry.path().filename()));
			}
		}
		sort(names.begin(), names.end());
		names.erase(unique(names.begin(), names.end()), names.end());
		JsonValue files(DATA_ARRAY);
		for (const string& name : names) files.append(JsonValue(name));
		response["files"] = files;
		return RequestStatus::Ok;
	}

	// GET music track {track}
	RequestStatus GetMusicTrack(const JsonValue& params, JsonValue& response) {
		auto found = FakeTracks().find(params["track"].AsString());
		if (found == FakeTracks().end()) return Fail(response, RequestStatus::NotFound, "no track named \"" + params["track"].AsString() + "\"");
		response["asset"] = found->second.asset;
		response["state"] = found->second.paused ? "paused" : "playing";
		response["position"] = found->second.position;
		response["duration"] = 180.0;
		response["loop"] = found->second.loop;
		return RequestStatus::Ok;
	}

	// POST music track {track, op, asset?, loop?, position?}
	RequestStatus PostMusicTrack(const JsonValue& params, JsonValue& response) {
		const string op = params["op"].AsString(), track = params["track"].AsString();
		auto& tracks = FakeTracks();
		if (op == "play") {
			if (track.empty() || params["asset"].AsString().empty()) return Fail(response, RequestStatus::BadRequest, "play needs track and asset");
			FakeTrack entry;
			entry.asset = params["asset"].AsString();
			entry.loop = params["loop"].IsBool() && params["loop"].AsBool();
			tracks[track] = entry;
			return RequestStatus::Ok;
		}
		auto found = tracks.find(track);
		if (found == tracks.end()) return Fail(response, RequestStatus::NotFound, "no track named \"" + track + "\"");
		if (op == "pause") found->second.paused = true;
		else if (op == "resume") found->second.paused = false;
		else if (op == "stop") tracks.erase(found);
		else if (op == "seek") found->second.position = max(0.0, min(180.0, params["position"].IsNumeric() ? params["position"].AsDouble() : 0.0));
		else return Fail(response, RequestStatus::BadRequest, "unknown op: " + op);
		return RequestStatus::Ok;
	}

	// GET game time：固定2026-01-02 15:30。
	RequestStatus GetGameTime(const JsonValue&, JsonValue& response) {
		response["date"] = "2026-01-02";
		response["time"] = "15:30";
		return RequestStatus::Ok;
	}

	// ---- sms *：JSON字段和Core/player/player.cpp一致(那份要链Core，这里照抄一份) ----
	JsonValue MessageJson(const SmsMessage& message) {
		JsonValue item(DATA_OBJECT);
		item["id"] = static_cast<int>(message.id);
		item["from"] = message.from;
		item["to"] = message.to;
		item["content"] = message.content;
		item["label"] = message.label;
		item["mine"] = message.from == FakeSmsOwner();
		item["read"] = message.read;
		item["reply"] = message.reply;
		item["reply_to"] = static_cast<int>(message.replyTo);
		item["date"] = message.time.Format("YYYY-MM-DD");
		item["time"] = message.time.Format("HH:mm");
		item["stamp"] = static_cast<double>(Time::DaysBetween(Time(2000), message.time)) * 1440.0 + message.time.GetHour() * 60 + message.time.GetMinute();
		JsonValue options(DATA_ARRAY);
		for (const string& option : message.options) options.append(JsonValue(option));
		item["options"] = options;
		return item;
	}

	RequestStatus GetSmsChanges(const JsonValue&, JsonValue& response) {
		response["changes"] = static_cast<long long>(FakeSms().ChangeCount());
		response["owner"] = FakeSmsOwner();
		return RequestStatus::Ok;
	}

	RequestStatus GetSmsUnread(const JsonValue&, JsonValue& response) {
		response["count"] = FakeSms().Unread(FakeSmsOwner());
		return RequestStatus::Ok;
	}

	RequestStatus GetSmsThreads(const JsonValue&, JsonValue& response) {
		JsonValue threads(DATA_ARRAY);
		for (const SmsStore::Thread& thread : FakeSms().Threads(FakeSmsOwner())) {
			JsonValue item(DATA_OBJECT);
			item["with"] = thread.other;
			item["unread"] = thread.unread;
			item["pending"] = thread.pending;
			item["last"] = MessageJson(*thread.last);
			threads.append(item);
		}
		response["owner"] = FakeSmsOwner();
		response["threads"] = threads;
		return RequestStatus::Ok;
	}

	RequestStatus GetSmsMessages(const JsonValue& params, JsonValue& response) {
		JsonValue messages(DATA_ARRAY);
		for (const SmsMessage* message : FakeSms().Conversation(FakeSmsOwner(), params["with"].AsString())) messages.append(MessageJson(*message));
		response["owner"] = FakeSmsOwner();
		response["messages"] = messages;
		return RequestStatus::Ok;
	}

	RequestStatus PostSmsRead(const JsonValue& params, JsonValue& response) {
		response["count"] = FakeSms().MarkRead(FakeSmsOwner(), params["with"].AsString());
		return RequestStatus::Ok;
	}

	RequestStatus PostSmsReply(const JsonValue& params, JsonValue& response) {
		SmsStore& sms = FakeSms();
		const int id = params["id"].AsInt();
		const SmsMessage* original = sms.Find(id);
		if (!original) return Fail(response, RequestStatus::NotFound, "no sms with id " + to_string(id));
		if (original->reply >= 0) return Fail(response, RequestStatus::Conflict, "sms was already replied");
		int64_t replyId = -1;
		const string error = sms.Reply(id, params["option"].AsInt(), FakeSmsOwner(), Time(2026, 1, 2, 15, 30), &replyId);
		if (!error.empty()) return Fail(response, RequestStatus::BadRequest, error);
		response["id"] = static_cast<int>(replyId);
		return RequestStatus::Ok;
	}

	// ---- 导航app用到的请求(Core/player/navigation.md)：几个假的园区/建筑/房间类型和实例，导航目标存在进程里 ----
	string& FakeNavigationTarget() { static string target; return target; }
	const vector<string>& FakeTypes(const string& kind) {
		static const vector<string> zones = { "zone_park", "zone_residence" };
		static const vector<string> buildings = { "building_office", "building_shop" };
		static const vector<string> rooms = { "room_office", "room_shop" };
		return kind == "zone" ? zones : (kind == "building" ? buildings : rooms);
	}
	RequestStatus WriteFakeTypes(const string& kind, JsonValue& response) {
		JsonValue types(DATA_ARRAY);
		for (const string& type : FakeTypes(kind)) types.append(JsonValue(type));
		response["types"] = types;
		return RequestStatus::Ok;
	}
	RequestStatus WriteFakeList(const string& kind, const JsonValue& params, JsonValue& response) {
		const string type = params["type"].AsString();
		JsonValue addresses(DATA_ARRAY);
		const vector<string>& types = FakeTypes(kind);
		if (find(types.begin(), types.end(), type) != types.end()) {
			for (int i = 1; i <= 12; i++) addresses.append(JsonValue("Road" + to_string(i) + " " + to_string(i) + " " + type + to_string(i)));
		}
		response["addresses"] = addresses;
		return RequestStatus::Ok;
	}
	RequestStatus GetZoneTypes(const JsonValue&, JsonValue& response) { return WriteFakeTypes("zone", response); }
	RequestStatus GetBuildingTypes(const JsonValue&, JsonValue& response) { return WriteFakeTypes("building", response); }
	RequestStatus GetRoomTypes(const JsonValue&, JsonValue& response) { return WriteFakeTypes("room", response); }
	RequestStatus GetZoneList(const JsonValue& params, JsonValue& response) { return WriteFakeList("zone", params, response); }
	RequestStatus GetBuildingList(const JsonValue& params, JsonValue& response) { return WriteFakeList("building", params, response); }
	RequestStatus GetRoomList(const JsonValue& params, JsonValue& response) { return WriteFakeList("room", params, response); }
	RequestStatus GetNavigationTarget(const JsonValue&, JsonValue& response) {
		response["address"] = FakeNavigationTarget();
		return RequestStatus::Ok;
	}
	RequestStatus PostNavigationStart(const JsonValue& params, JsonValue& response) {
		const string address = params["address"].AsString();
		if (address.empty()) return Fail(response, RequestStatus::NotFound, "empty address");
		FakeNavigationTarget() = address;
		return RequestStatus::Ok;
	}
	RequestStatus PostNavigationStop(const JsonValue&, JsonValue& response) {
		FakeNavigationTarget().clear();
		return RequestStatus::Ok;
	}
	// 收藏标签：假的操控市民有家、有工位(给了name也一样)。
	RequestStatus GetCitizenHome(const JsonValue&, JsonValue& response) {
		response["address"] = "Road1 1 room_home1";
		return RequestStatus::Ok;
	}
	RequestStatus GetCitizenWorkplace(const JsonValue&, JsonValue& response) {
		response["address"] = "Road2 2 room_office2";
		return RequestStatus::Ok;
	}

	// 两张路由表(和Core的RequestImplement同一个结构)。
	using StubHandler = RequestStatus(*)(const JsonValue& params, JsonValue& response);
	using StubTable = unordered_map<string_view, StubHandler>;
	const StubTable& GetTable() {
		static const StubTable table = {
			{ "resource path", &GetResourcePath },
			{ "resource files", &GetResourceFiles },
			{ "music track", &GetMusicTrack },
			{ "game time", &GetGameTime },
			{ "sms changes", &GetSmsChanges },
			{ "sms unread", &GetSmsUnread },
			{ "sms threads", &GetSmsThreads },
			{ "sms messages", &GetSmsMessages },
			{ "zone types", &GetZoneTypes },
			{ "building types", &GetBuildingTypes },
			{ "room types", &GetRoomTypes },
			{ "zone list", &GetZoneList },
			{ "building list", &GetBuildingList },
			{ "room list", &GetRoomList },
			{ "navigation target", &GetNavigationTarget },
			{ "citizen home", &GetCitizenHome },
			{ "citizen workplace", &GetCitizenWorkplace },
		};
		return table;
	}
	const StubTable& PostTable() {
		static const StubTable table = {
			{ "music track", &PostMusicTrack },
			{ "sms read", &PostSmsRead },
			{ "sms reply", &PostSmsReply },
			{ "navigation start", &PostNavigationStart },
			{ "navigation stop", &PostNavigationStop },
		};
		return table;
	}
}

StubRequest::StubRequest() : response(DATA_OBJECT) {
}

string& StubRequest::ResourceRoot() {
	static string root;
	return root;
}

RequestStatus StubRequest::Get(const char* type, const JsonValue& params) {
	return Dispatch(false, type, params);
}

RequestStatus StubRequest::Post(const char* type, const JsonValue& params) {
	return Dispatch(true, type, params);
}

RequestStatus StubRequest::Dispatch(bool isPost, const char* type, const JsonValue& params) {
	response = JsonValue(DATA_OBJECT);
	const string_view key(type ? type : "");
	const StubTable& table = isPost ? PostTable() : GetTable();
	auto it = table.find(key);
	if (it != table.end()) return it->second(params, response);
	const StubTable& other = isPost ? GetTable() : PostTable();
	if (other.find(key) != other.end()) return Fail(response, RequestStatus::MethodNotAllowed, "wrong method for " + string(key));
	// 其余请求在ModHost里一律没有，足够验证puzzle/app本身的逻辑。
	return Fail(response, RequestStatus::NotFound, "request type not supported in ModHost: " + string(key));
}

ModHost::ModHost() {
	CanvasInit(canvas, 480, 640);
}

ModHost::~ModHost() {
	Stop();
	// 故意不FreeLibrary：进程马上退出，卸载DLL只会带来析构顺序风险。
}

void ModHost::EnableIds(const vector<string>& puzzles, const vector<string>& apps) {
	unordered_map<string, string> puzzleArgs, appArgs;
	for (const string& id : puzzles) puzzleArgs[id] = "";
	for (const string& id : apps) appArgs[id] = "";
	Registry::Get().GetPuzzleFactory().SetModArgs(puzzleArgs);
	Registry::Get().GetAppFactory().SetModArgs(appArgs);
}

int ModHost::LoadDll(const string& path, string& error) {
#ifdef _WIN32
	HMODULE module = LoadLibraryA(path.c_str());
	if (!module) {
		error = "LoadLibrary failed: " + path + " (code " + to_string(GetLastError()) + ")";
		return 0;
	}
	// 和游戏一样先比Dependence版本，不一致就不调它的任何导出函数(布局可能对不上)，见Dependence/common/mod.md"Dependence版本"。
	{
		auto getVersion = reinterpret_cast<GetDependenceVersionFunc>(GetProcAddress(module, kDependenceVersionSymbol));
		const int dllVersion = getVersion ? getVersion() : 0;
		if (dllVersion != FOREVER_DEPENDENCE_VERSION) {
			FreeLibrary(module);
			error = path + " was built with Dependence version " + to_string(dllVersion) + ", ModHost uses version " +
				to_string(FOREVER_DEPENDENCE_VERSION) + "; rebuild it";
			return 0;
		}
	}

	using GetFunc = void* (*)();
	using RegisterPuzzlesFunc = void(*)(PuzzleFactory*);
	using RegisterAppsFunc = void(*)(AppFactory*);

	vector<string> puzzleIds, appIds;
	if (auto get = reinterpret_cast<GetFunc>(GetProcAddress(module, "GetModPuzzles"))) {
		puzzleIds = *static_cast<vector<string>*>(get());
	}
	if (auto get = reinterpret_cast<GetFunc>(GetProcAddress(module, "GetModApps"))) {
		appIds = *static_cast<vector<string>*>(get());
	}

	// 合并已有的id再整体SetModArgs，这样多次LoadDll不会互相覆盖启用表。
	enabledPuzzles.insert(enabledPuzzles.end(), puzzleIds.begin(), puzzleIds.end());
	enabledApps.insert(enabledApps.end(), appIds.begin(), appIds.end());
	EnableIds(enabledPuzzles, enabledApps);

	int count = 0;
	if (auto reg = reinterpret_cast<RegisterPuzzlesFunc>(GetProcAddress(module, "RegisterModPuzzles"))) {
		reg(&Registry::Get().GetPuzzleFactory());
		count += static_cast<int>(puzzleIds.size());
	}
	if (auto reg = reinterpret_cast<RegisterAppsFunc>(GetProcAddress(module, "RegisterModApps"))) {
		reg(&Registry::Get().GetAppFactory());
		count += static_cast<int>(appIds.size());
	}
	return count;
#else
	error = "LoadDll not supported on this platform.";
	return 0;
#endif
}

vector<string> ModHost::PuzzleIds() const {
	return Registry::Get().GetPuzzleFactory().GetRegisteredIds();
}

vector<string> ModHost::AppIds() const {
	return Registry::Get().GetAppFactory().GetRegisteredIds();
}

void ModHost::Stop() {
	delete puzzle;
	puzzle = nullptr;
	delete phone;
	phone = nullptr;
	finished = false;
	resultText.clear();
	canvas.SetResizeFunc(nullptr, nullptr);
	canvas.ClearKeyBuffer();
	canvas.ClearMouseBuffer();
}

void ModHost::StartPuzzle(const string& id, const string& param, int width, int height) {
	Stop();
	CanvasResize(canvas, width, height);
	puzzle = new Puzzle(&Registry::Get().GetPuzzleFactory(), id);
	puzzle->SetParam(param);
	puzzle->Init(&canvas, &request);
}

void ModHost::StartPhone(int width, int height) {
	Stop();
	CanvasResize(canvas, width, height);
	phone = new Phone();
	phone->Init(width, height);
}

void ModHost::Resize(int width, int height) {
	if (width <= 0 || height <= 0) return;
	CanvasResize(canvas, width, height);
	if (phone) phone->Resize(width, height);
}

bool ModHost::Frame(int ms) {
	if (puzzle && !finished) {
		JsonValue* result = puzzle->Loop(&canvas, ms, &request);
		if (result) {
			finished = true;
			PuzzleResultEvent event;
			if (!event.SetFromJson(*result)) resultText = "<invalid>";
			for (const auto& field : event.GetFields()) {
				// utility.cpp(ToString所在)依赖windows.h，网页版不编，这里自己转字符串
				string text = visit([](const auto& v) -> string {
					if constexpr (is_same_v<decay_t<decltype(v)>, string>) return v;
					else return to_string(v);
				}, field.second);
				resultText += field.first + "=" + text + "\n";
			}
		}
	}
	else if (phone) {
		phone->Loop(&canvas, ms, &request);
	}
	return finished;
}

void ModHost::KeyDown(int code) { canvas.PushKey(code); }
void ModHost::KeyUp(int code) { canvas.PushKey(code | KEY_RELEASED_FLAG); }
void ModHost::MouseMove(int x, int y) { canvas.SetMousePos(x, y); }
void ModHost::MouseButton(int button, bool down) { canvas.PushMouseButton(button, down); }
void ModHost::MouseWheel(int delta) { canvas.PushMouseWheel(delta); }

void PhoneLayout::BarButton(int width, int height, int index, int& x, int& y) {
	int barHeight = max(20, height * 625 / 10000);
	x = width * (index * 2 + 1) / 6;
	y = height - barHeight / 2;
}

void PhoneLayout::HomeIcon(int width, int height, int index, int& x, int& y) {
	int cellWidth = width / 3, cellHeight = height * 16 / 100, startY = height * 78 / 1000;
	int col = index % 3, row = index / 3;
	x = col * cellWidth + cellWidth / 2;
	y = startY + row * cellHeight + cellHeight / 3;
}

void PhoneLayout::TaskThumb(int width, int height, int index, int& x, int& y) {
	int cellWidth = width / 2, cellHeight = height * 3 / 10, startY = height * 78 / 1000;
	int col = index % 2, row = index / 2;
	x = col * cellWidth + cellWidth / 2;
	y = startY + row * cellHeight + cellHeight * 8 / 10 / 2;
}

void PhoneLayout::TaskClose(int width, int height, int index, int& x, int& y) {
	int cellWidth = width / 2, cellHeight = height * 3 / 10, startY = height * 78 / 1000;
	int thumbWidth = cellWidth / 2;
	int col = index % 2, row = index / 2;
	int thumbX = col * cellWidth + (cellWidth - thumbWidth) / 2;
	int closeSize = max(12, height / 25);
	x = thumbX + thumbWidth - closeSize / 2;
	y = startY + row * cellHeight + closeSize / 2;
}
