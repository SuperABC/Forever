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

	// 稳定键 -> 活着的Script。键在创建时由持有者直接设定，查找计时器归属/小游戏/短信等不再扫全城脚本。
	unordered_map<string, Script*> stableKeyIndex;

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
	if (!stableKey.empty()) {
		auto it = stableKeyIndex.find(stableKey);
		if (it != stableKeyIndex.end() && it->second == this) stableKeyIndex.erase(it);
	}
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
void Script::SetStableKey(std::string key) const {
	Script* self = const_cast<Script*>(this);
	if (key == stableKey) {
		if (!key.empty()) stableKeyIndex[key] = self;
		return;
	}
	if (!stableKey.empty()) {
		auto it = stableKeyIndex.find(stableKey);
		if (it != stableKeyIndex.end() && it->second == self) stableKeyIndex.erase(it);
	}
	stableKey = std::move(key);
	if (stableKey.empty()) return;
	auto [it, inserted] = stableKeyIndex.emplace(stableKey, self);
	if (!inserted && it->second != self) {
		debugf(DebugLevel::Warning, "Script stable key \"%s\" is used by more than one Script; later one replaces earlier.\n", stableKey.c_str());
		it->second = self;
	}
}

Script* Script::FindByStableKey(const string& key) {
	if (key.empty()) return nullptr;
	auto it = stableKeyIndex.find(key);
	return it != stableKeyIndex.end() ? it->second : nullptr;
}

ScriptMod* Script::GetMod() const {
	return mod;
}

Container* FindWritableVariable(const string& name, const ScriptContext& context, string& outKey, const char* who) {
	static const string userPrefix = "user.";
	switch (ResolveVariableName(ExpandVariableName(name, context), outKey)) {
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
		// name_reserve/global_settings/mod_dependences三个顶层字段——都是纯JSON
		// 数据，字段不存在就保持空，和BuildChanges里各处xxx.IsNull()判断可选字段是同一个
		// 既有约定，见script.md"主线脚本顶层字段"一节。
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
				if (subsequent->premise < 0) continue; // 已经正常drop掉，永久完成
				if (subsequent->premise > 0) {
					subsequent->premise--;
				}
				const bool alreadyActive = find(actives.begin(), actives.end(), subsequent) != actives.end();
				const bool alreadyQueued = find(tmps.begin(), tmps.end(), subsequent) != tmps.end();
				if (subsequent->premise == 0 && !alreadyActive && !alreadyQueued) {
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
				// -1=正常完成并drop，以后父里程碑再触发也不再激活；0=停用(仍可被subsequence重新激活)。
				(*it)->premise = -1;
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
		const string type = obj["type"].AsString();
		EventKind kind;
		if (!FindEventKind(type, kind)) {
			THROW_EXCEPTION(DataException, "Unknown event type: " + type + ".\n");
		}
		Event* event = Event::ParseJson(kind, obj);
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

	// 请求类型要对照Core的路由表校验；这里只校验并取出三个原始字段，Get/Post各自新建自己的Change类。
	static const vector<string> getTypes = RequestImplement::GetTypes();
	static const vector<string> postTypes = RequestImplement::PostTypes();
	auto parseRequest = [](const JsonValue& obj, const string& type, const vector<string>& own,
		const vector<string>& other, string& request, string& params, string& variable) {
		request = obj["request"].AsString();
		if (request.empty()) {
			THROW_EXCEPTION(DataException, "Missing request for " + type + " change.\n");
		}
		if (find(own.begin(), own.end(), request) == own.end()) {
			bool wrongMethod = find(other.begin(), other.end(), request) != other.end();
			THROW_EXCEPTION(DataException, (wrongMethod ? "Request \"" + request + "\" does not support " + type
				: "Unknown request type \"" + request + "\" in " + type) + " change.\n");
		}
		params.clear();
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
		variable = obj["variable"].AsString();
	};

	for (auto obj : root) {
		string type = obj["type"].AsString();
		Change* change = nullptr;

		// 类型名先换成种类(名字表由change.h的FOREVER_CHANGE_LIST展开)，再switch。
		ChangeKind kind;
		if (!FindChangeKind(type, kind)) {
			THROW_EXCEPTION(DataException, "Unknown change type: " + type + ".\n");
		}
		switch (kind) {
		case ChangeKind::ForRange: {
			// {"var","from","to","step"(可选，默认1),"until"(可选，提前结束条件),"do":[changes]}，含两端；
			// do递归调用BuildChanges，子项由ForRangeChange持有并在析构时释放；循环变量和until的求值时机见runtime.cpp。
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
		case ChangeKind::RequestGet: {
			string request, params, variable;
			parseRequest(obj, type, getTypes, postTypes, request, params, variable);
			change = new RequestGetChange(move(request), move(params), move(variable));
			break;
		}
		case ChangeKind::RequestPost: {
			string request, params, variable;
			parseRequest(obj, type, postTypes, getTypes, request, params, variable);
			change = new RequestPostChange(move(request), move(params), move(variable));
			break;
		}
		default:
			// 其余普通Change自己负责字段解析，见change.cpp中的Change::ParseJson和各子类的ParseJson。
			change = Change::ParseJson(kind, obj);
			break;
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
	auto add = [&scripts](string key, Script* script) {
		if (!script) return;
		// 创建时已经设过的键就是权威值；这里只是兜底给读档/旧路径没设到的补上，并保持存档键格式不变。
		if (script->GetStableKey().empty()) script->SetStableKey(key);
		scripts.emplace_back(move(key), script);
	};
	// 资产(含容器内容)按名字做键，名字全局唯一。
	auto addAssetScripts = [&](auto&& self, Asset* asset) -> void {
		if (!asset) return;
		if (asset->GetScript()) add("asset:" + asset->GetName(), asset->GetScript());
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
		if (story->GetMainScript()) add("story.main", story->GetMainScript());
		if (story->GetSystemScript()) add("story.system", story->GetSystemScript());
		if (story->GetGlobalScript()) add("story.global", story->GetGlobalScript());
	}
	if (map) {
		for (Door* door : map->GetAllDoors()) {
			if (door && door->GetScript()) add("door:" + door->GetId(), door->GetScript());
		}
		for (auto& [name, building] : map->GetBuildings()) {
			if (!building) continue;
			for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
				if (cabin && cabin->GetScript()) add("elevator_cabin:" + cabin->GetInteractName(), cabin->GetScript());
			}
			for (ElevatorFront* front : building->GetElevatorFronts()) {
				if (front && front->GetScript()) add("elevator_front:" + front->GetInteractName(), front->GetScript());
			}
			if (building->GetScript()) add("building:" + name, building->GetScript());
			for (Room* room : building->GetRooms()) {
				if (room && room->GetScript()) add("room:" + room->GetAddress(), room->GetScript());
			}
		}
		for (auto& [name, zone] : map->GetZones()) {
			if (zone && zone->GetScript()) add("zone:" + name, zone->GetScript());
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
			if (o->GetScript()) add(OrganizationKey(i), o->GetScript());
			const vector<Job*>& jobs = o->GetJobs();
			for (size_t k = 0; k < jobs.size(); k++) {
				if (jobs[k] && jobs[k]->GetScript()) add(JobKey(i, k), jobs[k]->GetScript());
			}
		}
	}
	if (populace) {
		const vector<Citizen*>& citizens = populace->GetCitizens();
		for (size_t i = 0; i < citizens.size(); i++) {
			Scheduler* scheduler = citizens[i] ? citizens[i]->GetScheduler() : nullptr;
			if (scheduler && scheduler->GetScript()) add(SchedulerKey(i), scheduler->GetScript());
		}
	}
	if (traffic) {
		for (auto& [name, vehicle] : traffic->GetVehicles()) {
			if (vehicle && vehicle->GetScript()) add("vehicle:" + name, vehicle->GetScript());
		}
	}
	sort(scripts.begin(), scripts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	return scripts;
}

void ScriptSaveCodec::AssignStableKeys(Map* map, Populace* populace, Society* society, Traffic* traffic, Story* story,
	Player* player) {
	CollectScripts(map, populace, society, traffic, story, player);
}

string ScriptSaveCodec::OrganizationKey(size_t index) { return "org:" + to_string(index); }
string ScriptSaveCodec::JobKey(size_t organizationIndex, size_t jobIndex) {
	return "job:" + to_string(organizationIndex) + ":" + to_string(jobIndex);
}
string ScriptSaveCodec::SchedulerKey(size_t citizenIndex) { return "scheduler:" + to_string(citizenIndex); }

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
			if (node != script->milestones.end() && find(script->actives.begin(), script->actives.end(), &node->second) == script->actives.end()) {
				script->actives.push_back(&node->second);
			}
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
