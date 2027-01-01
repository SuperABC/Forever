#include "story/story.h"
#include "populace/citizen.h"

#include <algorithm>

#include "story/event.h"
#include "story/change.h"
#include "common/error.h"
#include "common/utility.h"
#include "common/handle.h"
#include "common/json.h"

#include "common/config.h"
#include "common/registry.h"


using namespace std;

Story::Story() :
	scriptFactory(Registry::Get().GetScriptFactory()) {
}

Story::~Story() {
	// 一局结束：运行时补发game_start的队列关掉清空(之后析构的脚本不会再登记，静态状态不留到下一局)。
	Script::SetStartQueueEnabled(false);
	delete mainScript;
	mainScript = nullptr;
	delete systemScript;
	systemScript = nullptr;
	delete globalScript;
	globalScript = nullptr;
}

void Story::Init() {
	// ScriptModName从config.json的"main_story"字段读，不由Core硬编码。
	string scriptModName = Config::GetMainStoryScriptModName();
	if (scriptModName.empty()) {
		THROW_EXCEPTION(DataException, "No main story script mod configured (main_story is empty).\n");
	}
	if (!scriptFactory.CheckRegistered(scriptModName)) {
		THROW_EXCEPTION(DataException, "main_story script mod \"" + scriptModName + "\" is not registered or not enabled.\n");
	}

	systemScript = new Script(&scriptFactory, scriptModName);
	systemScript->SetRandomSource(true); // $$system.random，见Script::SetRandomSource
	systemScript->SetStableKey("story.system");
	systemScript->SetValue("adult_age", ValueType(kAdultAge)); // 脚本只读的固定成年年龄，和Core C++判断同源
	globalScript = new Script(&scriptFactory, scriptModName);
	globalScript->SetStableKey("story.global");

	mainScript = new Script(&scriptFactory, scriptModName);
	mainScript->SetStableKey("story.main");
	// 主线读取config.json的story_scripts里的全部文件(没有配置就没有主线里程碑)，每个文件的
	// milestones合并进同一个主线Script，见Config::GetMainStoryScriptPaths()。
	for (const string& path : Config::GetMainStoryScriptPaths()) {
		mainScript->ReadMilestones(path);
	}
}

void Story::BroadcastGameStart(const function<void(const vector<ScriptAction>&, const ScriptContext&)>& onActions,
	RequestHandle* request) {
	if (!mainScript) return;

	GameStartEvent event;
	ScriptContext context;
	context.self = mainScript;
	context.system = systemScript;
	context.global = globalScript;
	context.local = &event;

	auto scriptActions = mainScript->MatchEvent(&event, context, request);
	onActions(scriptActions, context);
}

bool Story::ApplyChange(const Change* change, const ScriptContext& context) {
	if (auto setValue = ChangeCast<SetValueChange>(change)) {
		// 只能写self.user.xxx(当前脚本自己的)和没有前缀的全局变量，其余忽略并警告(FindWritableVariable)。
		string key;
		if (Container* target = FindWritableVariable(setValue->GetVariable(), context, key, "set_value")) {
			target->SetValue(key, EvaluateExpression(setValue->GetValue(), context));
		}
		return true;
	}
	if (auto removeValue = ChangeCast<RemoveValueChange>(change)) {
		// set_value的反操作：同一套前缀规则，变量从变量池里整个去掉(之后读到的是"不存在"，不是空值)。
		// recursive为真时它下面的x.a、x[0].b这些展平出来的变量一并去掉(Container::RemoveValue)，省略=只删它自己。
		string key;
		Container* target = FindWritableVariable(removeValue->GetVariable(), context, key, "remove_value");
		const bool recursive = !removeValue->GetRecursive().empty() && EvaluateExpressionBool(removeValue->GetRecursive(), context);
		if (target) target->RemoveValue(key, recursive);
		return true;
	}
	if (auto deactivate = ChangeCast<DeactivateMilestoneChange>(change)) {
		// 只停用执行它的脚本自己的里程碑；之后可以被别的里程碑的subsequences重新激活。
		if (Script* script = dynamic_cast<Script*>(context.self)) script->DeactivateMilestone(deactivate->GetMilestone());
		return true;
	}

	return false;
}

namespace {
	// params里的字符串叶子是表达式：求值后按结果类型换成json标量；数字/布尔叶子原样保留，对象/数组递归。
	JsonValue EvaluateParams(const JsonValue& value, const ScriptContext& context) {
		if (value.IsObject()) {
			JsonValue result(DATA_OBJECT);
			for (const string& member : value.GetMembers()) result[member] = EvaluateParams(value[member], context);
			return result;
		}
		if (value.IsArray()) {
			JsonValue result(DATA_ARRAY);
			for (unsigned int i = 0; i < value.size(); i++) result.append(EvaluateParams(value[i], context));
			return result;
		}
		if (!value.IsString()) return value;
		ValueType evaluated = EvaluateExpression(value.AsString(), context);
		if (holds_alternative<int>(evaluated)) return JsonValue(get<int>(evaluated));
		if (holds_alternative<double>(evaluated)) return JsonValue(get<double>(evaluated));
		if (holds_alternative<bool>(evaluated)) return JsonValue(get<bool>(evaluated));
		return JsonValue(get<string>(evaluated));
	}

	// 请求已经发出：把状态码和展平后的响应写进接收变量，先递归清掉上一次的结果。
	void WriteRequestResult(const string& type, const string& variable, RequestStatus status,
		const ScriptContext& context, RequestHandle& request) {
		if (variable.empty()) return;
		// 接收变量能写哪些和set_value同一条规则(FindWritableVariable)。
		string key;
		Container* target = FindWritableVariable(variable, context, key, type.c_str());
		if (!target) return;
		// 先清掉上一次的结果(上次5项这次3项，不能留下[3]、[4])，变量本身是状态码，响应体展平在下面。
		target->RemoveValue(key, true);
		target->SetValue(key, ValueType(static_cast<int>(status)));
		FlattenJson(key, request.GetResponse(), [target](const string& name, const ValueType& value) { target->SetValue(name, value); });
	}
}

void Story::ApplyGetRequest(const RequestGetChange& change, const ScriptContext& context, RequestHandle& request) {
	JsonValue params(DATA_OBJECT);
	if (!change.GetParams().empty()) {
		JsonValue source;
		JsonReader reader;
		if (!reader.Parse(change.GetParams(), source) || !source.IsObject()) {
			debugf(DebugLevel::Warning, "%s %s: params is not a JSON object, request skipped.\n",
				change.GetType().c_str(), change.GetRequest().c_str());
			return;
		}
		params = EvaluateParams(source, context);
	}
	RequestStatus status = request.Get(change.GetRequest().c_str(), params);
	WriteRequestResult(change.GetType(), change.GetVariable(), status, context, request);
}

void Story::ApplyPostRequest(const RequestPostChange& change, const ScriptContext& context, RequestHandle& request) {
	JsonValue params(DATA_OBJECT);
	if (!change.GetParams().empty()) {
		JsonValue source;
		JsonReader reader;
		if (!reader.Parse(change.GetParams(), source) || !source.IsObject()) {
			debugf(DebugLevel::Warning, "%s %s: params is not a JSON object, request skipped.\n",
				change.GetType().c_str(), change.GetRequest().c_str());
			return;
		}
		params = EvaluateParams(source, context);
	}
	RequestStatus status = request.Post(change.GetRequest().c_str(), params);
	WriteRequestResult(change.GetType(), change.GetVariable(), status, context, request);
}

void Story::Tick(const Time& currentTime, bool crossedDay, RequestHandle* request) {
	// 占位：Story域目前没有每帧逻辑。
}

Script* Story::GetSystemScript() const {
	return systemScript;
}

Script* Story::GetGlobalScript() const {
	return globalScript;
}

void Story::EraseTimer(const string& name, const string& ownerKey) {
	auto it = timerIndex.find({ name, ownerKey });
	if (it != timerIndex.end()) {
		gameTimers.erase(it->second);
		timerIndex.erase(it);
	}
	realTimers.erase(remove_if(realTimers.begin(), realTimers.end(), [&](const StoryTimer& timer) {
		return timer.name == name && timer.ownerKey == ownerKey;
		}), realTimers.end());
}

void Story::CreateTimer(const string& name, const Time& target, const string& ownerKey) {
	EraseTimer(name, ownerKey);
	StoryTimer timer;
	timer.target = target;
	timer.name = name;
	timer.ownerKey = ownerKey;
	timerIndex[{ name, ownerKey }] = gameTimers.emplace(target, std::move(timer));
}

void Story::CreateRealTimer(const string& name, double seconds, const string& ownerKey) {
	EraseTimer(name, ownerKey);
	StoryTimer timer;
	timer.name = name;
	timer.ownerKey = ownerKey;
	timer.realTime = true;
	timer.remaining = seconds;
	realTimers.push_back(std::move(timer));
}

void Story::AdvanceRealTimers(double deltaSeconds) {
	for (StoryTimer& timer : realTimers) timer.remaining -= deltaSeconds;
}

void Story::RemoveTimer(const string& name, const string& ownerKey) {
	EraseTimer(name, ownerKey);
}

vector<StoryTimer> Story::PopExpiredTimers(const Time& now, size_t maxCount) {
	vector<StoryTimer> expired;
	// 现实时间计时器(要求准时触发的)排在最前面，按剩余时间(越负越早到)，不占maxCount：
	// 整点几千个游戏时间计时器同时到时会把每帧的名额占满，现实计时器排在后面会被饿住好几秒。数量很少，不会造成卡顿。
	vector<StoryTimer> realExpired;
	for (size_t i = 0; i < realTimers.size();) {
		if (realTimers[i].remaining <= 0.0) {
			realExpired.push_back(std::move(realTimers[i]));
			realTimers.erase(realTimers.begin() + i);
		}
		else {
			i++;
		}
	}
	stable_sort(realExpired.begin(), realExpired.end(), [](const StoryTimer& a, const StoryTimer& b) {
		return a.remaining < b.remaining;
		});
	for (StoryTimer& timer : realExpired) expired.push_back(std::move(timer));
	// 游戏时间计时器已按到时时刻排好，只弹队首；同一时刻的保持创建先后。
	size_t gameCount = 0;
	while (gameCount < maxCount && !gameTimers.empty() && gameTimers.begin()->first <= now) {
		auto it = gameTimers.begin();
		timerIndex.erase({ it->second.name, it->second.ownerKey });
		expired.push_back(std::move(it->second));
		gameTimers.erase(it);
		gameCount++;
	}
	return expired;
}

vector<StoryTimer> Story::GetTimers() const {
	vector<StoryTimer> all;
	all.reserve(gameTimers.size() + realTimers.size());
	for (const auto& [target, timer] : gameTimers) all.push_back(timer);
	for (const StoryTimer& timer : realTimers) all.push_back(timer);
	return all;
}

void Story::ClearTimers() {
	gameTimers.clear();
	timerIndex.clear();
	realTimers.clear();
}

void Story::RestoreTimer(const StoryTimer& timer) {
	if (timer.realTime) CreateRealTimer(timer.name, timer.remaining, timer.ownerKey);
	else CreateTimer(timer.name, timer.target, timer.ownerKey);
}

Script* Story::GetMainScript() const {
	return mainScript;
}
