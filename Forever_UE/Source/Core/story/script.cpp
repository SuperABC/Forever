#include "story/script.h"

#include "story/event.h"
#include "story/dialog.h"
#include "story/change.h"
#include "common/error.h"
#include "common/random.h"
#include "common/utility.h"
#include "common/json.h"
#include "common/config.h"
#include "common/path.h"
#include "player/settings.h"

#include <fstream>
#include <filesystem>
#include <memory>
#include "story/story.h"
#include "map/map.h"
#include "map/door.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/room.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "populace/scheduler.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "traffic/traffic.h"
#include "player/player.h"
#include "player/asset.h"
#include "common/save.h"
#include "common/utility.h"
#include "common/implement.h"
#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>


using namespace std;

namespace {
	// 解析.script时new出的本体在交给持有者之前先由它托管：中途抛异常(剧情写错)时析构delete全部，
	// 交出去之后置released。
	template <typename T>
	struct DeleteOnThrow {
		vector<T*>& owned;
		bool released = false;
		~DeleteOnThrow() {
			if (!released) for (T* item : owned) delete item;
		}
	};

	// 跨文件重名里程碑已经警告过的组合("名字\n先读的文件\n后读的文件")：几千个市民各自构造Script会把同一组文件读几千遍，
	// 每组只警告一次。ClearCache时清空(下一局重新读盘，改过的脚本重新检查)。
	unordered_set<string> warnedDuplicateMilestones;

	// 顶层Dialog -> 所属Milestone(本体都在caches里)，ReadScript登记、ClearCache清空，见Script::FindDialogMilestone。
	unordered_map<const Dialog*, const Milestone*> dialogMilestones;

	// 分支段的选项列表在交给Dialog之前同样托管：每个选项嵌套的dialogs/changes本体。
	struct OptionsGuard {
		vector<Option>& owned;
		bool released = false;
		~OptionsGuard() {
			if (released) return;
			for (const Option& option : owned) {
				for (Dialog* nested : option.GetDialogs()) delete nested;
				for (const Change* nested : option.GetChanges()) delete nested;
			}
		}
	};
}

unordered_map<string, Script::FileCache> Script::caches = {};
int Script::liveCount = 0;
bool Script::startQueueEnabled = false;
deque<Script*> Script::pendingStarts;
static Script::DestroyedCallback destroyedCallback = nullptr;
static void* destroyedCallbackContext = nullptr;

Script::Script(ScriptFactory* factory, const string& id) :
	mod(nullptr),
	factory(factory),
	type(),
	name(),
	milestones(),
	actives() {
	// id为空：没有ScriptMod的脚本，type/name留空。
	if (!id.empty()) {
		mod = factory->CreateScript(id);
		if (!mod) {
			THROW_EXCEPTION(DataException, "Script mod " + id + " is not registered or not enabled.\n");
		}
	}
	try {
		if (mod) {
			type = mod->GetType();
			name = mod->GetName();
		}
		if (startQueueEnabled) pendingStarts.push_back(this);
	} catch (...) {
		if (mod) {
			factory->DestroyScript(mod);
			mod = nullptr;
		}
		throw;
	}
	liveCount++;
}

Script::~Script() {
	if (destroyedCallback) destroyedCallback(destroyedCallbackContext, this);
	if (mod) factory->DestroyScript(mod);
	liveCount--;
	if (!pendingStarts.empty()) {
		auto it = find(pendingStarts.begin(), pendingStarts.end(), this);
		if (it != pendingStarts.end()) pendingStarts.erase(it);
	}
}

void Script::SetDestroyedCallback(DestroyedCallback callback, void* context) {
	destroyedCallback = callback;
	destroyedCallbackContext = context;
}

void Script::ClearDestroyedCallback(void* context) {
	if (destroyedCallbackContext == context) {
		destroyedCallback = nullptr;
		destroyedCallbackContext = nullptr;
	}
}

void Script::SetStartQueueEnabled(bool enabled) {
	startQueueEnabled = enabled;
	if (!enabled) pendingStarts.clear();
}

bool Script::IsStartQueueEnabled() {
	return startQueueEnabled;
}

Script* Script::PopPendingStart() {
	if (pendingStarts.empty()) return nullptr;
	Script* script = pendingStarts.front();
	pendingStarts.pop_front();
	return script;
}

bool Script::ClearCache() {
	if (liveCount > 0) {
		debugf(DebugLevel::Warning, "Script::ClearCache skipped, %d script(s) still alive.\n", liveCount);
		return false;
	}
	for (auto& [path, fileCache] : caches) {
		for (auto& [milestoneName, milestone] : fileCache.milestones) delete milestone;
	}
	caches.clear();
	warnedDuplicateMilestones.clear();
	dialogMilestones.clear();
	return true;
}

const Milestone* Script::FindDialogMilestone(const Dialog* dialog) {
	auto it = dialogMilestones.find(dialog);
	return it != dialogMilestones.end() ? it->second : nullptr;
}

string Script::GetType() const {
	return type;
}

string Script::GetName() const {
	return name;
}

void Script::SetOwner(ScriptOwnerKind kind, void* owner, void* parent) {
	ownerKind = kind;
	this->owner = owner;
	ownerParent = parent;
}

void Script::SetOwnerParent(void* parent) { ownerParent = parent; }
ScriptOwnerKind Script::GetOwnerKind() const { return ownerKind; }
void* Script::GetOwner() const { return owner; }
void* Script::GetOwnerParent() const { return ownerParent; }
const std::string& Script::GetStableKey() const { return stableKey; }
void Script::SetStableKey(std::string key) const { stableKey = std::move(key); }

ScriptMod* Script::GetMod() const {
	return mod;
}

Container* FindWritableVariable(const string& name, const ScriptContext& context, string& outKey, const char* who) {
	static const string userPrefix = "user.";
	switch (ResolveVariableName(name, outKey)) {
	case VARIABLE_SCOPE_GLOBAL:
		return context.global;
	case VARIABLE_SCOPE_SELF:
		if (outKey.size() > userPrefix.size() && outKey.compare(0, userPrefix.size(), userPrefix) == 0) return context.self;
		break;
	default:
		break;
	}
	debugf(DebugLevel::Warning, "%s cannot write variable %s: scripts can only write self.user.xxx and global variables, ignored.\n",
		who, name.c_str());
	return nullptr;
}

const ValueType* Script::FindValue(const string& name) const {
	if (randomSource && name == "random") {
		CORE_RANDOM_SCOPE("core.story");
		randomValue = ValueType(GetRandom(1 << 30));
		return &randomValue;
	}
	auto it = variables.find(name);
	return it != variables.end() ? &it->second : nullptr;
}

void Script::SetValue(const string& name, const ValueType& value) {
	variables[name] = value;
}

void Script::RemoveValue(const string& name, bool recursive) {
	if (!recursive) {
		variables.erase(name);
		return;
	}
	// 递归：连同下面展平出来的变量一起删，"name.xxx"或"name[i]..."；只比前缀加一个分隔符，"name_x"/"namex"这种同前缀的别的变量不受影响。
	for (auto it = variables.begin(); it != variables.end();) {
		const string& key = it->first;
		bool inTree = key.size() >= name.size() && key.compare(0, name.size(), name) == 0
			&& (key.size() == name.size() || key[name.size()] == '.' || key[name.size()] == '[');
		it = inTree ? variables.erase(it) : next(it);
	}
}

string Script::GetTask() const {
	string task;
	for (auto active : actives) {
		auto goal = active->content->GetGoal();
		if (goal.size() > 0) {
			task += "目标：" + goal + "\n";

			auto description = active->content->GetDescription();
			if (description.size() > 0) {
				task += "详细内容：" + description + "\n";
			}
		}
	}
	return task;
}

vector<ScriptAction>& Script::WrapScript(const Event* event, const vector<ScriptAction>& actions,
	const ScriptContext& context, RequestHandle* request) {
	if (!mod) {
		passThrough = actions; // 没有钩子：原样放行
		return passThrough;
	}
	MOD_CALL(mod, mod->WrapScript(event, actions, context, request));
	return mod->actionStack.back();
}

void Script::AutoPop() {
	if (!mod) {
		passThrough.clear();
		return;
	}
	MOD_CALL(mod, mod->AutoPop());
}

void Script::ReadScript(const string& path) {
	if (path.empty()) {
		return;
	}
	ErrorScope fileScope(kErrorScopeFile, path);
	if (caches.find(path) != caches.end()) {
		return;
	}

	if (!filesystem::exists(Utf8ToPath(path))) {
		debugf(DebugLevel::Warning, "Script path does not exist: %s.\n", path.data());
		return;
	}

	JsonReader reader;
	JsonValue root;

	ifstream fin(Utf8ToPath(path));
	if (!fin.is_open()) {
		THROW_EXCEPTION(DataException, "Failed to open file: " + path + ".\n");
	}

	if (reader.Parse(fin, root)) {
		FileCache fileCache;
		// 解析中途抛异常(写错的事件/Change类型等)时释放已经建好的Milestone，正常进caches前release。
		struct MilestoneGuard {
			unordered_map<string, Milestone*>& owned;
			bool released = false;
			~MilestoneGuard() {
				if (!released) for (auto& [milestoneName, milestone] : owned) delete milestone;
			}
		} milestoneGuard{ fileCache.milestones };
		for (auto milestone : root["milestones"]) {
			// 三类本体逐个建、各自托管：后一个抛异常时前面已建好的也要释放(写成构造参数的话求值顺序不定、无从回收)。
			vector<Event*> triggers = BuildEvent(milestone["triggers"]);
			DeleteOnThrow<Event> triggersGuard{ triggers };
			vector<Change*> changes = BuildChanges(milestone["changes"]);
			DeleteOnThrow<Change> changesGuard{ changes };
			vector<Dialog*> dialogs = BuildDialogs(milestone["dialogs"]);
			DeleteOnThrow<Dialog> dialogsGuard{ dialogs };
			Milestone* content = new Milestone(
				milestone["milestone"].AsString(),
				move(triggers),
				milestone["visible"].AsBool(),
				milestone["drop"].AsString(),
				milestone["description"].AsString(),
				milestone["goal"].AsString(),
				move(changes),
				move(dialogs),
				BuildSubsequences(milestone["subsequences"])
			);
			triggersGuard.released = changesGuard.released = dialogsGuard.released = true;
			if (!fileCache.milestones.insert(make_pair(content->GetName(), content)).second) {
				// 同名里程碑只保留第一个(原来的行为)，后面的本体没人持有，直接释放。
				debugf(DebugLevel::Warning, "Duplicate milestone '%s' in %s, ignored.\n", content->GetName().c_str(), path.c_str());
				delete content;
			}
			else {
				for (Dialog* dialog : content->GetDialogs()) dialogMilestones[dialog] = content;
			}
		}
		// name_reserve/global_settings/mod_dependences三个新增顶层字段——都是纯JSON
		// 数据，字段不存在就保持空，和BuildChanges里各处xxx.IsNull()判断可选字段是同一个
		// 既有约定，见script.md"主线剧情.script新增字段"一节。
		for (auto n : root["name_reserve"]) {
			fileCache.nameReserve.push_back(n.AsString());
		}
		// "names"是name_reserve的别名(老工程剧情脚本的写法)，两个字段都写则合并。
		for (auto n : root["names"]) {
			fileCache.nameReserve.push_back(n.AsString());
		}
		// global_settings：任意键，值是JSON标量(布尔/整数/小数/字符串)，开局写进全局设置字典(Core/player/settings.md)。
		// 对象/数组/null不是合法的设置值，报警告跳过。
		if (root["global_settings"].IsObject()) {
			const JsonValue& settings = root["global_settings"];
			for (auto it = settings.begin(); it != settings.end(); ++it) {
				const string key = it.name();
				ValueType value;
				if (GlobalSettings::FromJson(*it, value)) fileCache.globalSettings[key] = value;
				else debugf(DebugLevel::Warning, "global_settings.%s in %s is not a scalar value, ignored.\n", key.c_str(), path.c_str());
			}
		}
		for (auto dep : root["mod_dependences"]) {
			fileCache.modDependences.push_back(dep.AsString());
		}
		milestoneGuard.released = true;
		caches.insert(make_pair(path, move(fileCache)));
	}
	else {
		fin.close();
		debugf(DebugLevel::Error, "Json syntax error in %s: %s.\n", path.data(), reader.GetErrorMessages().data());
		THROW_EXCEPTION(DataException, "Json syntax error: " + reader.GetErrorMessages() + ".\n");
	}
	fin.close();
}

void Script::ReadMilestones(const string& path) {
	if (path.empty()) {
		return;
	}
	ReadScript(path);
	if (caches.find(path) == caches.end()) {
		debugf(DebugLevel::Warning, "Read script failed: %s.\n", path.data());
		return;
	}

	actives.clear();
	for (auto& [_, node] : milestones) {
		node.subsequents.clear();
		node.premise = 0;
	}

	for (auto& [msName, content] : caches[path].milestones) {
		auto existing = milestones.find(msName);
		if (existing != milestones.end() && existing->second.content != content) {
			// 同一个Script合并的多个文件里有同名里程碑：后读的覆盖先读的(先读的那个从此不会触发)，打警告。
			string earlierPath = "?";
			for (const auto& [cachedPath, fileCache] : caches) {
				auto found = fileCache.milestones.find(msName);
				if (found != fileCache.milestones.end() && found->second == existing->second.content) {
					earlierPath = cachedPath;
					break;
				}
			}
			if (warnedDuplicateMilestones.insert(msName + "\n" + earlierPath + "\n" + path).second) {
				debugf(DebugLevel::Warning, "Duplicate milestone '%s': %s overrides the one in %s.\n",
					msName.c_str(), path.c_str(), earlierPath.c_str());
			}
		}
		milestones[msName] = MilestoneNode(content);
	}
	for (auto& [name, node] : milestones) {
		for (auto subsequence : node.content->GetSubsequences()) {
			if (milestones.find(subsequence) == milestones.end()) continue;
			milestones[name].subsequents.push_back(&milestones[subsequence]);
			milestones[subsequence].premise++;
		}
	}
	for (auto& [_, node] : milestones) {
		if (node.premise == 0) {
			actives.push_back(&node);
		}
	}
}

const vector<string>& Script::GetNameReserve(const string& path) {
	static const vector<string> empty;
	ReadScript(path);
	auto it = caches.find(path);
	return it != caches.end() ? it->second.nameReserve : empty;
}

const unordered_map<string, ValueType>& Script::GetGlobalSettings(const string& path) {
	static const unordered_map<string, ValueType> empty;
	ReadScript(path);
	auto it = caches.find(path);
	return it != caches.end() ? it->second.globalSettings : empty;
}

const vector<string>& Script::GetModDependences(const string& path) {
	static const vector<string> empty;
	ReadScript(path);
	auto it = caches.find(path);
	return it != caches.end() ? it->second.modDependences : empty;
}

bool Script::TryReadModDependences(const string& path, vector<string>& outDependences, string& error) {
	outDependences.clear();
	error.clear();
	if (path.empty()) {
		error = "script path is empty";
		return false;
	}
	ifstream fin(Utf8ToPath(path));
	if (!fin.is_open()) {
		error = "cannot open script file";
		return false;
	}
	JsonReader reader;
	JsonValue root;
	if (!reader.Parse(fin, root)) {
		error = "JSON syntax error: " + reader.GetErrorMessages();
		return false;
	}
	if (!root.IsObject()) {
		error = "script root is not an object";
		return false;
	}
	const JsonValue& value = root["mod_dependences"];
	if (value.IsNull()) return true;
	if (!value.IsArray()) {
		error = "mod_dependences is not an array";
		return false;
	}
	for (unsigned int i = 0; i < value.size(); i++) {
		if (!value[i].IsString()) {
			error = "mod_dependences[" + to_string(i) + "] is not a string";
			outDependences.clear();
			return false;
		}
		outDependences.push_back(value[i].AsString());
	}
	return true;
}

vector<ScriptAction> Script::MatchEvent(Event* event, ScriptContext context, RequestHandle* request) {
	context.self = this;

	vector<ScriptAction> actions;
	// 离城/被移除(remove_npc)的市民不再响应任何事件和计时器；死亡的照常响应(脚本要能计时复活自己)。
	if (ownerKind == ScriptOwnerKind::Citizen && owner) {
		const Citizen* citizen = static_cast<const Citizen*>(owner);
		if (citizen->IsDeparted() || citizen->IsRemoved()) return actions;
	}

	vector<MilestoneNode*> tmps;
	for (auto it = actives.begin(); it != actives.end(); ) {
		// 触发条件里的表达式写错(数据错误)只让这一个里程碑这次不触发，不影响别的里程碑；其它类别的错误照常往外抛。
		bool match = false;
		{
			const string milestoneName = (*it)->content->GetName();
			ErrorReport report;
			if (!GuardData([&] {
				ErrorScope milestoneScope(kErrorScopeScript, milestoneName);
				match = (*it)->content->MatchTrigger(event, context);
			}, report)) {
				match = false;
				debugf(DebugLevel::Warning, "Script %s: trigger of milestone %s failed, treated as not matched: %s\n",
					GetType().c_str(), milestoneName.c_str(), report.ToLine().c_str());
			}
		}

		if (match) {
			auto subsequents = (*it)->subsequents;
			for (auto subsequent : subsequents) {
				subsequent->premise--;
				if (subsequent->premise <= 0) {
					tmps.push_back(subsequent);
				}
			}

			for (auto change : (*it)->content->GetChanges()) {
				actions.push_back(static_cast<const Change*>(change));
			}
			for (auto dialog : (*it)->content->GetDialogs()) {
				actions.push_back(static_cast<const Dialog*>(dialog));
			}

			if ((*it)->content->DropSelf(context)) {
				it = actives.erase(it);
			}
			else {
				it++;
			}
		}
		else {
			it++;
		}
	}
	actives.insert(actives.end(), tmps.begin(), tmps.end());

	// WrapScript返回的是mod->actionStack这一层的引用（本体活在mod自己的堆上，见script_mod.h），
	// 这里立刻拷贝成Script/Core自己分配的vector（ScriptAction只是两个裸指针的variant，拷贝本身
	// 不跨堆），再AutoPop弹出mod那一层——拷贝必须在AutoPop之前，AutoPop一旦执行，前面这个引用
	// 就失效了。
	vector<ScriptAction> result(WrapScript(event, actions, context, request));
	AutoPop();
	return result;
}

bool Script::ListensTo(const string& eventType) const {
	if (mod) return true;
	for (auto node : actives) {
		if (node->content->HasTriggerOfType(eventType)) return true;
	}
	return false;
}

void Script::DeactivateMilestone(const string& name) {
	for (auto it = actives.begin(); it != actives.end(); ) {
		if ((*it)->content->GetName() == name) {
			it = actives.erase(it);
			return;
		}
		else {
			it++;
		}
	}
}

void Script::ClearContext() {
	milestones.clear();
	actives.clear();
	variables.clear();
}

vector<Event*> Script::BuildEvent(const JsonValue& root) {
	vector<Event*> events;
	DeleteOnThrow<Event> guard{ events };

	for (auto obj : root) {
		Event* event = nullptr;
		string type = obj["type"].AsString();

		if (type == "game_start") {
			event = new GameStartEvent();
		}
		else if (type == "option_dialog") {
			event = new OptionDialogEvent(obj["name"].AsString(), obj["option"].AsString());
		}
		else if (type == "global_message") {
			// message可以省略(留空=收到任何全局消息都触发)，见GlobalMessageEvent::Match。
			event = new GlobalMessageEvent(obj["message"].AsString());
		}
		else if (type == "weather_change") {
			// weather可以省略(留空=任何天气变化都触发)，见WeatherChangeEvent::Match。
			event = new WeatherChangeEvent(obj["weather"].AsString());
		}
		else if (type == "speaking_finish") {
			// label可以省略(留空=任何带label的台词播完都触发)，见SpeakingFinishEvent::Match。
			event = new SpeakingFinishEvent(obj["label"].AsString());
		}
		else if (type == "enter_zone" || type == "leave_zone") {
			// 位置类事件的字段都可以省略(留空=不限)，见Dependence/story/event.cpp MatchLocationField。
			if (type == "enter_zone") event = new EnterZoneEvent(obj["zone"].AsString());
			else event = new LeaveZoneEvent(obj["zone"].AsString());
		}
		else if (type == "enter_building" || type == "leave_building") {
			if (type == "enter_building") event = new EnterBuildingEvent(obj["zone"].AsString(), obj["building"].AsString());
			else event = new LeaveBuildingEvent(obj["zone"].AsString(), obj["building"].AsString());
		}
		else if (type == "enter_room" || type == "leave_room") {
			if (type == "enter_room") event = new EnterRoomEvent(obj["zone"].AsString(), obj["building"].AsString(), obj["room"].AsString());
			else event = new LeaveRoomEvent(obj["zone"].AsString(), obj["building"].AsString(), obj["room"].AsString());
		}
		else if (type == "enter_stop" || type == "leave_stop") {
			// stop可以省略(留空=不限站点)，见EnterStopEvent::Match。
			if (type == "enter_stop") event = new EnterStopEvent(obj["stop"].AsString());
			else event = new LeaveStopEvent(obj["stop"].AsString());
		}
		else if (type == "get_asset" || type == "lose_asset") {
			// JSON里的"type"已经是事件类型本身，资产类型的过滤字段叫asset_type；asset_type/result都可以省略
			// (留空=不限)，见GetAssetEvent::Match。脚本里读事件字段仍然是$$local.type/$$local.result。
			if (type == "get_asset") event = new GetAssetEvent(obj["asset_type"].AsString(), obj["result"].AsString());
			else event = new LoseAssetEvent(obj["asset_type"].AsString(), obj["result"].AsString());
		}
		else if (type == "use_asset") {
			// 没有过滤字段(只发给资产自己的脚本)，脚本里读$$local.asset/type/user。
			event = new UseAssetEvent(std::string());
		}
		else if (type == "throw_asset") {
			// asset_type可以省略(留空=不限)，见ThrowAssetEvent::Match。脚本里读$$local.type。
			event = new ThrowAssetEvent(obj["asset_type"].AsString());
		}
		else if (type == "weapon_fire") {
			// weapon_type可以省略(留空=不限)，见WeaponFireEvent::Match。脚本里读$$local.hit等，字段见event.h。
			event = new WeaponFireEvent(obj["weapon_type"].AsString());
		}
		else if (type == "actor_event") {
			// name可以省略(留空=不限)，见ActorEvent::Match。脚本里读$$local.name和发出方给的字段，见event.h。
			event = new ActorEvent(obj["name"].AsString());
		}
		else if (type == "enter_vehicle" || type == "leave_vehicle") {
			// vehicle/mode都可以省略(留空=不限)，见EnterVehicleEvent::Match。mode是"drive"/"ride"。
			if (type == "enter_vehicle") event = new EnterVehicleEvent(obj["vehicle"].AsString(), obj["mode"].AsString());
			else event = new LeaveVehicleEvent(obj["vehicle"].AsString(), obj["mode"].AsString());
		}
		else if (type == "puzzle_result") {
			// 没有任何过滤字段，小游戏的结果字段在脚本里用local.<展平名>读，见PuzzleResultEvent::SetFromJson。
			event = new PuzzleResultEvent();
		}
		else if (type == "npc_arrive") {
			// name/address都可以省略(留空=不限)，见NpcArriveEvent::Match；address是房间地址(Room::GetAddress())。
			event = new NpcArriveEvent(obj["name"].AsString(), obj["address"].AsString());
		}
		else if (type == "task_complete" || type == "task_failed") {
			// task/destination都可以省略(留空=不限)，见TaskCompleteEvent::Match；事件只发给派任务的组织的脚本。
			if (type == "task_complete") event = new TaskCompleteEvent(obj["task"].AsString(), obj["destination"].AsString());
			else event = new TaskFailedEvent(obj["task"].AsString(), obj["destination"].AsString());
		}
		else if (type == "meeting_start") {
			// party/address都可以省略(留空=不限)，见MeetingStartEvent::Match；事件只发给该党党员自己的Scheduler脚本。
			event = new MeetingStartEvent(obj["party"].AsString(), obj["address"].AsString());
		}
		else if (type == "meeting_end") {
			event = new MeetingEndEvent(obj["party"].AsString(), obj["address"].AsString());
		}
		else if (type == "execute_task") {
			// task/destination都可以省略(留空=不限)，见ExecuteTaskEvent::Match；事件只发给被派任务的员工的Job脚本。
			event = new ExecuteTaskEvent(obj["task"].AsString(), obj["destination"].AsString());
		}
		else if (type == "vehicle_arrive") {
			// vehicle/address都可以省略(留空=不限)，见VehicleArriveEvent::Match；事件只发给这辆车自己的script。
			event = new VehicleArriveEvent(obj["vehicle"].AsString(), obj["address"].AsString());
		}
		else if (type == "time_up") {
			// name可以省略(留空=这个脚本的任何计时器到时都触发)，见TimeUpEvent::Match。
			event = new TimeUpEvent(obj["name"].AsString());
		}
		else if (type == "citizen_decease") {
			// name/reason都可以省略(留空=不限)，见CitizenDeceaseEvent::Match。
			// killer/weapon/part同样可省略(留空=不限)；damage/visible/location只在运行时事件里有，不能做过滤。
			event = new CitizenDeceaseEvent(obj["name"].AsString(), obj["reason"].AsString(), obj["killer"].AsString(),
				obj["weapon"].AsString(), obj["part"].AsString(), 0.0, false, std::string());
		}
		else if (type == "citizen_injured") {
			// name/attacker/weapon/part都可以省略(留空=不限)；damage/health/destination只在运行时事件里有，不能做过滤。
			event = new CitizenInjuredEvent(obj["name"].AsString(), obj["attacker"].AsString(), obj["weapon"].AsString(),
				obj["part"].AsString());
		}
		else if (type == "flee_start") {
			event = new FleeStartEvent(obj["name"].AsString(), obj["from"].AsString());
		}
		else if (type == "flee_end") {
			event = new FleeEndEvent(obj["name"].AsString(), obj["from"].AsString(), obj["reason"].AsString());
		}
		else if (type == "player_decease") {
			// name可以省略(留空=不限)；killer/weapon/part/location只在运行时事件里有，不能做过滤。
			event = new PlayerDeceaseEvent(obj["name"].AsString());
		}
		else if (type == "player_revive") {
			event = new PlayerReviveEvent(obj["name"].AsString());
		}
		else if (type == "player_sleep") {
			// name可省略(留空=不限)；hour/wake只在运行时事件里有。
			event = new PlayerSleepEvent(obj["name"].AsString());
		}
		else if (type == "receive_sms") {
			// from/to/label都可省略(留空=不限)；content/id/option/reply_to/original只在运行时事件里有。
			event = new ReceiveSmsEvent(obj["from"].AsString(), obj["to"].AsString(), obj["label"].AsString());
		}
		else if (type == "party_leader_elected" || type == "party_leader_ended") {
			// party/name可省略(留空=不限)；party_name/reason/other只在运行时事件里有。
			event = new PartyLeaderEvent(type == "party_leader_elected", obj["party"].AsString(), obj["name"].AsString());
		}
		else {
			// 不认识的事件类型：剧情写错了，尽早报错。
			THROW_EXCEPTION(DataException, "Unknown event type: " + type + ".\n");
		}

		event->SetCondition(obj["condition"].AsString());
		events.push_back(event);
	}

	guard.released = true;
	return events;
}

vector<Change*> Script::ParseChanges(const JsonValue& root) {
	return BuildChanges(root);
}

vector<Change*> Script::BuildChanges(const JsonValue& root) {
	vector<Change*> changes;

	// 解析中途抛异常时释放已经new出的Change(for_range的子项由ForRangeChange析构释放)，正常返回前release
	DeleteOnThrow<Change> guard{ changes };

	for (auto obj : root) {
		string type = obj["type"].AsString();
		Change* change = nullptr;

		// 类型名先换成种类(名字表在Dependence/story/change.cpp)，再switch：一步到对应分支，不用逐个比字符串。
		ChangeKind kind;
		if (!FindChangeKind(type, kind)) {
			THROW_EXCEPTION(DataException, "Unknown change type: " + type + ".\n");
		}
		switch (kind) {
		case ChangeKind::SetValue: {
			auto variable = obj["variable"];
			auto value = obj["value"];
			if (variable.IsNull() || value.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing variable or value for set_value change.\n");
			}
			change = new SetValueChange(variable.AsString(), value.AsString());
			break;
		}
		case ChangeKind::RemoveValue: {
			// variable是变量名本身(规则同set_value)，不是表达式。recursive可选，布尔表达式(JSON的true/false也行)，省略=只删它自己。
			auto variable = obj["variable"];
			if (variable.IsNull() || variable.AsString().empty()) {
				THROW_EXCEPTION(DataException, "Missing variable for remove_value change.\n");
			}
			change = new RemoveValueChange(variable.AsString(), obj["recursive"].AsString());
			break;
		}
		case ChangeKind::DeactivateMilestone: {
			// milestone是里程碑名字面量(和subsequences里写的名字一样)，不是表达式。
			auto milestone = obj["milestone"];
			if (milestone.IsNull() || milestone.AsString().empty()) {
				THROW_EXCEPTION(DataException, "Missing milestone for deactivate_milestone change.\n");
			}
			change = new DeactivateMilestoneChange(milestone.AsString());
			break;
		}
		case ChangeKind::GlobalSetting: {
			auto setting = obj["setting"];
			auto value = obj["value"];
			if (setting.IsNull() || value.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing setting or value for global_setting change.\n");
			}
			change = new GlobalSettingChange(setting.AsString(), value.AsString());
			break;
		}
		case ChangeKind::PlaceHolder: {
			change = new PlaceHolderChange(obj["label"].AsString());
			break;
		}
		case ChangeKind::DebugPrint: {
			change = new DebugPrintChange(obj["message"].AsString());
			break;
		}
		case ChangeKind::AddOption: {
			auto name = obj["name"];
			auto option = obj["option"];
			if (name.IsNull() || option.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or option for add_option change.\n");
			}
			// category可选：citizen/vehicle/door/elevator/asset，指定后只有对应的域去找目标，不指定就每个域各试一遍(慢)。
			auto category = obj["category"];
			string categoryText = category.IsNull() ? string() : category.AsString();
			if (!categoryText.empty() && categoryText != "citizen" && categoryText != "vehicle" && categoryText != "door"
				&& categoryText != "elevator" && categoryText != "asset") {
				THROW_EXCEPTION(DataException, "Unknown category for add_option change (citizen/vehicle/door/elevator/asset).\n");
			}
			change = new AddOptionChange(name.AsString(), option.AsString(), categoryText);
			break;
		}
		case ChangeKind::StartPuzzle: {
			auto puzzle = obj["puzzle"];
			if (puzzle.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing puzzle for start_puzzle change.\n");
			}
			// param可选：剧情脚本传给小游戏的启动参数(表达式)，缺省为空串
			auto param = obj["param"];
			change = new StartPuzzleChange(puzzle.AsString(), param.IsNull() ? string() : param.AsString());
			break;
		}
		case ChangeKind::OpenShop: {
			change = new OpenShopChange();
			break;
		}
		case ChangeKind::PayWage: {
			auto amount = obj["amount"];
			if (amount.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing amount for pay_wage change.\n");
			}
			change = new PayWageChange(amount.AsString());
			break;
		}
		case ChangeKind::HireNpc: {
			if (obj["name"].IsNull() || obj["workplace"].IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or workplace for hire_npc change.\n");
			}
			change = new HireNpcChange(obj["name"].AsString(), obj["workplace"].AsString());
			break;
		}
		case ChangeKind::TransferMoney: {
			// from/to是账户种类字面量，写错了载入时就报错；from_name/to_name省略=空(市民=玩家当前操控的市民)。
			const string from = obj["from"].AsString();
			const string to = obj["to"].AsString();
			Holder::Kind holderKind;
			if (!FindHolderKind(from, holderKind) || !FindHolderKind(to, holderKind)) {
				THROW_EXCEPTION(DataException, "Unknown from/to for transfer_money change (citizen/organization/government/outside).\n");
			}
			if (obj["amount"].IsNull()) {
				THROW_EXCEPTION(DataException, "Missing amount for transfer_money change.\n");
			}
			change = new TransferMoneyChange(from, obj["from_name"].AsString(), to, obj["to_name"].AsString(), obj["amount"].AsString());
			break;
		}
		case ChangeKind::EnterVehicle: {
			auto vehicle = obj["vehicle"];
			if (vehicle.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing vehicle for enter_vehicle change.\n");
			}
			change = new EnterVehicleChange(vehicle.AsString());
			break;
		}
		case ChangeKind::VehicleCommand: {
			auto vehicle = obj["vehicle"];
			auto command = obj["command"];
			if (vehicle.IsNull() || command.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing vehicle or command for vehicle_command change.\n");
			}
			change = new VehicleCommandChange(vehicle.AsString(), command.AsString());
			break;
		}
		case ChangeKind::VehicleNavigate: {
			auto vehicle = obj["vehicle"];
			auto destination = obj["destination"];
			if (vehicle.IsNull() || destination.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing vehicle or destination for vehicle_navigate change.\n");
			}
			change = new VehicleNavigateChange(vehicle.AsString(), destination.AsString());
			break;
		}
		case ChangeKind::ShowRoute: {
			auto target = obj["name"];
			if (target.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for show_route change.\n");
			}
			change = new ShowRouteChange(target.AsString());
			break;
		}
		case ChangeKind::VisualizeNavigation: {
			auto address = obj["address"];
			if (address.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing address for visualize_navigation change.\n");
			}
			change = new VisualizeNavigationChange(address.AsString());
			break;
		}
		case ChangeKind::BoardVehicle: {
			auto vehicle = obj["vehicle"];
			if (vehicle.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing vehicle for board_vehicle change.\n");
			}
			change = new BoardVehicleChange(vehicle.AsString());
			break;
		}
		case ChangeKind::LeaveVehicle: {
			auto vehicle = obj["vehicle"];
			if (vehicle.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing vehicle for leave_vehicle change.\n");
			}
			change = new LeaveVehicleChange(vehicle.AsString());
			break;
		}
		case ChangeKind::ForceLeave: {
			// vehicle可以省略(留空=玩家当前所在的任何载具)，见ForceLeaveChange。
			auto vehicle = obj["vehicle"];
			change = new ForceLeaveChange(vehicle.IsNull() ? string() : vehicle.AsString());
			break;
		}
		case ChangeKind::SetDoor: {
			// access可以写JSON布尔(true/false)，也可以写字符串表达式——AsString()把JSON布尔转成
			// "true"/"false"，执行时统一按布尔表达式求值。
			auto name = obj["name"];
			auto access = obj["access"];
			if (name.IsNull() || access.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or access for set_door change.\n");
			}
			change = new SetDoorChange(name.AsString(), access.AsString());
			break;
		}
		case ChangeKind::GlobalMessage: {
			auto message = obj["message"];
			if (message.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing message for global_message change.\n");
			}
			// category可选：接收方的脚本类别，逗号分隔多个(main/organization/job/citizen/vehicle/door/elevator/building/room/zone/asset)，
			// 缺省=所有脚本都收。写错的类别直接报错。
			auto category = obj["category"];
			string categoryText = category.IsNull() ? string() : category.AsString();
			{
				static const char* const kCategories[] = { "main", "organization", "job", "citizen", "vehicle", "door",
					"elevator", "building", "room", "zone", "asset" };
				size_t start = 0;
				while (!categoryText.empty() && start <= categoryText.size()) {
					size_t comma = categoryText.find(',', start);
					string item = categoryText.substr(start, comma == string::npos ? string::npos : comma - start);
					bool known = false;
					for (const char* candidate : kCategories) known |= (item == candidate);
					if (!known) {
						THROW_EXCEPTION(DataException, "Unknown category for global_message change (main/organization/job/citizen/vehicle/door/elevator/building/room/zone/asset, comma separated).\n");
					}
					if (comma == string::npos) break;
					start = comma + 1;
				}
			}
			change = new GlobalMessageChange(message.AsString(), categoryText);
			break;
		}
		case ChangeKind::ChangeWeather: {
			// weather是表达式，求值结果是天气名cloudy/rain/snow；intensity也是表达式，结果是0~1的强度，可以不写(按0.5)。
			auto weather = obj["weather"];
			if (weather.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing weather for change_weather change.\n");
			}
			change = new ChangeWeatherChange(weather.AsString(), obj["intensity"].IsNull() ? string() : obj["intensity"].AsString());
			break;
		}
		case ChangeKind::ChangeWind: {
			// intensity是表达式，求值结果是0~1的风力。
			auto intensity = obj["intensity"];
			if (intensity.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing intensity for change_wind change.\n");
			}
			change = new ChangeWindChange(intensity.AsString());
			break;
		}
		case ChangeKind::ForRange: {
			// {"var","from","to","step"(可选，默认1),"until"(可选，提前结束条件),"do":[changes]}，含两端；
			// 循环变量和until的求值时机见AForeverFrameworkActor::ApplyChange的for_range分支。
			auto var = obj["var"];
			auto from = obj["from"];
			auto to = obj["to"];
			if (var.IsNull() || from.IsNull() || to.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing var, from or to for for_range change.\n");
			}
			vector<const Change*> nested;
			for (Change* child : BuildChanges(obj["do"])) nested.push_back(child);
			auto* forRange = new ForRangeChange(var.AsString(), from.AsString(), to.AsString(), obj["step"].AsString(), move(nested));
			forRange->SetUntil(obj["until"].AsString());
			change = forRange;
			break;
		}
		case ChangeKind::PickAsset: {
			// asset可以省略(=执行这个Change的脚本所属的资产)。
			change = new PickAssetChange(obj["asset"].AsString());
			break;
		}
		case ChangeKind::SpawnEffect: {
			// effect/scale/asset/position/normal都可以省略：不生成特效、缩放1、执行这个Change的脚本所属的资产的位置、朝上。
			change = new SpawnEffectChange(obj["effect"].AsString(), obj["scale"].AsString(), obj["asset"].AsString(),
				obj["position"].AsString(), obj["normal"].AsString());
			break;
		}
		case ChangeKind::OpenWidget: {
			// modal可以省略(=独占)。
			if (obj["widget"].IsNull()) {
				THROW_EXCEPTION(DataException, "Missing widget for open_widget change.\n");
			}
			change = new OpenWidgetChange(obj["widget"].AsString(), obj["modal"].AsString());
			break;
		}
		case ChangeKind::CloseWidget: {
			if (obj["widget"].IsNull()) {
				THROW_EXCEPTION(DataException, "Missing widget for close_widget change.\n");
			}
			change = new CloseWidgetChange(obj["widget"].AsString());
			break;
		}
		case ChangeKind::GrantVehicle: {
			if (obj["category"].IsNull()) {
				THROW_EXCEPTION(DataException, "Missing category for grant_vehicle change.\n");
			}
			change = new GrantVehicleChange(obj["category"].AsString());
			break;
		}
		case ChangeKind::SoundEffect: {
			// position/asset/volume/pitch都可以省略：执行脚本所属资产的位置、音量和音调倍率1。
			change = new SoundEffectChange(obj["sound"].AsString(), obj["position"].AsString(), obj["asset"].AsString(),
				obj["volume"].AsString(), obj["pitch"].AsString());
			break;
		}
		case ChangeKind::Music: {
			// asset只有play要、loop默认不循环、position只有seek要，见Core/player/music.md。
			change = new MusicChange(obj["track"].AsString(), obj["op"].AsString(), obj["asset"].AsString(),
				obj["loop"].AsString(), obj["position"].AsString());
			break;
		}
		case ChangeKind::SpawnActor: {
			// direction/scale/speed/lifetime/animPath可以省略：不旋转、缩放1、用蓝图里的初速度、不限存活时间、静止。
			change = new SpawnActorChange(obj["assetPath"].AsString(), obj["position"].AsString(), obj["direction"].AsString(),
				obj["scale"].AsString(), obj["speed"].AsString(), obj["lifetime"].AsString(), obj["animPath"].AsString());
			break;
		}
		case ChangeKind::SingleDamage: {
			// source/weapon/part只用于击杀信息，可以省略。
			change = new SingleDamageChange(obj["target"].AsString(), obj["damage"].AsString(), obj["source"].AsString(),
				obj["weapon"].AsString(), obj["part"].AsString());
			break;
		}
		case ChangeKind::PlayerSleep: {
			// hour可选：省略=按玩家操控的市民的清醒度算要睡多久(还不困就不睡)；给了就睡那么多游戏小时(表达式)。
			change = new PlayerSleepChange(obj["hour"].AsString());
			break;
		}
		case ChangeKind::SatisfyService: {
			// target省略=玩家当前操控的市民。
			change = new SatisfyServiceChange(obj["target"].AsString(), obj["category"].AsString(), obj["count"].AsString());
			break;
		}
		case ChangeKind::AreaDamage: {
			// position省略=执行脚本所属资产的位置；occlusion省略=false；power省略=1。
			change = new AreaDamageChange(obj["position"].AsString(), obj["radius"].AsString(), obj["damage"].AsString(),
				obj["occlusion"].AsString(), obj["power"].AsString(), obj["source"].AsString(), obj["weapon"].AsString());
			break;
		}
		case ChangeKind::DestroyAsset: {
			// asset可以省略(=执行这个Change的脚本所属的资产)。
			change = new DestroyAssetChange(obj["asset"].AsString());
			break;
		}
		case ChangeKind::GrantAsset:
		case ChangeKind::DeductAsset:
		case ChangeKind::DropAsset: {
			// JSON里的"type"已经是Change类型本身，资产类型的字段叫asset_type。
			auto assetType = obj["asset_type"];
			if (assetType.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing asset_type for " + type + " change.\n");
			}
			// count可以省略(=1)。
			string count = obj["count"].AsString();
			if (kind == ChangeKind::GrantAsset) change = new GrantAssetChange(assetType.AsString(), count, obj["slot"].AsString()); // slot可以省略
			else if (kind == ChangeKind::DeductAsset) change = new DeductAssetChange(assetType.AsString(), count);
			else change = new DropAssetChange(assetType.AsString(), count);
			break;
		}
		case ChangeKind::NPCRevive: {
			auto name = obj["name"];
			if (name.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for npc_revive change.\n");
			}
			// health可以省略(=满血)。
			change = new NPCReviveChange(name.AsString(), obj["health"].AsString());
			break;
		}
		case ChangeKind::NPCTeleport: {
			auto name = obj["name"];
			auto destination = obj["destination"];
			if (name.IsNull() || destination.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or destination for npc_teleport change.\n");
			}
			change = new NPCTeleportChange(name.AsString(), destination.AsString());
			break;
		}
		case ChangeKind::RemoveNpc: {
			auto name = obj["name"];
			if (name.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for remove_npc change.\n");
			}
			change = new RemoveNpcChange(name.AsString(), obj["inherit"].AsString()); // inherit省略=false
			break;
		}
		case ChangeKind::TeleportPlayer: {
			auto destination = obj["destination"];
			if (destination.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing destination for teleport_player change.\n");
			}
			change = new TeleportPlayerChange(destination.AsString());
			break;
		}
		case ChangeKind::SpawnNpc: {
			auto name = obj["name"];
			auto gender = obj["gender"];
			auto birthday = obj["birthday"];
			// gender、birthday可以不写：不写就用日程mod声明的，见story.md"spawn_npc"。
			if (name.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for spawn_npc change.\n");
			}
			vector<string> jobs;
			for (auto job : obj["jobs"]) jobs.push_back(job.AsString());
			// 其余字段都可选；哪些真正生效见story.md"spawn_npc"。
			change = new SpawnNpcChange(obj["avatar"].AsString(), name.AsString(), gender.AsString(), birthday.AsString(),
				obj["height"].AsString(), obj["weight"].AsString(), obj["nick"].AsString(), obj["deposit"].AsString(),
				obj["phone"].AsString(), obj["home"].AsString(), jobs, obj["scheduler"].AsString(), obj["simulation"].AsString(),
				obj["exclusive"].AsString());
			break;
		}
		case ChangeKind::CreateTimer: {
			auto name = obj["name"];
			auto time = obj["time"];
			if (name.IsNull() || time.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or time for create_timer change.\n");
			}
			// category/label可以省略：省略时计时器归创建它的脚本自己，见story.md"计时器"一节。
			// mode省略=absolute，可选absolute/relative/real/next，见CreateTimerChange::SetMode。
			change = new CreateTimerChange(name.AsString(), time.AsString(), obj["category"].AsString(), obj["label"].AsString(),
				obj["mode"].AsString());
			break;
		}
		case ChangeKind::JumpTime: {
			auto time = obj["time"];
			if (time.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing time for jump_time change.\n");
			}
			// mode同create_timer(absolute/relative/next，不支持real)，省略=absolute。
			change = new JumpTimeChange(time.AsString(), obj["mode"].AsString());
			break;
		}
		case ChangeKind::RemoveTimer: {
			auto name = obj["name"];
			if (name.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for remove_timer change.\n");
			}
			change = new RemoveTimerChange(name.AsString());
			break;
		}
		case ChangeKind::LaunchElevator: {
			auto building = obj["building"];
			auto elevator = obj["elevator"];
			auto command = obj["command"];
			// floor可选：给了就直接按层号发车，否则解析command文字；两个都没给才报错。
			auto floor = obj["floor"];
			if (elevator.IsNull() || (command.IsNull() && floor.IsNull())) {
				THROW_EXCEPTION(DataException, "Missing elevator, or both command and floor, for launch_elevator change.\n");
			}
			change = new LaunchElevatorChange(building.AsString(), elevator.AsString(),
				command.IsNull() ? string() : command.AsString(), floor.IsNull() ? string() : floor.AsString());
			break;
		}
		case ChangeKind::RemoveOption: {
			auto name = obj["name"];
			auto option = obj["option"];
			if (name.IsNull() || option.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or option for remove_option change.\n");
			}
			// category可选：citizen/vehicle/door/elevator/asset，指定后只有对应的域去找目标，不指定就每个域各试一遍(慢)。
			auto category = obj["category"];
			string categoryText = category.IsNull() ? string() : category.AsString();
			if (!categoryText.empty() && categoryText != "citizen" && categoryText != "vehicle" && categoryText != "door"
				&& categoryText != "elevator" && categoryText != "asset") {
				THROW_EXCEPTION(DataException, "Unknown category for remove_option change (citizen/vehicle/door/elevator/asset).\n");
			}
			change = new RemoveOptionChange(name.AsString(), option.AsString(), categoryText);
			break;
		}
		case ChangeKind::NPCNavigate: {
			auto name = obj["name"];
			auto destination = obj["destination"];
			if (name.IsNull() || destination.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or destination for npc_navigate change.\n");
			}
			// speed可省略(空=1.0)：走路速度倍率表达式，载入时检查语法。
			string speed = obj["speed"].AsString();
			{
				Expression checker;
				if (!speed.empty() && !checker.Parse(speed)) {
					THROW_EXCEPTION(DataException, "Invalid expression \"" + speed + "\" in speed of npc_navigate change.\n");
				}
			}
			change = new NPCNavigateChange(name.AsString(), destination.AsString(), move(speed));
			break;
		}
		case ChangeKind::CitizenFlee: {
			auto name = obj["name"];
			auto from = obj["from"];
			if (name.IsNull() || from.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or from for citizen_flee change.\n");
			}
			change = new CitizenFleeChange(name.AsString(), from.AsString());
			break;
		}
		case ChangeKind::SendSms: {
			auto from = obj["from"];
			auto to = obj["to"];
			if (from.IsNull() || to.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing from or to for send_sms change.\n");
			}
			// options是JSON数组，每一项各自是一个表达式(求值结果是选项文字)，载入时就检查语法。
			vector<string> options;
			for (auto option : obj["options"]) {
				string source = option.AsString();
				Expression checker;
				if (source.empty() || !checker.Parse(source)) {
					THROW_EXCEPTION(DataException, "Invalid expression \"" + source + "\" in options of send_sms change.\n");
				}
				options.push_back(move(source));
			}
			change = new SendSmsChange(from.AsString(), to.AsString(), obj["content"].AsString(), move(options), obj["label"].AsString());
			break;
		}
		case ChangeKind::AssignTask: {
			auto destination = obj["destination"];
			if (destination.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing destination for assign_task change.\n");
			}
			// task/vehicles/worker都可省略：task空=无标签，vehicles空=只走路，worker空=自动挑闲置员工。
			// vehicles是JSON数组，每一项各自是一个表达式(求值结果是载具category，空串=走路)，载入时就检查语法，写错立刻报错。
			vector<string> vehicles;
			for (auto vehicle : obj["vehicles"]) {
				string source = vehicle.AsString();
				Expression checker;
				if (!source.empty() && !checker.Parse(source)) {
					THROW_EXCEPTION(DataException, "Invalid expression \"" + source + "\" in vehicles of assign_task change.\n");
				}
				vehicles.push_back(move(source));
			}
			string speed = obj["speed"].AsString();
			{
				Expression checker;
				if (!speed.empty() && !checker.Parse(speed)) {
					THROW_EXCEPTION(DataException, "Invalid expression \"" + speed + "\" in speed of assign_task change.\n");
				}
			}
			change = new AssignTaskChange(obj["task"].AsString(), destination.AsString(), move(vehicles), obj["worker"].AsString(), move(speed));
			break;
		}
		case ChangeKind::ChangeControl: {
			auto name = obj["name"];
			if (name.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name for change_control change.\n");
			}
			change = new ChangeControlChange(name.AsString());
			break;
		}
		case ChangeKind::RecordObject: {
			// {"object":"zone|building|room","kind":mod type(可空),"policy":"first|random"(可空),"variable":结果变量}，
			// 见Map::ApplyChange。
			auto object = obj["object"];
			auto variable = obj["variable"];
			if (object.IsNull() || variable.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing object or variable for record_object change.\n");
			}
			change = new RecordObjectChange(object.AsString(), obj["kind"].AsString(), obj["policy"].AsString(), variable.AsString());
			break;
		}
		case ChangeKind::RegisterDoor: {
			auto name = obj["name"];
			auto citizen = obj["citizen"];
			if (name.IsNull() || citizen.IsNull()) {
				THROW_EXCEPTION(DataException, "Missing name or citizen for register_door change.\n");
			}
			// pass省略时按true(允许通过)。
			change = new RegisterDoorChange(name.AsString(), citizen.AsString(), obj["pass"].AsString());
			break;
		}
		case ChangeKind::RequestGet:
		case ChangeKind::RequestPost: {
			// {"request": 请求类型字面量, "params": 参数对象(可省略，字符串叶子是表达式), "variable": 接收变量(可省略)}，
			// 见change.md"request_get / request_post"。请求类型和方法在载入时就对照路由表检查，写错不用等到运行时才拿到404/405。
			bool isPost = kind == ChangeKind::RequestPost;
			string request = obj["request"].AsString();
			if (request.empty()) {
				THROW_EXCEPTION(DataException, "Missing request for " + type + " change.\n");
			}
			static const vector<string> getTypes = RequestImplement::GetTypes();
			static const vector<string> postTypes = RequestImplement::PostTypes();
			const vector<string>& own = isPost ? postTypes : getTypes;
			const vector<string>& other = isPost ? getTypes : postTypes;
			if (find(own.begin(), own.end(), request) == own.end()) {
				bool wrongMethod = find(other.begin(), other.end(), request) != other.end();
				THROW_EXCEPTION(DataException, (wrongMethod ? "Request \"" + request + "\" does not support " + type
					: "Unknown request type \"" + request + "\" in " + type) + " change.\n");
			}
			string params;
			auto paramsValue = obj["params"];
			if (!paramsValue.IsNull()) {
				if (!paramsValue.IsObject()) {
					THROW_EXCEPTION(DataException, "params of " + type + " change must be an object.\n");
				}
				// 每个字符串叶子都是表达式，载入时就检查语法。
				function<void(const JsonValue&)> check = [&](const JsonValue& value) {
					if (value.IsObject()) {
						for (const string& member : value.GetMembers()) check(value[member]);
					}
					else if (value.IsArray()) {
						for (unsigned int i = 0; i < value.size(); i++) check(value[i]);
					}
					else if (value.IsString()) {
						string source = value.AsString();
						Expression checker;
						if (!source.empty() && !checker.Parse(source)) {
							THROW_EXCEPTION(DataException, "Invalid expression \"" + source + "\" in params of " + type + " change.\n");
						}
					}
				};
				check(paramsValue);
				params = paramsValue.WriteCompact();
			}
			string variable = obj["variable"].AsString();
			if (isPost) change = new RequestPostChange(move(request), move(params), move(variable));
			else change = new RequestGetChange(move(request), move(params), move(variable));
			break;
		}
		default: {
			// 每个种类都有解析分支；走到这里说明新加了ChangeKind却忘了在这里加case(见change.md"新增一种Change")。
			THROW_EXCEPTION(InternalException, "Change type has no JSON branch: " + type + ".\n");
		}
		}

		change->SetCondition(obj["condition"].AsString());
		changes.push_back(change);
	}

	guard.released = true;
	return changes;
}

vector<Dialog*> Script::BuildDialogs(const JsonValue& root) {
	vector<Dialog*> dialogs;
	// 解析中途抛异常时释放已经new出的Dialog(连同已经加进去的分支段嵌套内容，见Dialog::~Dialog)。
	DeleteOnThrow<Dialog> guard{ dialogs };

	for (auto obj : root) {
		Dialog* dialog = new Dialog();
		dialogs.push_back(dialog);

		dialog->SetCondition(obj["condition"].AsString());
		// record(可选，JSON字面量true/false，默认true)：进不进对话历史，和外层逐层取"与"，见Dependence/story/dialog.md"历史记录"。
		dialog->SetRecord(obj["record"].IsNull() ? true : obj["record"].AsBool());

		for (auto section : obj["list"]) {
			if (section.IsObject()) {
				// background(秒，可选)：大于0时是后台对话，见Dependence/story/dialog.h Section。
				float background = section["background"].IsNull() ? 0.f : section["background"].AsFloat();
				// interrupt(可选，JSON字面量true/false)：打断排队直接显示，见Dependence/story/dialog.md。
				bool interrupt = section["interrupt"].IsNull() ? false : section["interrupt"].AsBool();
				bool record = section["record"].IsNull() ? true : section["record"].AsBool();
				// label/voice可选，不写=空(没有标签/语音)。
				dialog->AddDialog(section["speaker"].AsString(), section["content"].AsString(),
					section["label"].AsString(), section["voice"].AsString(), background, interrupt, record);
			}
			else if (section.IsArray()) {
				vector<Option> options;
				OptionsGuard optionsGuard{ options };
				for (auto item : section) {
					// 分支选项嵌套的dialogs/changes直接new出本体交给Option引用——这些嵌套本体
					// 不在Milestone的顶层列表里，由包含该分支段的Dialog析构时释放，见dialog.md。
					// 交给Dialog之前由上面的optionsGuard托管；还没进options的这一个选项由下面两个guard托管。
					vector<Change*> nestedChanges = BuildChanges(item["changes"]);
					DeleteOnThrow<Change> changesGuard{ nestedChanges };
					vector<Dialog*> nestedDialogs = BuildDialogs(item["dialogs"]);
					DeleteOnThrow<Dialog> dialogsGuard{ nestedDialogs };
					options.emplace_back(item["condition"].AsString(), item["option"].AsString(),
						nestedDialogs, vector<const Change*>(nestedChanges.begin(), nestedChanges.end()),
						item["record"].IsNull() ? true : item["record"].AsBool());
					changesGuard.released = dialogsGuard.released = true;
				}
				dialog->AddDialog(options);
				optionsGuard.released = true;
			}
		}
	}

	guard.released = true;
	return dialogs;
}

vector<string> Script::BuildSubsequences(const JsonValue& root) {
	vector<string> subsequences;
	for (auto obj : root) {
		subsequences.push_back(obj.AsString());
	}
	return subsequences;
}

Script* MakeScript(ScriptFactory* factory, const string& scriptModName, const vector<string>& milestoneNames) {
	if (!factory) return nullptr;
	if (scriptModName.empty() && milestoneNames.empty()) return nullptr;
	auto script = make_unique<Script>(factory, scriptModName); // scriptModName为空=没有ScriptMod
	for (const string& milestoneName : milestoneNames) {
		script->ReadMilestones(Config::GetScriptPath(milestoneName));
	}
	return script.release();
}


using namespace std;

namespace {
	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}

	// ValueType = variant<int, double, bool, string>：类型下标 + 值。
	void WriteValue(const ValueType& value, ByteWriter& w) {
		w.U8(static_cast<uint8_t>(value.index()));
		switch (value.index()) {
		case 0: w.I32(get<int>(value)); break;
		case 1: w.F64(get<double>(value)); break;
		case 2: w.U8(get<bool>(value) ? 1 : 0); break;
		default: w.Str(get<string>(value)); break;
		}
	}
	ValueType ReadValue(ByteReader& r) {
		switch (r.U8()) {
		case 0: return ValueType(r.I32());
		case 1: return ValueType(r.F64());
		case 2: return ValueType(r.U8() != 0);
		default: return ValueType(r.Str());
		}
	}
}

vector<pair<string, Script*>> ScriptSaveCodec::CollectScripts(Map* map, Populace* populace,
	Society* society, Traffic* traffic, Story* story, Player* player) {
	vector<pair<string, Script*>> scripts;
	// 资产(含容器内容)按名字做键，名字全局唯一。
	auto addAssetScripts = [&](auto&& self, Asset* asset) -> void {
		if (!asset) return;
		if (asset->GetScript()) scripts.emplace_back("asset:" + asset->GetName(), asset->GetScript());
		for (auto& [childName, child] : asset->GetContents()) self(self, child);
	};
	if (player) {
		for (Asset* slot : { player->GetLeftHand(), player->GetRightHand(), player->GetBackPack(),
			player->GetLeftShoulder(), player->GetRightShoulder() }) {
			addAssetScripts(addAssetScripts, slot);
		}
		for (auto& [name, world] : player->GetWorldAssets()) addAssetScripts(addAssetScripts, world.asset);
	}
	if (story) {
		if (story->GetMainScript()) scripts.emplace_back("story.main", story->GetMainScript());
		if (story->GetSystemScript()) scripts.emplace_back("story.system", story->GetSystemScript());
		if (story->GetGlobalScript()) scripts.emplace_back("story.global", story->GetGlobalScript());
	}
	if (map) {
		for (Door* door : map->GetAllDoors()) {
			if (door && door->GetScript()) scripts.emplace_back("door:" + door->GetId(), door->GetScript());
		}
		for (auto& [name, building] : map->GetBuildings()) {
			if (!building) continue;
			for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
				if (cabin && cabin->GetScript()) scripts.emplace_back("elevator_cabin:" + cabin->GetInteractName(), cabin->GetScript());
			}
			for (ElevatorFront* front : building->GetElevatorFronts()) {
				if (front && front->GetScript()) scripts.emplace_back("elevator_front:" + front->GetInteractName(), front->GetScript());
			}
			if (building->GetScript()) scripts.emplace_back("building:" + name, building->GetScript());
			for (Room* room : building->GetRooms()) {
				if (room && room->GetScript()) scripts.emplace_back("room:" + room->GetAddress(), room->GetScript());
			}
		}
		for (auto& [name, zone] : map->GetZones()) {
			if (zone && zone->GetScript()) scripts.emplace_back("zone:" + name, zone->GetScript());
		}
		for (auto& [buildingName, building] : map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (!room) continue;
				for (auto& [assetName, asset] : room->GetAssets()) addAssetScripts(addAssetScripts, asset);
			}
		}
	}
	if (society) {
		const vector<Organization*>& organizations = society->GetOrganizations();
		for (size_t i = 0; i < organizations.size(); i++) {
			Organization* o = organizations[i];
			if (!o) continue;
			if (o->GetScript()) scripts.emplace_back("org:" + to_string(i), o->GetScript());
			const vector<Job*>& jobs = o->GetJobs();
			for (size_t k = 0; k < jobs.size(); k++) {
				if (jobs[k] && jobs[k]->GetScript()) scripts.emplace_back("job:" + to_string(i) + ":" + to_string(k), jobs[k]->GetScript());
			}
		}
	}
	if (populace) {
		const vector<Citizen*>& citizens = populace->GetCitizens();
		for (size_t i = 0; i < citizens.size(); i++) {
			Scheduler* scheduler = citizens[i] ? citizens[i]->GetScheduler() : nullptr;
			if (scheduler && scheduler->GetScript()) scripts.emplace_back("scheduler:" + to_string(i), scheduler->GetScript());
		}
	}
	if (traffic) {
		for (auto& [name, vehicle] : traffic->GetVehicles()) {
			if (vehicle && vehicle->GetScript()) scripts.emplace_back("vehicle:" + name, vehicle->GetScript());
		}
	}
	sort(scripts.begin(), scripts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	return scripts;
}

void ScriptSaveCodec::Save(const SaveWorld& world, SaveArchive& archive) {
	vector<pair<string, Script*>> scripts = CollectScripts(const_cast<Map*>(world.map), const_cast<Populace*>(world.populace),
		const_cast<Society*>(world.society), const_cast<Traffic*>(world.traffic), const_cast<Story*>(world.story),
		const_cast<Player*>(world.player));

	ByteWriter w;
	w.U32(static_cast<uint32_t>(scripts.size()));
	for (auto& [key, script] : scripts) {
		w.Str(key);
		w.Str(script->type);
		SaveRefs::WriteModState(script->mod, w);

		vector<string> milestoneNames;
		unordered_map<const MilestoneNode*, string> nodeNames;
		for (auto& [name, node] : script->milestones) {
			milestoneNames.push_back(name);
			nodeNames[&node] = name;
		}
		sort(milestoneNames.begin(), milestoneNames.end());
		w.U32(static_cast<uint32_t>(milestoneNames.size()));
		for (const string& name : milestoneNames) {
			w.Str(name);
			w.I32(script->milestones.at(name).premise);
		}

		w.U32(static_cast<uint32_t>(script->actives.size()));
		for (const MilestoneNode* node : script->actives) {
			auto it = nodeNames.find(node);
			w.Str(it != nodeNames.end() ? it->second : string());
		}

		vector<string> variableNames;
		for (auto& [name, value] : script->variables) variableNames.push_back(name);
		sort(variableNames.begin(), variableNames.end());
		w.U32(static_cast<uint32_t>(variableNames.size()));
		for (const string& name : variableNames) {
			w.Str(name);
			WriteValue(script->variables.at(name), w);
		}
	}

	// 计时器(Story::timers)：名称、归属脚本键、到时时刻。
	const Story* story = world.story;
	const vector<StoryTimer> savedTimers = story ? story->GetTimers() : vector<StoryTimer>();
	w.U32(static_cast<uint32_t>(savedTimers.size()));
	if (story) {
		for (const StoryTimer& timer : savedTimers) {
			w.Str(timer.name);
			w.Str(timer.ownerKey);
			const Time& t = timer.target;
			w.I32(t.GetYear()); w.I32(t.GetMonth()); w.I32(t.GetDay());
			w.I32(t.GetHour()); w.I32(t.GetMinute()); w.I32(t.GetSecond()); w.I32(t.GetMillisecond());
			w.U8(timer.realTime ? 1 : 0);
			w.F32(static_cast<float>(timer.remaining));
		}
	}

	// 对话历史(Story::dialogHistory)，见dialog_history.md。没有Story时写一份空的，读档格式不变。
	if (story) story->GetDialogHistory().Save(w);
	else DialogHistory().Save(w);

	archive.SetBinary(SAVE_SECTION_SCRIPTS, VersionOf(SAVE_SECTION_SCRIPTS), w.Take());
}

bool ScriptSaveCodec::Load(const SaveArchive& archive, Map* map, Populace* populace, Society* society,
	Traffic* traffic, Story* story, string& error, Player* player) {
	const SaveSection* section = archive.Find(SAVE_SECTION_SCRIPTS);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_SCRIPTS "'";
		return false;
	}

	unordered_map<string, Script*> byKey;
	for (auto& [key, script] : CollectScripts(map, populace, society, traffic, story, player)) byKey[key] = script;

	ByteReader r(section->data);
	int missing = 0;
	uint32_t count = r.U32();
	for (uint32_t i = 0; i < count && !r.Failed(); i++) {
		string key = r.Str();
		string type = r.Str();
		int stateVersion = r.I32();
		string stateText = r.Str();
		vector<pair<string, int>> premises(r.U32());
		for (auto& [name, premise] : premises) { name = r.Str(); premise = r.I32(); }
		vector<string> actives(r.U32());
		for (string& name : actives) name = r.Str();
		vector<pair<string, ValueType>> variables;
		uint32_t variableCount = r.U32();
		for (uint32_t k = 0; k < variableCount && !r.Failed(); k++) {
			string name = r.Str();
			variables.emplace_back(name, ReadValue(r));
		}
		if (r.Failed()) break;

		auto it = byKey.find(key);
		Script* script = it != byKey.end() ? it->second : nullptr;
		// 持有者不在了，或者它现在用的ScriptMod类型和存档时不同(mod配置变了)，这条状态没法套用。
		if (!script || script->type != type) {
			missing++;
			continue;
		}

		if (script->mod && !stateText.empty()) {
			JsonValue root;
			JsonReader reader;
			if (reader.Parse(stateText, root, false)) {
				JsonStateReader stateReader(root, stateVersion);
				MOD_CALL(script->mod, script->mod->LoadState(stateReader));
			}
		}
		for (auto& [name, premise] : premises) {
			auto node = script->milestones.find(name);
			if (node != script->milestones.end()) node->second.premise = premise;
		}
		script->actives.clear();
		for (const string& name : actives) {
			auto node = script->milestones.find(name);
			if (node != script->milestones.end()) script->actives.push_back(&node->second);
		}
		script->variables.clear();
		for (auto& [name, value] : variables) script->variables[name] = value;
	}

	// 计时器。读档时归属脚本可能已经不在了，留着也无妨：到时按键查不到就丢弃。
	if (!r.Failed() && story) {
		story->ClearTimers();
		uint32_t timerCount = r.U32();
		for (uint32_t k = 0; k < timerCount && !r.Failed(); k++) {
			StoryTimer timer;
			timer.name = r.Str();
			timer.ownerKey = r.Str();
			int year = r.I32(), month = r.I32(), day = r.I32();
			int hour = r.I32(), minute = r.I32(), second = r.I32(), millisecond = r.I32();
			timer.realTime = r.U8() != 0;
			timer.remaining = r.F32();
			if (r.Failed()) break;
			timer.target = Time(year, month, day, hour, minute, second, millisecond);
			story->RestoreTimer(timer);
		}
	}

	if (!r.Failed()) {
		if (story) story->GetDialogHistory().Load(r);
		else DialogHistory().Load(r);
	}

	if (r.Failed()) {
		error = "scripts section is truncated";
		return false;
	}
	if (missing > 0) debugf(DebugLevel::Warning, "%d saved script states had no matching script and were skipped.\n", missing);
	return true;
}
