#include "story/runtime.h"

#include "story/story.h"
#include "story/event.h"
#include "story/expression.h"
#include "common/implement.h"
#include "common/error.h"
#include "common/utility.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "society/economy.h"
#include "society/settlement.h"
#include "society/emigration.h"
#include "industry/industry.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "populace/scheduler.h"
#include "traffic/traffic.h"
#include "traffic/vehicle.h"
#include "player/player.h"
#include "player/asset.h"
#include "map/map.h"
#include "map/door.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/room.h"
#include "map/cabin.h"
#include "map/front.h"
#include "map/green.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <regex>

using namespace std;

namespace {
	enum ScriptKind : uint32_t {
		KindMain = 1 << 0, KindOrganization = 1 << 1, KindJob = 1 << 2, KindCitizen = 1 << 3, KindVehicle = 1 << 4,
		KindDoor = 1 << 5, KindElevator = 1 << 6, KindBuilding = 1 << 7, KindRoom = 1 << 8, KindZone = 1 << 9,
		KindAsset = 1 << 10, KindAll = 0xFFFFFFFFu
	};

	uint32_t ParseScriptKinds(const string& category) {
		if (category.empty()) return KindAll;
		static const pair<const char*, uint32_t> kNames[] = {
			{ "main", KindMain }, { "organization", KindOrganization }, { "job", KindJob }, { "citizen", KindCitizen },
			{ "vehicle", KindVehicle }, { "door", KindDoor }, { "elevator", KindElevator }, { "building", KindBuilding },
			{ "room", KindRoom }, { "zone", KindZone }, { "asset", KindAsset } };
		uint32_t mask = 0;
		size_t start = 0;
		while (start <= category.size()) {
			size_t comma = category.find(',', start);
			const string item = category.substr(start, comma == string::npos ? string::npos : comma - start);
			for (const auto& [name, bit] : kNames) if (item == name) mask |= bit;
			if (comma == string::npos) break;
			start = comma + 1;
		}
		return mask;
	}

	// 玩家身上(手/肩/背)、estate、地上(worldAssets)、全部房间里的资产，含容器内容，摊平成数组。
	void CollectAllAssets(const WorldDomains& domains, vector<Asset*>& out) {
		auto add = [&](auto&& self, Asset* asset) -> void {
			if (!asset) return;
			out.push_back(asset);
			for (auto& [childName, child] : asset->GetContents()) self(self, child);
		};
		if (Player* player = domains.player) {
			for (Asset* slot : { player->GetLeftHand(), player->GetRightHand(), player->GetBackPack(),
				player->GetLeftShoulder(), player->GetRightShoulder() }) {
				add(add, slot);
			}
			for (auto& [name, world] : player->GetWorldAssets()) add(add, world.asset);
		}
		if (Map* map = domains.map) {
			for (auto& [buildingName, building] : map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (!room) continue;
					for (auto& [assetName, asset] : room->GetAssets()) add(add, asset);
				}
			}
		}
	}

	RequestImplement MakeRequest(const WorldDomains& d) {
		return RequestImplement(d.map, d.populace, d.society, d.story, d.industry, d.traffic, d.player);
	}
}

ScriptRuntime::ScriptRuntime(const WorldDomains& inDomains, ScriptHost& inHost) : domains(inDomains), host(inHost) {
}

void ScriptRuntime::ProcessScriptActions(const vector<ScriptAction>& actions, const ScriptContext& context) {
	// 对话历史分组：同一批动作里同一个milestone的连续几段对话算一组；换了milestone、不是脚本文件里的对话
	// (mod注入的)就另开一组。真正的历史组对象在host里。
	const Milestone* lastMilestone = nullptr;
	bool hasLast = false;
	for (const auto& action : actions) {
		if (auto dialogPtr = get_if<const Dialog*>(&action)) {
			const Milestone* milestone = Script::FindDialogMilestone(*dialogPtr);
			const bool newGroup = !hasLast || !milestone || milestone != lastMilestone;
			lastMilestone = milestone;
			hasLast = true;
			ErrorReport report;
			if (!GuardData([&]() {
				ErrorScope dialogScope(kErrorScopeScript, "dialog");
				host.ShowDialog(*dialogPtr, context, newGroup);
			}, report)) {
				debugf(DebugLevel::Warning, "一段对话无法显示，已跳过：%s\n", report.ToLine().c_str());
			}
		}
		else if (auto changePtr = get_if<const Change*>(&action)) {
			ApplyChange(*changePtr, context);
		}
	}
}

void ScriptRuntime::ApplyChange(const Change* change, const ScriptContext& context) {
	if (!change) return;
	const string& changeType = change->GetType();
	ErrorReport report;
	if (!GuardData([&]() {
		ErrorScope changeScope(kErrorScopeScript, changeType);
		ApplyChangeUnguarded(change, context);
	}, report)) {
		debugf(DebugLevel::Warning, "脚本指令 %s 执行失败，已跳过：%s\n", changeType.c_str(), report.ToLine().c_str());
	}
}

void ScriptRuntime::ApplyChangeUnguarded(const Change* change, const ScriptContext& context) {
	if (!change->GetCondition().empty() && !EvaluateExpressionBool(change->GetCondition(), context)) return;

	switch (change->GetKind()) {
	case ChangeKind::ForRange: {
		auto* forRange = static_cast<const ForRangeChange*>(change);
		constexpr int kMaxForRangeIterations = 1000;
		string key = forRange->GetVar();
		const bool bSelfVar = key.rfind("self.", 0) == 0;
		Container* selfPool = nullptr;
		if (bSelfVar) {
			selfPool = FindWritableVariable(forRange->GetVar(), context, key, "for_range");
			if (!selfPool) return;
		}
		else if (key.rfind("local.", 0) == 0) key = key.substr(6);
		int from = ToInt(EvaluateExpression(forRange->GetFrom(), context));
		int to = ToInt(EvaluateExpression(forRange->GetTo(), context));
		int step = forRange->GetStep().empty() ? 1 : ToInt(EvaluateExpression(forRange->GetStep(), context));
		if (step == 0) step = 1;
		int iterations = 0;
		for (int value = from; step > 0 ? value <= to : value >= to; value += step) {
			if (++iterations > kMaxForRangeIterations) {
				debugf(DebugLevel::Warning, "for_range exceeded %d iterations, truncated.\n", kMaxForRangeIterations);
				break;
			}
			if (bSelfVar) {
				selfPool->SetValue(key, ValueType(value));
				if (!forRange->GetUntil().empty() && EvaluateExpressionBool(forRange->GetUntil(), context)) break;
				for (const Change* child : forRange->GetChanges()) if (child) ApplyChange(child, context);
				continue;
			}
			LocalScope loopLocal{ context.localScope, key, ValueType(value) };
			ScriptContext childContext = context;
			childContext.localScope = &loopLocal;
			if (!forRange->GetUntil().empty() && EvaluateExpressionBool(forRange->GetUntil(), childContext)) break;
			for (const Change* child : forRange->GetChanges()) if (child) ApplyChange(child, childContext);
		}
		return;
	}
	case ChangeKind::GlobalMessage: {
		auto* globalMessage = static_cast<const GlobalMessageChange*>(change);
		BroadcastGlobalMessage(ToString(EvaluateExpression(globalMessage->GetMessage(), context)), globalMessage->GetCategory());
		return;
	}
	case ChangeKind::NPCNavigate: {
		auto* nav = static_cast<const NPCNavigateChange*>(change);
		// 名字/目的地可能是字面量也可能是表达式：先按原样查，查不到再求值后查(同原UE实现)。
		Citizen* citizen = domains.populace ? domains.populace->FindCitizenByName(nav->GetName()) : nullptr;
		if (!citizen && domains.populace) citizen = domains.populace->FindCitizenByName(ToString(EvaluateExpression(nav->GetName(), context)));
		Room* dest = domains.map ? domains.map->LocateRoom(nav->GetDestination()) : nullptr;
		if (!dest && domains.map) dest = domains.map->LocateRoom(ToString(EvaluateExpression(nav->GetDestination(), context)));
		Green* destGreen = nullptr;
		int destCircle = -1;
		if (!dest && domains.map) {
			destGreen = domains.map->LocateGreen(nav->GetDestination(), destCircle);
			if (!destGreen) destGreen = domains.map->LocateGreen(ToString(EvaluateExpression(nav->GetDestination(), context)), destCircle);
			if (destGreen && destCircle < 0) destCircle = 0;
		}
		if (citizen && (dest || destGreen)) {
			const double speed = nav->GetSpeed().empty() ? 1.0 : max(0.0, ToDouble(EvaluateExpression(nav->GetSpeed(), context)));
			citizen->SetWalkSpeedScale(static_cast<float>(speed));
			// UE注入的host优先(原来的异步寻路+表现)；没有覆盖时走Core默认同步实现。
			if (!host.RequestWalk(citizen, dest, destGreen, destCircle)) CoreRequestWalk(citizen, dest, destGreen, destCircle);
		}
		return;
	}
	case ChangeKind::HireNpc: {
		if (domains.society) Economy::ApplyHireNpc(*domains.society, domains.map, domains.populace, domains.player,
			*static_cast<const HireNpcChange*>(change), context);
		return;
	}
	case ChangeKind::TransferMoney: {
		if (domains.society) Economy::ApplyTransferMoney(*domains.society, domains.map, domains.populace, domains.player,
			*static_cast<const TransferMoneyChange*>(change), context);
		return;
	}
	case ChangeKind::RequestGet: {
		RequestImplement request = MakeRequest(domains);
		Story::ApplyGetRequest(*static_cast<const RequestGetChange*>(change), context, request);
		return;
	}
	case ChangeKind::RequestPost: {
		RequestImplement request = MakeRequest(domains);
		Story::ApplyPostRequest(*static_cast<const RequestPostChange*>(change), context, request);
		return;
	}
	case ChangeKind::CreateTimer: {
		ApplyCreateTimer(static_cast<const CreateTimerChange*>(change), context);
		return;
	}
	case ChangeKind::RemoveTimer: {
		ApplyRemoveTimer(static_cast<const RemoveTimerChange*>(change), context);
		return;
	}
	case ChangeKind::PlaceHolder:
		return;
	case ChangeKind::AddOption:
	case ChangeKind::RemoveOption:
		// UE还要刷新场景Actor和交互列表；没有UE时Core各域的ApplyChange就能改选项数据。
		if (host.HandlesEffectChange(change)) { host.ApplyEffectChange(change, context); return; }
		break;

	// 需要UE表现/控制器的，统一从host出去；具体哪一步只有UE能做由host的实现决定。
	case ChangeKind::DebugPrint:
	case ChangeKind::SpawnNpc:
	case ChangeKind::RemoveNpc:
	case ChangeKind::NPCRevive:
	case ChangeKind::NPCTeleport:
	case ChangeKind::AssignTask:
	case ChangeKind::TeleportPlayer:
	case ChangeKind::OpenShop:
	case ChangeKind::StartPuzzle:
	case ChangeKind::PayWage:
	case ChangeKind::EnterVehicle:
	case ChangeKind::ShowRoute:
	case ChangeKind::VisualizeNavigation:
	case ChangeKind::VehicleCommand:
	case ChangeKind::VehicleNavigate:
	case ChangeKind::LeaveVehicle:
	case ChangeKind::BoardVehicle:
	case ChangeKind::ForceLeave:
	case ChangeKind::JumpTime:
	case ChangeKind::PlayerSleep:
	case ChangeKind::ChangeControl:
	case ChangeKind::PickAsset:
	case ChangeKind::GrantAsset:
	case ChangeKind::DeductAsset:
	case ChangeKind::DropAsset:
	case ChangeKind::SpawnEffect:
	case ChangeKind::SoundEffect:
	case ChangeKind::SpawnActor:
	case ChangeKind::DestroyAsset:
	case ChangeKind::SingleDamage:
	case ChangeKind::SatisfyService:
	case ChangeKind::AreaDamage:
	case ChangeKind::CitizenFlee:
	case ChangeKind::SendSms:
	case ChangeKind::OpenWidget:
	case ChangeKind::CloseWidget:
	case ChangeKind::GrantVehicle:
		if (host.HandlesEffectChange(change)) host.ApplyEffectChange(change, context);
		else ApplyCoreEffectChange(change, context);
		return;
	default:
		break;
	}

	// 转发给七个域，谁认识就处理(同一种Change可以有多个域认识，如add_option)。都不认识才告警。
	bool handled = false;
	if (domains.map) handled |= domains.map->ApplyChange(change, context);
	if (domains.populace) handled |= domains.populace->ApplyChange(change, context);
	if (domains.society) handled |= domains.society->ApplyChange(change, context);
	if (domains.industry) handled |= domains.industry->ApplyChange(change, context);
	if (domains.traffic) handled |= domains.traffic->ApplyChange(change, context);
	if (domains.story) handled |= domains.story->ApplyChange(change, context);
	if (domains.player) handled |= domains.player->ApplyChange(change, context);
	if (!handled) debugf(DebugLevel::Warning, "ApplyChange: change type %s is not implemented yet.\n", change->GetType().c_str());
}

void ScriptRuntime::BroadcastToScriptImpl(Event& event, Script* script, RequestHandle* request) {
	if (!domains.story || !script) return;
	ScriptContext context;
	context.self = script;
	context.system = domains.story->GetSystemScript();
	context.global = domains.story->GetGlobalScript();
	context.local = &event;
	ProcessScriptActions(script->MatchEvent(&event, context, request), context);
}

void ScriptRuntime::BroadcastToScript(Event& event, Script* script, RequestHandle* request) {
	if (request) {
		BroadcastToScriptImpl(event, script, request);
		return;
	}
	RequestImplement requestImplement = MakeRequest(domains);
	BroadcastToScriptImpl(event, script, &requestImplement);
}

void ScriptRuntime::BroadcastToAllScripts(Event& event, bool includeMain, const string& category, RequestHandle* request) {
	if (!domains.story) return;
	if (!request) {
		RequestImplement requestImplement = MakeRequest(domains);
		BroadcastToAllScripts(event, includeMain, category, &requestImplement);
		return;
	}
	const bool bGameStart = dynamic_cast<GameStartEvent*>(&event) != nullptr;
	const string& eventType = event.GetType();
	ForEachScript(includeMain, category, [&](Script* script, Asset* asset) {
		if (asset && bGameStart) {
			if (asset->IsScriptStarted()) return;
			asset->SetScriptStarted(true);
		}
		if (!script->ListensTo(eventType)) return;
		BroadcastToScriptImpl(event, script, request);
	});
}

void ScriptRuntime::BroadcastToEveryone(Event& event) {
	BroadcastToAllScripts(event, /*includeMain=*/true);
}

void ScriptRuntime::BroadcastGameStart() {
	if (!domains.story) return;
	RequestImplement requestImplement = MakeRequest(domains);
	auto onActions = [this](const vector<ScriptAction>& actions, const ScriptContext& context) {
		ProcessScriptActions(actions, context);
	};
	domains.story->BroadcastGameStart(onActions, &requestImplement);
	Script::SetStartQueueEnabled(true);
	GameStartEvent event;
	BroadcastToAllScripts(event, /*includeMain=*/false, string(), &requestImplement);
}

void ScriptRuntime::StartPendingScripts() {
	if (!domains.story || !Script::IsStartQueueEnabled()) return;
	RequestImplement requestImplement = MakeRequest(domains);
	constexpr int kMaxStartsPerCall = 100000;
	for (int i = 0; i < kMaxStartsPerCall; i++) {
		Script* script = Script::PopPendingStart();
		if (!script) break;
		const ScriptOwnerKind kind = script->GetOwnerKind();
		if (kind == ScriptOwnerKind::Asset || kind == ScriptOwnerKind::Weapon) continue;
		GameStartEvent event;
		BroadcastToScriptImpl(event, script, &requestImplement);
	}
}

void ScriptRuntime::BroadcastGlobalMessage(const string& message, const string& category) {
	if (!domains.story) return;
	if (globalMessageDepth >= kMaxGlobalMessageDepth) {
		debugf(DebugLevel::Warning, "BroadcastGlobalMessage: nested global_message depth exceeded %d, dropped \"%s\".\n",
			kMaxGlobalMessageDepth, message.c_str());
		return;
	}
	struct DepthGuard {
		int& depth;
		explicit DepthGuard(int& d) : depth(d) { depth++; }
		~DepthGuard() { depth--; }
	} guard(globalMessageDepth);
	GlobalMessageEvent event(message);
	BroadcastToAllScripts(event, /*includeMain=*/true, category);
}

void ScriptRuntime::ForEachScript(bool includeMain, const string& category,
	const function<void(Script*, Asset*)>& visit) {
	if (!domains.story) return;
	vector<pair<Script*, Asset*>> targets;
	auto visitOne = [&](Script* script) {
		if (script) targets.emplace_back(script, nullptr);
	};
	const uint32_t kinds = ParseScriptKinds(category);
	if (includeMain && (kinds & KindMain)) visitOne(domains.story->GetMainScript());
	if ((kinds & (KindOrganization | KindJob)) != 0) {
		if (Society* society = domains.society) {
			for (Organization* org : society->GetOrganizations()) {
				if (kinds & KindOrganization) visitOne(org->GetScript());
				if (kinds & KindJob) {
					for (Job* job : org->GetJobs()) visitOne(job ? job->GetScript() : nullptr);
				}
			}
		}
	}
	if (Populace* populace = (kinds & KindCitizen) ? domains.populace : nullptr) {
		for (Citizen* citizen : populace->GetCitizens()) {
			if (citizen && citizen->GetScheduler()) visitOne(citizen->GetScheduler()->GetScript());
		}
	}
	if (Traffic* traffic = (kinds & KindVehicle) ? domains.traffic : nullptr) {
		for (auto& [name, vehicle] : traffic->GetVehicles()) if (vehicle) visitOne(vehicle->GetScript());
	}
	const bool wantBuildings = (kinds & (KindElevator | KindBuilding | KindRoom)) != 0;
	if (Map* map = (kinds & (KindDoor | KindElevator | KindBuilding | KindRoom | KindZone)) ? domains.map : nullptr) {
		if (kinds & KindDoor) {
			for (Door* door : map->GetAllDoors()) if (door) visitOne(door->GetScript());
		}
		for (auto& [name, building] : map->GetBuildings()) {
			if (!wantBuildings) break;
			if (!building) continue;
			if (kinds & KindElevator) {
				for (ElevatorCabin* cabin : building->GetElevatorCabins()) if (cabin) visitOne(cabin->GetScript());
				for (ElevatorFront* front : building->GetElevatorFronts()) if (front) visitOne(front->GetScript());
			}
			if (kinds & KindBuilding) visitOne(building->GetScript());
			if (kinds & KindRoom) {
				for (Room* room : building->GetRooms()) if (room) visitOne(room->GetScript());
			}
		}
		if (kinds & KindZone) {
			for (auto& [name, zone] : map->GetZones()) if (zone) visitOne(zone->GetScript());
		}
	}
	vector<Asset*> assets;
	if (kinds & KindAsset) CollectAllAssets(domains, assets);
	for (Asset* asset : assets) {
		if (asset->GetScript()) targets.emplace_back(asset->GetScript(), asset);
	}
	for (const auto& target : targets) visit(target.first, target.second);
}

string ScriptRuntime::GetActiveTasks() {
	string tasks;
	ForEachScript(/*includeMain=*/true, string(), [&](Script* script, Asset*) {
		tasks += script->GetTask();
	});
	return tasks;
}

Script* ScriptRuntime::ResolveTimerOwner(const string& category, const string& label, const ScriptContext& context) {
	if (category.empty()) return dynamic_cast<Script*>(context.self);
	if (category == "global" || category == "main") return domains.story ? domains.story->GetMainScript() : nullptr;
	if (category == "citizen") {
		Citizen* citizen = domains.populace ? domains.populace->FindCitizenByName(label) : nullptr;
		return citizen && citizen->GetScheduler() ? citizen->GetScheduler()->GetScript() : nullptr;
	}
	if (category == "vehicle") {
		Vehicle* vehicle = domains.traffic ? domains.traffic->FindVehicleByName(label) : nullptr;
		return vehicle ? vehicle->GetScript() : nullptr;
	}
	if (category == "door") {
		Door* door = domains.map ? domains.map->FindDoorByName(label) : nullptr;
		return door ? door->GetScript() : nullptr;
	}
	if (category == "elevator") {
		if (ElevatorCabin* cabin = domains.map ? domains.map->FindElevatorCabinByName(label) : nullptr) return cabin->GetScript();
		ElevatorFront* front = domains.map ? domains.map->FindElevatorFrontByName(label) : nullptr;
		return front ? front->GetScript() : nullptr;
	}
	if (category == "zone") {
		Zone* zone = domains.map ? domains.map->GetZone(label) : nullptr;
		if (!zone && domains.map) zone = domains.map->LocateZone(label);
		return zone ? zone->GetScript() : nullptr;
	}
	if (category == "building") {
		Building* building = domains.map ? domains.map->GetBuilding(label) : nullptr;
		if (!building && domains.map) building = domains.map->LocateBuilding(label);
		return building ? building->GetScript() : nullptr;
	}
	if (category == "room") {
		Room* room = domains.map ? domains.map->LocateRoom(label) : nullptr;
		if (!room && domains.map) {
			for (auto& [buildingName, building] : domains.map->GetBuildings()) {
				if (!building) continue;
				for (Room* candidate : building->GetRooms()) {
					if (candidate && candidate->GetName() == label) { room = candidate; break; }
				}
				if (room) break;
			}
		}
		return room ? room->GetScript() : nullptr;
	}
	debugf(DebugLevel::Warning, "create_timer: unknown category \"%s\".\n", category.c_str());
	return nullptr;
}

namespace {
	struct TimerOffset {
		int days = 0, hour = 0, minute = 0, second = 0, millisecond = 0;
	};

	bool ParseTimerOffset(const string& text, TimerOffset& out) {
		smatch match;
		int year = 0, month = 1, day = 1;
		auto readTime = [&](int firstGroup) {
			if (match[firstGroup].matched) {
				out.hour = stoi(match[firstGroup]);
				out.minute = stoi(match[firstGroup + 1]);
				out.second = stoi(match[firstGroup + 2]);
			}
		};
		static const regex chinese(R"(^(?:(\d{1,4})年)?(\d{1,2})月(\d{1,4})日(?:\s*(\d{1,2})(?::|时)(\d{1,2})(?::|分)(\d{1,2})(?:秒)?)?$)");
		static const regex iso(R"(^(\d{1,4})-(\d{1,2})-(\d{1,4})(?:[T ](\d{1,2}):(\d{1,2}):(\d{1,2}))?$)");
		static const regex clockOnly(R"(^(\d{1,2}):(\d{1,2}):(\d{1,2})$)");
		if (regex_match(text, match, chinese)) {
			year = match[1].matched ? stoi(match[1]) : 0;
			month = stoi(match[2]); day = stoi(match[3]); readTime(4);
		}
		else if (regex_match(text, match, iso)) {
			year = stoi(match[1]); month = stoi(match[2]); day = stoi(match[3]); readTime(4);
		}
		else if (regex_match(text, match, clockOnly)) {
			readTime(1); return true;
		}
		else return false;
		if (month < 1 || month > 12 || day < 1) return false;
		int days = Time::DaysBetweenYears(0, year);
		for (int m = 1; m < month; m++) days += Time::DaysInMonth(year, m);
		out.days = days + (day - 1);
		return true;
	}

	enum class TimerResolve { Ok, Real, Past, NeedsDate, Unparsable, UnknownMode };

	TimerResolve ResolveTimerTarget(const string& mode, const string& timeText, const Time& now, Time& target,
		double* realSeconds) {
		if (mode == "absolute") {
			Time parsed;
			if (!Time::TryParse(timeText, parsed)) return TimerResolve::Unparsable;
			if (!parsed.IsValid()) return TimerResolve::NeedsDate;
			if (parsed <= now) return TimerResolve::Past;
			target = parsed;
			return TimerResolve::Ok;
		}
		TimerOffset offset;
		if (mode != "relative" && mode != "real" && mode != "next") return TimerResolve::UnknownMode;
		if (!ParseTimerOffset(timeText, offset)) return TimerResolve::Unparsable;
		if (mode == "relative") {
			target = now;
			target.AddDays(offset.days);
			target.AddHours(offset.hour);
			target.AddMinutes(offset.minute);
			target.AddSeconds(offset.second);
			target.AddMilliseconds(offset.millisecond);
			return TimerResolve::Ok;
		}
		if (mode == "real") {
			if (realSeconds) *realSeconds = offset.days * 86400.0 + offset.hour * 3600.0 + offset.minute * 60.0
				+ offset.second + offset.millisecond / 1000.0;
			return TimerResolve::Real;
		}
		int days = offset.days;
		auto timeOfDay = [](int h, int m, int s, int ms) { return ((h * 60 + m) * 60 + s) * 1000 + ms; };
		if (timeOfDay(offset.hour, offset.minute, offset.second, offset.millisecond)
			<= timeOfDay(now.GetHour(), now.GetMinute(), now.GetSecond(), now.GetMillisecond())) {
			days += 1;
		}
		target = now;
		target.SetTime(offset.hour, offset.minute, offset.second, offset.millisecond);
		target.AddDays(days);
		return TimerResolve::Ok;
	}
}

void ScriptRuntime::ApplyCreateTimer(const CreateTimerChange* change, const ScriptContext& context) {
	if (!domains.story || !domains.player || !domains.player->GetTime()) return;
	string name = ToString(EvaluateExpression(change->GetName(), context));
	string timeText = ToString(EvaluateExpression(change->GetTime(), context));
	string label = ToString(EvaluateExpression(change->GetLabel(), context));
	Script* owner = ResolveTimerOwner(change->GetCategory(), label, context);
	string ownerKey = owner ? owner->GetStableKey() : string();
	if (ownerKey.empty()) {
		debugf(DebugLevel::Warning, "create_timer \"%s\": target script not found (category=\"%s\", label=\"%s\").\n",
			name.c_str(), change->GetCategory().c_str(), label.c_str());
		return;
	}
	string mode = change->GetMode().empty() ? string("absolute") : ToString(EvaluateExpression(change->GetMode(), context));
	const Time& now = *domains.player->GetTime();
	auto warn = [&](const char* reason) {
		debugf(DebugLevel::Warning, "create_timer \"%s\" (mode=%s, time=\"%s\"): %s\n", name.c_str(), mode.c_str(),
			timeText.c_str(), reason);
	};
	Time target;
	double realSeconds = 0.0;
	switch (ResolveTimerTarget(mode, timeText, now, target, &realSeconds)) {
	case TimerResolve::Ok: domains.story->CreateTimer(name, target, ownerKey); break;
	case TimerResolve::Real: domains.story->CreateRealTimer(name, realSeconds, ownerKey); break;
	case TimerResolve::Past: warn("time is in the past, ignored."); break;
	case TimerResolve::NeedsDate: warn("absolute needs a full date; use mode \"next\" for a time of day."); break;
	case TimerResolve::Unparsable: warn("cannot parse time."); break;
	case TimerResolve::UnknownMode: warn("unknown mode (absolute/relative/real/next)."); break;
	}
}

bool ScriptRuntime::ResolveJumpTarget(const JumpTimeChange* change, const ScriptContext& context, Time& outTarget) {
	if (!domains.player || !domains.player->GetTime()) return false;
	string timeText = ToString(EvaluateExpression(change->GetTime(), context));
	string mode = change->GetMode().empty() ? string("absolute") : ToString(EvaluateExpression(change->GetMode(), context));
	const Time& now = *domains.player->GetTime();
	switch (ResolveTimerTarget(mode, timeText, now, outTarget, nullptr)) {
	case TimerResolve::Ok: return outTarget > now;
	case TimerResolve::Past: return false;
	case TimerResolve::Real: debugf(DebugLevel::Warning, "jump_time: mode \"real\" is not supported, ignored.\n"); return false;
	case TimerResolve::NeedsDate:
		debugf(DebugLevel::Warning, "jump_time (time=\"%s\"): absolute needs a full date; use mode \"next\" for a time of day.\n", timeText.c_str());
		return false;
	case TimerResolve::Unparsable: debugf(DebugLevel::Warning, "jump_time: cannot parse time \"%s\".\n", timeText.c_str()); return false;
	case TimerResolve::UnknownMode:
		debugf(DebugLevel::Warning, "jump_time: unknown mode \"%s\" (absolute/relative/next).\n", mode.c_str());
		return false;
	}
	return false;
}

void ScriptRuntime::ApplyRemoveTimer(const RemoveTimerChange* change, const ScriptContext& context) {
	if (!domains.story) return;
	const Script* self = dynamic_cast<const Script*>(context.self);
	if (!self) return;
	const string& ownerKey = self->GetStableKey();
	if (ownerKey.empty()) return;
	domains.story->RemoveTimer(ToString(EvaluateExpression(change->GetName(), context)), ownerKey);
}

void ScriptRuntime::FireExpiredTimers(double deltaSeconds) {
	if (!domains.story) return;
	domains.story->AdvanceRealTimers(deltaSeconds);
	FireTimerBatch(kMaxStoryTimersPerFrame);
}

void ScriptRuntime::DrainExpiredTimers(int maxIterations) {
	if (!domains.story) return;
	for (int i = 0; i < maxIterations; i++) {
		if (!FireTimerBatch(kMaxStoryTimersPerFrame)) return;
	}
	debugf(DebugLevel::Warning, "DrainExpiredTimers: still has due timers after %d batches (a timer re-arming at the same instant?).\n", maxIterations);
}

bool ScriptRuntime::FireTimerBatch(size_t maxCount) {
	if (!domains.story || !domains.player || !domains.player->GetTime()) return false;
	vector<StoryTimer> expired = domains.story->PopExpiredTimers(*domains.player->GetTime(), maxCount);
	if (expired.empty()) return false;
	RequestImplement requestImplement = MakeRequest(domains);
	for (const StoryTimer& timer : expired) {
		Script* script = Script::FindByStableKey(timer.ownerKey);
		if (!script) continue;
		TimeUpEvent event(timer.name);
		ScriptContext context;
		context.self = script;
		context.system = domains.story->GetSystemScript();
		context.global = domains.story->GetGlobalScript();
		context.local = &event;
		ProcessScriptActions(script->MatchEvent(&event, context, &requestImplement), context);
	}
	return true;
}

bool ScriptRuntime::CoreRequestWalk(Citizen* citizen, Room* destination, Green* greenDest, int greenCircle) {
	if (!citizen || !citizen->IsActive() || !domains.map || (!destination && !greenDest)) return false;
	// 被玩家操控的市民不自动走(同UE的RequestWalk)。Core的Player记着装控者姓名，不依赖UE Pawn。
	if (domains.player && !domains.player->GetControlledName().empty() && domains.player->GetControlledName() == citizen->GetName()) return true;
	// 目标节点：房间取自己的导航节点；绿化区先走圆心的节点(无UE的默认实现落在圆心，不抽圆内随机落点)。
	Node* toNode = nullptr;
	if (destination) {
		if (citizen->GetCurrentRoom() == destination && !citizen->IsWalking()) return true;
		toNode = destination->GetNavigationNode();
	}
	else if (greenDest && greenCircle >= 0 && greenCircle < static_cast<int>(greenDest->GetCircles().size())) {
		toNode = greenDest->GetCircles()[greenCircle].centerNode;
	}
	if (!toNode) return false;

	vector<Citizen::WalkPoint> path;
	// 已在走路的：从Core记录的当前位置接到最近的行人节点(同UE的"在路上"分支，按游戏秒从当前位置算)。
	Node* fromNode = nullptr;
	if (citizen->IsWalking()) {
		if (citizen->HasPosition()) {
			float x, y, z;
			citizen->GetPosition(x, y, z);
			Map::VehicleRoutePlan plan = destination
				? domains.map->PlanPedestrianRoute(nullptr, x, y, destination, z)
				: domains.map->PlanPedestrianRouteToGreen(nullptr, x, y, greenDest, greenCircle,
					greenDest->GetCircles()[greenCircle].x, greenDest->GetCircles()[greenCircle].y, z);
			if (plan.status == Map::VehicleRoutePlan::OK && !plan.points.empty()) {
				path.push_back({ x, y, z });
				for (const Map::NavPoint& p : plan.points) path.push_back({ p.x, p.y, p.z });
			}
		}
	}
	else {
		Room* current = citizen->GetCurrentRoom();
		if (!current) return false;
		fromNode = current->GetNavigationNode();
		if (fromNode) {
			vector<const Node*> nodes = domains.map->FindPedestrianPath(fromNode->GetId(), toNode->GetId());
			path.reserve(nodes.size());
			for (const Node* node : nodes) if (node) path.push_back({ node->GetX(), node->GetY(), node->GetZ() });
		}
	}

	const float speed = 1.8f * citizen->GetWalkSpeedFactor(); // 180cm/s × 10(unspawned scale) ÷ 1000(UE cm/地图单位)
	if (path.size() >= 2 && speed > 0.f) {
		if (greenDest) citizen->BeginWalkToGreen(path, greenDest, greenCircle, coreWalkClockSeconds, speed);
		else citizen->BeginWalk(path, destination, coreWalkClockSeconds, speed);
		citizen->SetCurrentRoom(nullptr);
		citizen->SetCurrentGreen(nullptr, -1);
		return true;
	}

	// 寻不到路：同现有"没有Actor的市民寻路失败"的逻辑，直接落到目的地并通知脚本。
	if (greenDest) {
		citizen->EndWalk();
		citizen->SetCurrentGreen(greenDest, greenCircle);
		citizen->ClearPosition();
		BroadcastNpcArrive(citizen, greenDest->GetCircleAddress(greenCircle));
	}
	else {
		Room* previous = citizen->GetCurrentRoom();
		citizen->EndWalk();
		citizen->SetCurrentRoom(destination);
		citizen->ClearPosition();
		if (previous != destination) BroadcastNpcArrive(citizen, destination->GetAddress());
	}
	return true;
}

void ScriptRuntime::BroadcastNpcArrive(Citizen* citizen, const string& address) {
	if (!domains.story || !citizen || address.empty()) return;
	if (npcArriveDepth >= kMaxNpcArriveDepth) {
		debugf(DebugLevel::Warning, "npc_arrive nesting too deep, dropped.\n");
		return;
	}
	npcArriveDepth++;
	NpcArriveEvent event(citizen->GetName(), address);
	if (citizen->GetScheduler()) BroadcastToScript(event, citizen->GetScheduler()->GetScript());
	if (citizen->GetJob()) BroadcastToScript(event, citizen->GetJob()->GetScript());
	npcArriveDepth--;
}

void ScriptRuntime::ApplyCoreEffectChange(const Change* change, const ScriptContext& context) {
	if (!change) return;
	Citizen* controlled = nullptr;
	if (domains.player && domains.populace && !domains.player->GetControlledName().empty())
		controlled = domains.populace->FindCitizenByName(domains.player->GetControlledName());
	auto text = [&](const string& expression) {
		return expression.empty() ? string() : ToString(EvaluateExpression(expression, context));
	};
	switch (change->GetKind()) {
	case ChangeKind::SpawnNpc: {
		if (!domains.populace) return;
		auto* spawn = static_cast<const SpawnNpcChange*>(change);
		const string name = ToString(EvaluateExpression(spawn->GetName(), context));
		const string genderText = ToString(EvaluateExpression(spawn->GetGender(), context));
		const string birthdayText = ToString(EvaluateExpression(spawn->GetBirthday(), context));
		if (domains.populace->FindCitizenByName(name)) {
			debugf(DebugLevel::Warning, "spawn_npc: citizen \"%s\" already exists, skipped.\n", name.c_str());
			return;
		}
		Populace::CitizenSpec spec;
		spec.name = name;
		if (!genderText.empty()) {
			spec.hasGender = true;
			spec.gender = GENDER_FEMALE;
			if (genderText == "male" || genderText == "男") spec.gender = GENDER_MALE;
			else if (genderText != "female" && genderText != "女")
				debugf(DebugLevel::Warning, "spawn_npc \"%s\": unknown gender \"%s\", treated as female.\n", name.c_str(), genderText.c_str());
		}
		if (!birthdayText.empty()) {
			Time::TryParse(birthdayText, spec.birthday);
			if (!spec.birthday.IsValid()) {
				debugf(DebugLevel::Warning, "spawn_npc \"%s\": cannot parse birthday \"%s\", skipped.\n", name.c_str(), birthdayText.c_str());
				return;
			}
		}
		auto readPositive = [&](const string& expression) {
			double value = 0.0;
			const string t = ToString(EvaluateExpression(expression, context));
			return !t.empty() && TryParseDouble(t, value) && value > 0.0 ? static_cast<float>(value) : 0.f;
		};
		spec.height = readPositive(spawn->GetHeight());
		spec.weight = readPositive(spawn->GetWeight());
		spec.schedulerId = ToString(EvaluateExpression(spawn->GetScheduler(), context));
		spec.avatar = ToString(EvaluateExpression(spawn->GetAvatar(), context));
		Citizen* citizen = domains.populace->SpawnCitizen(spec);
		if (!citizen) {
			debugf(DebugLevel::Warning, "spawn_npc \"%s\": not created (duplicate name, or no gender/birthday from the script or its scheduler mod).\n", name.c_str());
			return;
		}
		citizen->SetWalkInstantiateProbability(1.f);
		const string simulationText = spawn->GetSimulation();
		const bool simulation = !simulationText.empty() && EvaluateExpressionBool(simulationText, context);
		citizen->SetInSimulation(simulation);
		if (domains.society) {
			int64_t depositCents = -1;
			const string depositText = ToString(EvaluateExpression(spawn->GetDeposit(), context));
			if (!depositText.empty()) {
				double deposit = 0.0;
				if (TryParseDouble(depositText, deposit)) depositCents = static_cast<int64_t>(llround(deposit * 100.0));
			}
			Settlement::InitFunds(*domains.society, citizen, depositCents);
		}
		const string homeText = ToString(EvaluateExpression(spawn->GetHome(), context));
		if (!homeText.empty() && domains.map) {
			if (Room* home = domains.map->LocateRoom(homeText)) {
				if (!spawn->GetExclusive().empty() && EvaluateExpressionBool(spawn->GetExclusive(), context)) {
					for (Citizen* evicted : domains.map->EvictResidents(home, controlled)) {
						debugf(DebugLevel::Log, "人口：%s 搬出 %s，新家 %s（被剧情角色 %s 独占）\n", evicted->GetName().c_str(),
							homeText.c_str(), evicted->GetRoom() ? evicted->GetRoom()->GetAddress().c_str() : "", name.c_str());
						if (Room* newHome = evicted->GetRoom()) {
							evicted->EndWalk();
							evicted->SetCurrentRoom(newHome);
							evicted->ClearPosition();
						}
					}
				}
				domains.map->SettleCitizen(citizen, home);
			}
			else debugf(DebugLevel::Warning, "spawn_npc \"%s\": home room \"%s\" not found.\n", name.c_str(), homeText.c_str());
		}
		if (simulation && domains.society && domains.player && domains.player->GetTime())
			domains.society->RecruitCitizen(citizen, *domains.player->GetTime());
		return;
	}
	case ChangeKind::NPCRevive: {
		auto* revive = static_cast<const NPCReviveChange*>(change);
		if (!domains.populace) return;
		const string name = ToString(EvaluateExpression(revive->GetName(), context));
		Citizen* citizen = domains.populace->FindCitizenByName(name);
		if (!citizen) { debugf(DebugLevel::Warning, "npc_revive: citizen \"%s\" not found.\n", name.c_str()); return; }
		if (!citizen->IsDead()) { debugf(DebugLevel::Warning, "npc_revive: citizen \"%s\" is not dead, skipped.\n", name.c_str()); return; }
		float health = -1.f;
		if (!revive->GetHealth().empty()) health = static_cast<float>(ToDouble(EvaluateExpression(revive->GetHealth(), context)));
		if (domains.map) Demography::Revive(*domains.map, citizen, health); else citizen->Revive(health);
		return;
	}
	case ChangeKind::RemoveNpc: {
		auto* remove = static_cast<const RemoveNpcChange*>(change);
		if (!domains.populace || !domains.society || !domains.map) return;
		const string name = ToString(EvaluateExpression(remove->GetName(), context));
		Citizen* citizen = domains.populace->FindCitizenByName(name);
		if (!citizen) { debugf(DebugLevel::Warning, "remove_npc: citizen \"%s\" not found.\n", name.c_str()); return; }
		if (citizen == controlled) { debugf(DebugLevel::Warning, "remove_npc: \"%s\" is the player's citizen, skipped.\n", name.c_str()); return; }
		if (!citizen->IsActive()) { debugf(DebugLevel::Warning, "remove_npc: \"%s\" is already dead, departed or removed, skipped.\n", name.c_str()); return; }
		const bool inherit = !remove->GetInherit().empty() && EvaluateExpressionBool(remove->GetInherit(), context);
		if (inherit) Demography::Bequeath(*domains.map, *domains.society, citizen);
		vector<Room*> rooms;
		for (const auto& [buildingName, building] : domains.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) rooms.push_back(room);
		}
		Emigration::Remove(*domains.society, rooms, citizen, domains.map, domains.traffic);
		if (domains.traffic) domains.traffic->FlushPendingVehicleRemovals();
		return;
	}
	case ChangeKind::NPCTeleport: {
		auto* teleport = static_cast<const NPCTeleportChange*>(change);
		if (!domains.map || !domains.populace) return;
		const string name = ToString(EvaluateExpression(teleport->GetName(), context));
		Citizen* citizen = domains.populace->FindCitizenByName(name);
		if (!citizen) return;
		string destination = ToString(EvaluateExpression(teleport->GetDestination(), context));
		Room* room = nullptr;
		if (destination == "home") room = citizen->GetRoom();
		else room = domains.map->LocateRoom(destination);
		if (!room) { debugf(DebugLevel::Warning, "npc_teleport: destination room \"%s\" not found.\n", destination.c_str()); return; }
		if (!citizen->IsActive()) { debugf(DebugLevel::Warning, "npc_teleport: %s is dead or departed, skipped.\n", name.c_str()); return; }
		if (citizen == controlled) return;
		if (Traffic* traffic = domains.traffic) {
			if (Traffic::CommuteTrip* trip = traffic->FindTrip(citizen); trip && room != trip->parkOrigin) {
				if (trip->phase == Traffic::CommutePhase::WalkToCar) traffic->CancelTrip(citizen);
				else traffic->EndTrip(citizen);
			}
			if (Traffic::TaskTrip* task = traffic->FindTaskByWorker(citizen)) {
				if (task->phase == Traffic::TaskPhase::Driving) return;
				traffic->CancelTask(task);
			}
		}
		Room* previous = citizen->GetCurrentRoom();
		citizen->EndWalk();
		citizen->SetCurrentRoom(room);
		citizen->ClearPosition();
		if (previous != room) BroadcastNpcArrive(citizen, room->GetAddress());
		return;
	}
	case ChangeKind::PayWage: {
		if (!domains.society || !controlled || !domains.player) return;
		auto* pay = static_cast<const PayWageChange*>(change);
		Organization* organization = domains.society->FindOrganizationOfJobScript(context.self);
		if (!organization) { debugf(DebugLevel::Warning, "pay_wage: the script is not a Job script, ignored.\n"); return; }
		const int64_t amount = static_cast<int64_t>(ToInt(EvaluateExpression(pay->GetAmount(), context)));
		Economy::PayWage(*domains.society, organization, controlled, amount);
		return;
	}
	case ChangeKind::SendSms: {
		if (!domains.player || !domains.player->GetTime()) return;
		auto* sms = static_cast<const SendSmsChange*>(change);
		const string from = ToString(EvaluateExpression(sms->GetFrom(), context));
		const string to = ToString(EvaluateExpression(sms->GetTo(), context));
		if (from.empty() || to.empty()) return;
		const string content = sms->GetContent().empty() ? string() : ToString(EvaluateExpression(sms->GetContent(), context));
		const string label = sms->GetLabel().empty() ? string() : ToString(EvaluateExpression(sms->GetLabel(), context));
		vector<string> options;
		for (const string& option : sms->GetOptions()) options.push_back(ToString(EvaluateExpression(option, context)));
		const Script* self = dynamic_cast<const Script*>(context.self);
		domains.player->GetSms().Send(from, to, content, options, label, self ? self->GetStableKey() : string(), *domains.player->GetTime());
		return;
	}
	case ChangeKind::SatisfyService: {
		if (!domains.society) return;
		auto* satisfy = static_cast<const SatisfyServiceChange*>(change);
		Citizen* target = nullptr;
		const string targetName = text(satisfy->GetTarget());
		if (targetName.empty()) target = controlled;
		else if (domains.populace) target = domains.populace->FindCitizenByName(targetName);
		if (!target) return;
		domains.society->SatisfyService(target, ToString(EvaluateExpression(satisfy->GetCategory(), context)),
			static_cast<float>(ToDouble(EvaluateExpression(satisfy->GetCount(), context))));
		return;
	}
	case ChangeKind::GrantVehicle: {
		if (domains.traffic) domains.traffic->ApplyGrantVehicle(*static_cast<const GrantVehicleChange*>(change), context);
		return;
	}
	case ChangeKind::AssignTask: {
		if (!domains.traffic || !domains.society || !domains.map) return;
		auto* assign = static_cast<const AssignTaskChange*>(change);
		Organization* organization = domains.society->FindOrganizationByScript(context.self);
		if (!organization) { debugf(DebugLevel::Warning, "assign_task: only an organization script can assign tasks.\n"); return; }
		const string task = assign->GetTask().empty() ? string() : ToString(EvaluateExpression(assign->GetTask(), context));
		const string destination = ToString(EvaluateExpression(assign->GetDestination(), context));
		Room* dest = domains.map->LocateRoom(destination);
		if (!dest) return;
		// 无UE的默认实现没有载具Actor/控制器，只保留步行项；有UE时整个Change由host原实现执行。
		vector<string> categories;
		for (const string& item : assign->GetVehicles()) {
			const string value = item.empty() ? string() : ToString(EvaluateExpression(item, context));
			if (value.empty()) categories.push_back(value);
		}
		const string workerName = assign->GetWorker().empty() ? string() : ToString(EvaluateExpression(assign->GetWorker(), context));
		float speedScale = 1.f;
		if (!assign->GetSpeed().empty()) speedScale = max(0.f, static_cast<float>(ToDouble(EvaluateExpression(assign->GetSpeed(), context))));
		string failReason;
		Traffic::TaskTrip* trip = domains.traffic->BeginTask(organization, task, dest, categories, workerName,
			[controlled](const Citizen* candidate) { return candidate != controlled; }, &failReason);
		if (!trip || !trip->worker) {
			TaskFailedEvent event(task, dest->GetAddress(), workerName, string(), failReason);
			BroadcastToScript(event, organization->GetScript());
			return;
		}
		Citizen* worker = trip->worker;
		worker->SetWalkSpeedScale(speedScale);
		if (worker->GetJob() && worker->GetJob()->GetScript()) {
			ExecuteTaskEvent event(task, dest->GetAddress());
			BroadcastToScript(event, worker->GetJob()->GetScript());
		}
		if (trip->phase == Traffic::TaskPhase::WalkOut) CoreRequestWalk(worker, dest, nullptr, 0);
		return;
	}
	case ChangeKind::GrantAsset: {
		if (!domains.player) return;
		auto* grant = static_cast<const GrantAssetChange*>(change);
		const string type = ToString(EvaluateExpression(grant->GetAssetType(), context));
		int amount = grant->GetCount().empty() ? 1 : ToInt(EvaluateExpression(grant->GetCount(), context));
		if (amount <= 0) amount = 1;
		Asset* asset = domains.player->CreateAsset(type);
		if (!asset) { debugf(DebugLevel::Warning, "grant_asset: asset type \"%s\" is not available.\n", type.c_str()); return; }
		asset->SetCount(amount);
		bool stored = false;
		if (!grant->GetSlot().empty()) {
			stored = domains.player->AddByPath(ToString(EvaluateExpression(grant->GetSlot(), context)), asset);
		}
		else {
			const Player::StoreResult result = domains.player->StoreAsset(asset);
			stored = result != Player::StoreResult::Failed;
		}
		if (!stored) domains.player->DestroyAsset(asset);
		return;
	}
	case ChangeKind::DeductAsset: {
		if (!domains.player) return;
		auto* deduct = static_cast<const DeductAssetChange*>(change);
		const string type = ToString(EvaluateExpression(deduct->GetAssetType(), context));
		int amount = deduct->GetCount().empty() ? 1 : ToInt(EvaluateExpression(deduct->GetCount(), context));
		if (amount <= 0) amount = 1;
		vector<Asset*> taken;
		if (!domains.player->DeductOwned(type, amount, taken)) return;
		for (Asset* asset : domains.player->TakeZeroAssets()) domains.player->DestroyAsset(asset);
		return;
	}
	case ChangeKind::PickAsset: {
		if (!domains.player) return;
		auto* pick = static_cast<const PickAssetChange*>(change);
		string name = pick->GetAsset().empty() ? string() : ToString(EvaluateExpression(pick->GetAsset(), context));
		if (name.empty() && context.self) {
			if (const ValueType* value = context.self->FindValue("name")) name = ToString(*value);
		}
		if (name.empty()) return;
		Asset* asset = domains.player->RemoveWorldAsset(name);
		Room* originRoom = nullptr;
		if (!asset && domains.map) {
			for (const auto& [buildingName, building] : domains.map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (!room) continue;
					asset = room->RemoveAsset(name);
					if (asset) { originRoom = room; break; }
				}
				if (asset) break;
			}
		}
		if (!asset) { debugf(DebugLevel::Warning, "pick_asset: asset \"%s\" is not lying on the ground, skipped.\n", name.c_str()); return; }
		const Player::StoreResult stored = domains.player->StoreAsset(asset);
		if (stored == Player::StoreResult::Failed) {
			if (originRoom) originRoom->AddAsset(asset);
			else domains.player->AddWorldAsset(asset, Player::WorldAssetTransform{});
			debugf(DebugLevel::Warning, "pick_asset: cannot pick up \"%s\", left on the ground.\n", name.c_str());
		}
		else if (stored == Player::StoreResult::Merged) {
			domains.player->DestroyAsset(asset);
		}
		return;
	}
	case ChangeKind::DropAsset: {
		if (!domains.player) return;
		auto* drop = static_cast<const DropAssetChange*>(change);
		const string type = ToString(EvaluateExpression(drop->GetAssetType(), context));
		int amount = drop->GetCount().empty() ? 1 : ToInt(EvaluateExpression(drop->GetCount(), context));
		if (amount <= 0) amount = 1;
		vector<Asset*> taken;
		if (!domains.player->TakeOwned(type, amount, taken)) return;
		for (Asset* asset : taken) {
			Room* room = domains.player->GetCurrentRoom();
			if (room) room->AddAsset(asset);
			else domains.player->AddWorldAsset(asset, Player::WorldAssetTransform{});
		}
		return;
	}
	case ChangeKind::DestroyAsset: {
		if (!domains.player) return;
		auto* destroy = static_cast<const DestroyAssetChange*>(change);
		string name = destroy->GetAsset().empty() ? string() : ToString(EvaluateExpression(destroy->GetAsset(), context));
		if (name.empty() && context.self) {
			if (const ValueType* value = context.self->FindValue("name")) name = ToString(*value);
		}
		if (name.empty()) return;
		Asset* asset = domains.player->RemoveWorldAsset(name);
		if (!asset && domains.map) {
			for (const auto& [buildingName, building] : domains.map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (!room) continue;
					asset = room->RemoveAsset(name);
					if (asset) break;
				}
				if (asset) break;
			}
		}
		if (asset) domains.player->DestroyAsset(asset);
		return;
	}
	case ChangeKind::DebugPrint: {
		auto* print = static_cast<const DebugPrintChange*>(change);
		debugf(DebugLevel::Log, "%s\n", ToString(EvaluateExpression(print->GetMessage(), context)).c_str());
		return;
	}
	case ChangeKind::VisualizeNavigation: {
		if (!domains.player) return;
		auto* visualize = static_cast<const VisualizeNavigationChange*>(change);
		domains.player->SetNavigationTarget(ToString(EvaluateExpression(visualize->GetAddress(), context)));
		return;
	}
	case ChangeKind::JumpTime: {
		if (!domains.player || !domains.player->GetTime()) return;
		Time target;
		if (!ResolveJumpTarget(static_cast<const JumpTimeChange*>(change), context, target)) return;
		// 无UE默认：同步按WorldStep逐站推进到目标时刻(UE里由黑屏/渐隐的时间跳过驱动，host接管时不会走这里)。
		for (int guard = 0; guard < 100000 && *domains.player->GetTime() < target; guard++) {
			Time next = WorldStep::NextTimeSkipStop(*domains.player->GetTime(), target);
			if (next <= *domains.player->GetTime()) break;
			domains.player->SetTime(next);
			const bool crossed = domains.player->CrossDay();
			WorldStep::Step(domains, crossed, WorldStepHooks());
			StartPendingScripts();
			FireExpiredTimers(0.0);
			AdvanceWalks(coreWalkClockSeconds + 60.0);
		}
		return;
	}
	case ChangeKind::PlayerSleep: {
		if (!domains.player || !domains.player->GetTime() || !domains.populace) return;
		auto* sleep = static_cast<const PlayerSleepChange*>(change);
		Citizen* sleeper = nullptr;
		if (!domains.player->GetControlledName().empty()) sleeper = domains.populace->FindCitizenByName(domains.player->GetControlledName());
		if (!sleeper || !sleeper->IsActive()) return;
		const double hours = sleep->GetHour().empty() ? sleeper->GetSleepHoursNeeded()
			: ToDouble(EvaluateExpression(sleep->GetHour(), context));
		if (hours <= 0.0) return;
		const Time sleepStart = *domains.player->GetTime();
		Time wakeTime = sleepStart;
		wakeTime.AddSeconds(static_cast<int>(llround(hours * 3600.0)));
		if (!(wakeTime > sleepStart)) return;
		sleeper->BeginSleep(sleepStart, hours);
		PlayerSleepEvent event(sleeper->GetName(), hours, wakeTime.Format("YYYY-MM-DD HH:mm:ss"));
		BroadcastToEveryone(event);
		for (int guard = 0; guard < 100000 && *domains.player->GetTime() < wakeTime; guard++) {
			Time next = WorldStep::NextTimeSkipStop(*domains.player->GetTime(), wakeTime);
			if (next <= *domains.player->GetTime()) break;
			domains.player->SetTime(next);
			const bool crossed = domains.player->CrossDay();
			WorldStep::Step(domains, crossed, WorldStepHooks());
			StartPendingScripts();
			FireExpiredTimers(0.0);
			AdvanceWalks(coreWalkClockSeconds + 60.0);
		}
		return;
	}
	case ChangeKind::TeleportPlayer: {
		if (!domains.map || !domains.populace || !domains.player) return;
		auto* teleport = static_cast<const TeleportPlayerChange*>(change);
		Room* room = domains.map->LocateRoom(ToString(EvaluateExpression(teleport->GetDestination(), context)));
		if (!room) return;
		Citizen* playerCitizen = domains.player->GetControlledName().empty() ? nullptr
			: domains.populace->FindCitizenByName(domains.player->GetControlledName());
		if (!playerCitizen || !playerCitizen->IsActive()) return;
		playerCitizen->EndWalk();
		playerCitizen->SetCurrentRoom(room);
		playerCitizen->ClearPosition();
		return;
	}
	case ChangeKind::ChangeControl: {
		if (!domains.player || !domains.populace) return;
		auto* control = static_cast<const ChangeControlChange*>(change);
		const string name = ToString(EvaluateExpression(control->GetName(), context));
		Citizen* target = domains.populace->FindCitizenByName(name);
		if (!target || !target->IsActive()) return;
		if (Citizen* old = controlled) {
			old->EndWalk();
			if (Room* room = domains.player->GetCurrentRoom()) { old->SetCurrentRoom(room); old->ClearPosition(); }
		}
		domains.player->SetControlledName(target->GetName());
		return;
	}
	case ChangeKind::CitizenFlee: {
		if (!domains.populace) return;
		auto* flee = static_cast<const CitizenFleeChange*>(change);
		Citizen* citizen = domains.populace->FindCitizenByName(ToString(EvaluateExpression(flee->GetName(), context)));
		if (!citizen || !citizen->IsActive()) return;
		const string from = ToString(EvaluateExpression(flee->GetFrom(), context));
		if (from.empty()) return;
		Citizen* target = domains.populace->FindCitizenByName(from);
		citizen->SetFleeFrom(target ? target->GetName() : from);
		return;
	}
	case ChangeKind::SingleDamage: {
		if (!domains.populace) return;
		auto* hit = static_cast<const SingleDamageChange*>(change);
		Citizen* target = domains.populace->FindCitizenByName(ToString(EvaluateExpression(hit->GetTarget(), context)));
		if (!target || !target->IsActive()) return;
		const float damage = static_cast<float>(ToDouble(EvaluateExpression(hit->GetDamage(), context)));
		if (damage <= 0.f) return;
		target->TakeDamage(damage);
		if (target->IsDead() && target != controlled && domains.map && domains.society)
			Demography::SettleKilled(*domains.map, *domains.society, target);
		return;
	}
	case ChangeKind::AreaDamage: {
		if (!domains.populace) return;
		auto* area = static_cast<const AreaDamageChange*>(change);
		const string position = ToString(EvaluateExpression(area->GetPosition(), context));
		float cx = 0.f, cy = 0.f, cz = 0.f;
		if (sscanf_s(position.c_str(), " ( %f , %f , %f )", &cx, &cy, &cz) != 3) return;
		auto number = [&](const string& expr, double fallback) {
			return expr.empty() ? fallback : ToDouble(EvaluateExpression(expr, context));
		};
		const float radius = static_cast<float>(number(area->GetRadius(), 0.0)) / 1000.f; // UE厘米 -> 地图单位
		const float damage = static_cast<float>(number(area->GetDamage(), 0.0));
		if (radius <= 0.f || damage <= 0.f) return;
		float power = static_cast<float>(number(area->GetPower(), 1.0));
		if (power <= 0.f) power = 1.f;
		const float centerX = cx / 1000.f, centerY = cy / 1000.f, centerZ = cz / 1000.f;
		vector<Citizen*> targets;
		for (Citizen* citizen : domains.populace->GetCitizens()) {
			if (!citizen || !citizen->IsActive() || !citizen->HasPosition()) continue;
			float x, y, z;
			citizen->GetPosition(x, y, z);
			const float dx = x - centerX, dy = y - centerY, dz = z - centerZ;
			const float dist = sqrt(dx * dx + dy * dy + dz * dz);
			if (dist >= radius) continue;
			targets.push_back(citizen);
		}
		for (Citizen* target : targets) {
			if (!target->IsActive()) continue;
			float x, y, z;
			target->GetPosition(x, y, z);
			const float dist = sqrt((x - centerX) * (x - centerX) + (y - centerY) * (y - centerY) + (z - centerZ) * (z - centerZ));
			const float amount = damage * (1.f - pow(dist / radius, power));
			if (amount <= 0.f) continue;
			target->TakeDamage(amount);
			if (target->IsDead() && target != controlled && domains.map && domains.society)
				Demography::SettleKilled(*domains.map, *domains.society, target);
		}
		return;
	}
	case ChangeKind::VehicleNavigate: {
		if (!domains.traffic || !domains.map) return;
		auto* nav = static_cast<const VehicleNavigateChange*>(change);
		const string vehicleName = ToString(EvaluateExpression(nav->GetVehicle(), context));
		string destination = nav->GetDestination();
		if (destination != "random") {
			const string evaluated = ToString(EvaluateExpression(destination, context));
			if (!evaluated.empty()) destination = evaluated;
		}
		Vehicle* vehicle = domains.traffic->FindVehicleByName(vehicleName);
		if (!vehicle) return;
		Room* destRoom = nullptr;
		int slot = -1;
		if (destination == "random") {
			for (const auto& [buildingName, building] : domains.map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (!room || room == vehicle->GetCurrentRoom()) continue;
					slot = room->FindFreeSlot(vehicle->GetCategory());
					if (slot >= 0) { destRoom = room; break; }
				}
				if (destRoom) break;
			}
		}
		else {
			destRoom = domains.map->LocateRoom(destination);
			if (destRoom) slot = destRoom->FindFreeSlot(vehicle->GetCategory());
		}
		if (!destRoom || slot < 0 || !vehicle->ReserveSlot(destRoom, slot)) return;
		if (vehicle->GetParkState() == Vehicle::ParkState::Vanished) {
			vehicle->ArriveAtReservedSlot();
			if (vehicle->GetScript()) {
				VehicleArriveEvent event(vehicleName, destRoom->GetAddress());
				BroadcastToScript(event, vehicle->GetScript());
			}
			return;
		}
		Node* targetNode = vehicle->GetReservedSlot() ? vehicle->GetReservedSlot()->navigationNode : nullptr;
		if (!targetNode) { vehicle->ClearReservation(); return; }
		Map::VehicleRoutePlan plan;
		if (ParkingSlot* parked = vehicle->GetParkingSlot()) {
			float sizeX = 0.f, sizeY = 0.f, sizeZ = 0.f;
			vehicle->GetSize(sizeX, sizeY, sizeZ);
			plan = domains.map->PlanVehicleRouteFromSlot(vehicle->GetRoom(), parked, targetNode->GetId(), sizeX / 1000.f);
		}
		else {
			float x, y, z, yaw;
			vehicle->GetTransform(x, y, z, yaw);
			const float rad = yaw * 3.14159265358979323846f / 180.f;
			plan = domains.map->PlanVehicleRouteToNode(vehicle->GetCurrentRoom(), x / 1000.f, y / 1000.f,
				targetNode->GetId(), true, cos(rad), sin(rad));
		}
		if (plan.status != Map::VehicleRoutePlan::OK || plan.points.empty()) { vehicle->ClearReservation(); return; }
		vector<Vehicle::DrivePoint> path;
		path.reserve(plan.points.size());
		for (const Map::NavPoint& p : plan.points) path.push_back({ p.x * 1000.f, p.y * 1000.f, p.z * 1000.f });
		if (plan.reverseFirstSegment && !path.empty()) path[0].reverse = true;
		vehicle->ReleaseSlot();
		vehicle->SetCurrentRoom(nullptr);
		vehicle->BeginDrive(path, destRoom, coreWalkClockSeconds, 15000.f);
		if (!vehicle->IsDriving()) {
			vehicle->ArriveAtReservedSlot();
			if (vehicle->GetScript()) {
				VehicleArriveEvent event(vehicleName, destRoom->GetAddress());
				BroadcastToScript(event, vehicle->GetScript());
			}
		}
		return;
	}
	default:
		break;
	}
	debugf(DebugLevel::Warning, "ApplyChange: change type %s needs a UE host and has no Core-only implementation.\n", change->GetType().c_str());
}

void ScriptRuntime::AdvanceWalks(double nowSeconds) {
	coreWalkClockSeconds = nowSeconds;
	if (!domains.populace) return;
	vector<Citizen*> citizens = domains.populace->GetCitizens(); // 快照：某人的npc_arrive脚本可能增删市民
	for (Citizen* citizen : citizens) {
		if (!citizen || !citizen->IsActive() || !citizen->IsWalking()) continue;
		Green* green = citizen->GetWalkGreen();
		const int circle = citizen->GetWalkGreenCircle();
		if (citizen->AdvanceWalk(nowSeconds)) {
			if (green) {
				BroadcastNpcArrive(citizen, green->GetCircleAddress(circle));
				continue;
			}
			Room* room = citizen->GetCurrentRoom();
			bool taskComplete = false;
			Organization* taskOrganization = nullptr;
			string taskName, taskDestination, taskWorker, taskOrigin;
			if (Traffic* traffic = domains.traffic) {
				if (Traffic::TaskTrip* trip = traffic->FindTaskByWorker(citizen)) {
					if (trip->phase == Traffic::TaskPhase::WalkOut && room == trip->destRoom) {
						taskComplete = true;
						taskName = trip->task;
						taskWorker = citizen->GetName();
						taskDestination = trip->destRoom ? trip->destRoom->GetAddress() : string();
						taskOrigin = trip->originRoom ? trip->originRoom->GetAddress() : string();
						taskOrganization = domains.society ? domains.society->FindOrganizationOfJob(citizen->GetJob()) : nullptr;
						traffic->EndTask(trip);
					}
					else if (trip->phase != Traffic::TaskPhase::Driving) {
						traffic->CancelTask(trip);
					}
				}
			}
			if (room) BroadcastNpcArrive(citizen, room->GetAddress());
			if (taskComplete && taskOrganization && taskOrganization->GetScript()) {
				TaskCompleteEvent event(taskName, taskDestination, taskWorker, taskOrigin);
				BroadcastToScript(event, taskOrganization->GetScript());
			}
		}
	}
}

void ScriptRuntime::AdvanceVehicles(double nowSeconds) {
	if (!domains.traffic) return;
	vector<pair<string, Vehicle*>> vehicles;
	for (const auto& [name, vehicle] : domains.traffic->GetVehicles()) if (vehicle && vehicle->IsDriving()) vehicles.push_back({ name, vehicle });
	for (auto& [name, vehicle] : vehicles) {
		if (!vehicle->IsDriving()) continue;
		Room* destination = vehicle->GetDriveDestination();
		if (!vehicle->AdvanceDrive(nowSeconds)) continue;
		vehicle->ArriveAtReservedSlot();
		if (destination && vehicle->GetScript()) {
			VehicleArriveEvent event(name, destination->GetAddress());
			BroadcastToScript(event, vehicle->GetScript());
		}
	}
}
