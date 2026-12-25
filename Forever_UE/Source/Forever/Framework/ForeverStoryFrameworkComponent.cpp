#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Element/ModProp.h"
#include "Mod/ModAssetSubsystem.h"

#include "Framework/CoreGuard.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverUISubsystem.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverBuildingFrameworkComponent.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverDeathFrameworkComponent.h"
#include "Element/AssetElement.h"
#include "Element/CitizenElement.h"
#include "Element/VehicleElement.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverWeaponComponent.h"
#include "Player/ForeverDamage.h"
#include "Player/ForeverVoiceSubsystem.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UI/SectionSpeakingWidget.h"
#include "UI/BackgroundSpeakingWidget.h"
#include "UI/SectionOptionWidget.h"
#include "UI/MeetOptionWidget.h"
#include "UI/PuzzleWidget.h"
#include "UI/ShopWidget.h"
#include "UI/ModWidget.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Misc/PackageName.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

#include <algorithm>
#include <regex>

#include "story/story.h"
#include "story/script.h"
#include "story/dialog.h"
#include "story/change.h"
#include "story/event.h"
#include "story/expression.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "society/economy.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "populace/scheduler.h"
#include "traffic/traffic.h"
#include "traffic/vehicle.h"
#include "player/asset.h"
#include "player/weapon.h"
#include "map/door.h"
#include "map/map.h"
#include "map/cabin.h"
#include "map/front.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/room.h"
#include "player/player.h"
#include "common/implement.h"
#include "common/json.h"
#include "common/error.h"

using namespace std;

namespace {
	// 所有广播入口共用的"Dialog交给ShowDialog展示/Change转发给ApplyChange"处理。不进头文件：
	// ScriptAction是std::variant，没法前置声明，进头文件要多#include一个story/script_mod.h。
	void ProcessScriptActions(AForeverFrameworkActor* framework, const vector<ScriptAction>& actions,
		const ScriptContext& context) {
		// 对话历史分组：同一批动作里同一个milestone的连续几段对话算一组；换了milestone、或者不是脚本文件里的对话
		// (mod注入的，查不到milestone)就另开一组。见Core/story/dialog_history.md。
		UForeverStoryFrameworkComponent::FDialogHistoryGroupRef historyGroup;
		const Milestone* lastMilestone = nullptr;
		bool bHasLast = false;
		for (const auto& action : actions) {
			if (auto dialogPtr = get_if<const Dialog*>(&action)) {
				const Milestone* milestone = Script::FindDialogMilestone(*dialogPtr);
				if (!bHasLast || !milestone || milestone != lastMilestone) historyGroup = UForeverStoryFrameworkComponent::FDialogHistoryGroupRef();
				lastMilestone = milestone;
				bHasLast = true;
				// 交给ShowDialog统一展示/排队。
				// 一段对话也是一个可以整体跳过的操作：对话里的数据错误(表达式写错)只丢掉这一段。
				if (framework && framework->GetStoryFramework()) {
					ErrorReport report;
					if (!GuardData([&]() {
						ErrorScope dialogScope(kErrorScopeScript, "dialog");
						framework->GetStoryFramework()->ShowDialog(*dialogPtr, context, &historyGroup);
					}, report)) {
						UE_LOG(LogTemp, Warning, TEXT("一段对话无法显示，已跳过：%s"), UTF8_TO_TCHAR(report.ToLine().c_str()));
					}
				}
			}
			else if (auto changePtr = get_if<const Change*>(&action)) {
				// 统一交给AForeverFrameworkActor::ApplyChange消费，见ForeverFrameworkActor.md"统一的Change消费入口"。
				if (framework) framework->ApplyChange(*changePtr, context);
			}
		}
	}
}

void UForeverStoryFrameworkComponent::Init(Story* inStory) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::Init")
	story = inStory;
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::UpdateSystemTime() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::UpdateSystemTime")
	if (!story) return;
	Script* systemScript = story->GetSystemScript();
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	Time* time = player ? player->GetTime() : nullptr;
	if (!systemScript || !time) return;
	systemScript->SetValue("time.year", ValueType(time->GetYear()));
	systemScript->SetValue("time.month", ValueType(time->GetMonth()));
	systemScript->SetValue("time.day", ValueType(time->GetDay()));
	systemScript->SetValue("time.hour", ValueType(time->GetHour()));
	systemScript->SetValue("time.minute", ValueType(time->GetMinute()));
	systemScript->SetValue("time.second", ValueType(time->GetSecond()));

	// 全局设置字典 -> system.setting.<键>(脚本只读，改要用global_setting)。字典有变化才整份重写，见Core/player/settings.md。
	const GlobalSettings& settings = player->GetSettings();
	if (!settingsSynced || settings.ChangeCount() != settingsSyncedCount) {
		for (const auto& [key, value] : settings.GetAll()) systemScript->SetValue("setting." + key, value);
		settingsSynced = true;
		settingsSyncedCount = settings.ChangeCount();
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::UpdatePlayerName(const string& name) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::UpdatePlayerName")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (player) player->SetControlledName(name);
	if (name == playerNameWritten || !story || !story->GetSystemScript()) return;
	playerNameWritten = name;
	story->GetSystemScript()->SetValue("player.name", ValueType(name));
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::UpdatePlayerLocation(const string& address, const string& vehicle, const FVector* position) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::UpdatePlayerLocation")
	if (!story || !story->GetSystemScript()) return;
	Script* systemScript = story->GetSystemScript();
	if (!playerLocationWritten || address != playerAddressWritten) {
		playerAddressWritten = address;
		systemScript->SetValue("player.address", ValueType(address));
	}
	if (!playerLocationWritten || vehicle != playerVehicleWritten) {
		playerVehicleWritten = vehicle;
		systemScript->SetValue("player.vehicle", ValueType(vehicle));
	}
	playerLocationWritten = true;
	if (position && (!playerPositionWrittenOnce || FVector::DistSquared(*position, playerPositionWritten) > 100.f)) {
		playerPositionWritten = *position;
		playerPositionWrittenOnce = true;
		char text[128];
		snprintf(text, sizeof(text), "(%g, %g, %g)", position->X, position->Y, position->Z);
		systemScript->SetValue("player.position", ValueType(string(text)));
		systemScript->SetValue("player.position.x", ValueType(static_cast<double>(position->X)));
		systemScript->SetValue("player.position.y", ValueType(static_cast<double>(position->Y)));
		systemScript->SetValue("player.position.z", ValueType(static_cast<double>(position->Z)));
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastGameStart() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastGameStart")
	if (!story || !GEngine) return;

	// 现场构造一个RequestImplement，供WrapScript通过请求查询Core状态(如"random citizen"，见Core/common/implement.md)，
	// 生命周期只覆盖这次广播。
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Society* society = framework ? framework->GetSociety() : nullptr;
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		society,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	auto onActions = [framework](const vector<ScriptAction>& actions, const ScriptContext& context) {
		ProcessScriptActions(framework, actions, context);
		};

	UpdateSystemTime();
	story->BroadcastGameStart(onActions, &requestImplement);

	// 主线以外的全部Script(组织/岗位/市民Scheduler/车辆/门)也要各广播一次game_start，否则它们
	// 各自脚本里的game_start milestone(加交互选项等)永远不会被触发。
	GameStartEvent event;
	BroadcastToAllScripts(event, requestImplement, /*includeMain=*/false);
	// 开局广播完：之后新建的脚本登记进补发队列，由StartPendingScripts补发game_start。
	Script::SetStartQueueEnabled(true);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::StartPendingScripts() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::StartPendingScripts")
	if (!story || !Script::IsStartQueueEnabled()) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	// 补发的game_start里还可能新建带脚本的对象(比如新市民的grant_vehicle新建载具)，它们排在队尾，同一轮接着补发；上限防死循环。
	constexpr int kMaxStartsPerCall = 100000;
	for (int i = 0; i < kMaxStartsPerCall; i++) {
		Script* script = Script::PopPendingStart();
		if (!script) break;
		const ScriptOwnerKind kind = script->GetOwnerKind();
		if (kind == ScriptOwnerKind::Asset || kind == ScriptOwnerKind::Weapon) continue;
		GameStartEvent event;
		BroadcastToScript(event, script, requestImplement);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastToScript(Event& event, Script* script, RequestImplement& requestImplement) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToScript")
	if (!story || !script) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	ScriptContext context;
	context.self = script;
	context.system = story->GetSystemScript();
	context.global = story->GetGlobalScript();
	context.local = &event;
	ProcessScriptActions(framework, script->MatchEvent(&event, context, &requestImplement), context);
	CORE_GUARD_END
}

namespace {
	// global_message的category：接收方脚本类别的位掩码。空=全部。
	enum ScriptKind : uint32 {
		KindMain = 1 << 0, KindOrganization = 1 << 1, KindJob = 1 << 2, KindCitizen = 1 << 3, KindVehicle = 1 << 4,
		KindDoor = 1 << 5, KindElevator = 1 << 6, KindBuilding = 1 << 7, KindRoom = 1 << 8, KindZone = 1 << 9,
		KindAsset = 1 << 10, KindAll = 0xFFFFFFFFu
	};

	uint32 ParseScriptKinds(const string& category) {
		if (category.empty()) return KindAll;
		static const std::pair<const char*, uint32> kNames[] = {
			{ "main", KindMain }, { "organization", KindOrganization }, { "job", KindJob }, { "citizen", KindCitizen },
			{ "vehicle", KindVehicle }, { "door", KindDoor }, { "elevator", KindElevator }, { "building", KindBuilding },
			{ "room", KindRoom }, { "zone", KindZone }, { "asset", KindAsset } };
		uint32 mask = 0;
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
	void CollectAllAssets(AForeverFrameworkActor* framework, TArray<Asset*>& out) {
		auto add = [&](auto&& self, Asset* asset) -> void {
			if (!asset) return;
			out.Add(asset);
			for (auto& [childName, child] : asset->GetContents()) self(self, child);
		};
		if (Player* player = framework ? framework->GetPlayer() : nullptr) {
			for (Asset* slot : { player->GetLeftHand(), player->GetRightHand(), player->GetBackPack(),
				player->GetLeftShoulder(), player->GetRightShoulder() }) {
				add(add, slot);
			}
			for (auto& [name, world] : player->GetWorldAssets()) add(add, world.asset);
		}
		if (Map* map = framework ? framework->GetMap() : nullptr) {
			for (auto& [buildingName, building] : map->GetBuildings()) {
				if (!building) continue;
				for (Room* room : building->GetRooms()) {
					if (!room) continue;
					for (auto& [assetName, asset] : room->GetAssets()) add(add, asset);
				}
			}
		}
	}
}

void UForeverStoryFrameworkComponent::BroadcastToAllScripts(Event& event, RequestImplement& requestImplement, bool includeMain, const string& category) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToAllScripts")
	if (!story) return;
	// 资产脚本的game_start同时置scriptStarted，之后新建的资产在StartAssetScript里补发。
	const bool bGameStart = dynamic_cast<GameStartEvent*>(&event) != nullptr;
	// 全城约两万个脚本，绝大多数没有这种事件的触发器：先问一句ListensTo，不监听的直接跳过(省掉建上下文和逐个里程碑求触发条件)。
	const string& eventType = event.GetType();
	ForEachScript(includeMain, category, [&](Script* script, Asset* asset) {
		if (asset && bGameStart) {
			if (asset->IsScriptStarted()) return;
			asset->SetScriptStarted(true);
		}
		if (!script->ListensTo(eventType)) return;
		BroadcastToScript(event, script, requestImplement);
	});
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ForEachScript(bool includeMain, const string& category, const TFunctionRef<void(Script*, Asset*)>& visit) {
	if (!story) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());

	// 先把要访问的脚本收成快照，收完再逐个访问：visit里执行的Change可能往这些容器里加东西(spawn_npc加市民、grant_vehicle加车、
	// 资产脚本改容器内容)，边遍历边访问迭代器会失效。访问期间新建的脚本不在这一轮里(它们的game_start由补发队列管)。
	TArray<TPair<Script*, Asset*>> targets;
	auto visitOne = [&](Script* script) {
		if (script) targets.Emplace(script, nullptr);
		};

	// 只遍历category指定的那几类脚本(几千个岗位/日程/房间脚本全遍历一遍很慢)；空=全部。
	const uint32 kinds = ParseScriptKinds(category);

	if (includeMain && (kinds & KindMain)) visitOne(story->GetMainScript());

	if ((kinds & (KindOrganization | KindJob)) != 0) {
		if (Society* society = framework ? framework->GetSociety() : nullptr) {
			for (Organization* org : society->GetOrganizations()) {
				if (kinds & KindOrganization) visitOne(org->GetScript());
				if (kinds & KindJob) {
					for (Job* job : org->GetJobs()) {
						visitOne(job->GetScript());
					}
				}
			}
		}
	}

	// 每个市民独占持有一份Scheduler，Scheduler自己的Script(schedule_empty.script)。
	if (Populace* populace = (kinds & KindCitizen) ? (framework ? framework->GetPopulace() : nullptr) : nullptr) {
		for (Citizen* citizen : populace->GetCitizens()) {
			if (citizen && citizen->GetScheduler()) {
				visitOne(citizen->GetScheduler()->GetScript());
			}
		}
	}

	// 每辆车独占持有一份Script(读哪个脚本文件由它的VehicleMod决定)。
	if (Traffic* traffic = (kinds & KindVehicle) ? (framework ? framework->GetTraffic() : nullptr) : nullptr) {
		for (auto& [name, vehicle] : traffic->GetVehicles()) {
			if (vehicle) visitOne(vehicle->GetScript());
		}
	}

	// 只有spec.name非空的门才会有Script(见Core/map/door.md)，过滤掉纯自动门；电梯同理(spec指定了
	// 里程碑文件才有Script)。
	const bool wantBuildings = (kinds & (KindElevator | KindBuilding | KindRoom)) != 0;
	if (Map* map = (kinds & (KindDoor | KindElevator | KindBuilding | KindRoom | KindZone)) ? (framework ? framework->GetMap() : nullptr) : nullptr) {
		if (kinds & KindDoor) {
			for (Door* door : map->GetAllDoors()) {
				if (door) visitOne(door->GetScript());
			}
		}
		for (auto& [name, building] : map->GetBuildings()) {
			if (!wantBuildings) break;
			if (!building) continue;
			if (kinds & KindElevator) {
				for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
					if (cabin) visitOne(cabin->GetScript());
				}
				for (ElevatorFront* front : building->GetElevatorFronts()) {
					if (front) visitOne(front->GetScript());
				}
			}
			// 实体脚本(建筑/房间/园区)：收game_start、计时器等普通广播；它们的进出事件不走这里，
			// 只由BroadcastPlayerLocation发给被进出的那一个。
			if (kinds & KindBuilding) visitOne(building->GetScript());
			if (kinds & KindRoom) {
				for (Room* room : building->GetRooms()) {
					if (room) visitOne(room->GetScript());
				}
			}
		}
		if (kinds & KindZone) {
			for (auto& [name, zone] : map->GetZones()) {
				if (zone) visitOne(zone->GetScript());
			}
		}
	}

	// 资产(玩家身上/地上/房间里，含容器内容)带的脚本。
	TArray<Asset*> assets;
	if (kinds & KindAsset) CollectAllAssets(framework, assets);
	for (Asset* asset : assets) {
		if (asset->GetScript()) targets.Emplace(asset->GetScript(), asset);
	}

	for (const TPair<Script*, Asset*>& target : targets) visit(target.Key, target.Value);
}

std::string UForeverStoryFrameworkComponent::GetActiveTasks() {
	string tasks;
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::GetActiveTasks")
	ForEachScript(/*includeMain=*/true, string(), [&](Script* script, Asset*) {
		tasks += script->GetTask();
	});
	CORE_GUARD_END
	return tasks;
}

void UForeverStoryFrameworkComponent::StartAssetScript(Asset* asset) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::StartAssetScript")
	if (!story || !asset) return;
	if (asset->GetScript() && !asset->IsScriptStarted()) {
		asset->SetScriptStarted(true);
		AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
		RequestImplement requestImplement(
			framework ? framework->GetMap() : nullptr,
			framework ? framework->GetPopulace() : nullptr,
			framework ? framework->GetSociety() : nullptr,
			story,
			framework ? framework->GetIndustry() : nullptr,
			framework ? framework->GetTraffic() : nullptr,
			framework ? framework->GetPlayer() : nullptr);
		GameStartEvent event;
		BroadcastToScript(event, asset->GetScript(), requestImplement);
	}
	// 容器里的东西各有各的脚本。先拷贝名字列表：脚本里的Change可能改动容器。
	TArray<Asset*> children;
	for (auto& [childName, child] : asset->GetContents()) children.Add(child);
	for (Asset* child : children) StartAssetScript(child);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyAssetEvent(Asset* root, bool bGet, const string& result, Script* sender) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyAssetEvent")
	if (!story || !root) return;
	if (assetEventDepth >= kMaxAssetEventDepth) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverStoryFrameworkComponent::NotifyAssetEvent: nested asset event depth exceeded %d, dropped (do two scripts keep triggering each other?)"),
			kMaxAssetEventDepth);
		return;
	}

	// 先把整棵树摊平成快照再发：事件处理里的Change可能改动容器，边遍历边发不安全。
	struct FNode { string type; string name; Script* ownScript; };
	TArray<FNode> nodes;
	auto flatten = [&](auto&& self, Asset* asset) -> void {
		nodes.Add({ asset->GetType(), asset->GetName(), asset->GetScript() });
		for (auto& [childName, child] : asset->GetContents()) self(self, child);
	};
	flatten(flatten, root);

	assetEventDepth++;
	for (const FNode& node : nodes) {
		// 测试用：屏幕左上角显示。
		if (GEngine) {
			FString text = FString::Printf(TEXT("%s %s%s"), bGet ? TEXT("获取") : TEXT("失去"),
				UTF8_TO_TCHAR(node.name.c_str()), result == "success" ? TEXT("") : TEXT(" 失败"));
			GEngine->AddOnScreenDebugMessage(-1, 5.f, result == "success" ? FColor::Green : FColor::Red, text);
		}
		NotifyAssetResult(bGet, node.type, result, sender ? sender : node.ownScript);
	}
	assetEventDepth--;
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyThrowAsset(Asset* asset, const string& thrower) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyThrowAsset")
	if (!story || !asset || !asset->GetScript()) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	ThrowAssetEvent event(asset->GetType(), thrower);
	BroadcastToScript(event, asset->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyUseAsset(Asset* asset, const string& user) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyUseAsset")
	if (!story || !asset || !asset->GetScript()) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	UseAssetEvent event(asset->GetName(), asset->GetType(), user);
	BroadcastToScript(event, asset->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyWeaponFire(Weapon* weapon, const FWeaponFireInfo& info) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyWeaponFire")
	if (!story || !weapon || !weapon->GetScript()) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	WeaponFireEvent event(weapon->GetType());
	event.SetField("shooter", ValueType(info.shooter));
	event.SetField("sufferer", ValueType(info.sufferer));
	event.SetField("part", ValueType(info.part));
	event.SetField("distance", ValueType(static_cast<double>(info.distance)));
	event.SetField("pellet", ValueType(static_cast<double>(info.pellet)));
	event.SetVec3("asset", info.asset.X, info.asset.Y, info.asset.Z);
	event.SetVec3("fire", info.fire.X, info.fire.Y, info.fire.Z);
	event.SetVec3("hit", info.hit.X, info.hit.Y, info.hit.Z);
	event.SetVec3("direction", info.direction.X, info.direction.Y, info.direction.Z);
	event.SetVec3("normal", info.normal.X, info.normal.Y, info.normal.Z);
	BroadcastToScript(event, weapon->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyVehicleAction(Vehicle* vehicle, AActor* sender, const string& action, const FVector& position, const FVector& direction) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyVehicleAction")
	if (!story || !vehicle || action.empty()) return;
	ActorEvent event(action);
	event.SetField("vehicle", ValueType(string(vehicle->GetName())));
	event.SetVec3("position", position.X, position.Y, position.Z);
	event.SetVec3("direction", direction.X, direction.Y, direction.Z);
	TGuardValue<TWeakObjectPtr<AActor>> senderScope(eventSender, sender);
	BroadcastToVehicle(event, vehicle);
	CORE_GUARD_END
}

// ---- 任意Actor直接执行Change / 给脚本发事件 ----

UForeverStoryFrameworkComponent::FActorScriptState& UForeverStoryFrameworkComponent::GetActorState(AActor* actor) {
	FActorScriptState& state = actorStates.FindOrAdd(actor);
	if (!state.bDestroyHooked) {
		// Actor销毁时清掉它的登记，免得表越积越大(弱指针键本身不会悬空)。
		state.bDestroyHooked = true;
		actor->OnDestroyed.AddUniqueDynamic(this, &UForeverStoryFrameworkComponent::OnScriptActorDestroyed);
	}
	return state;
}

void UForeverStoryFrameworkComponent::OnScriptActorDestroyed(AActor* actor) {
	actorStates.Remove(actor);
}

void UForeverStoryFrameworkComponent::RegisterActorOwner(AActor* actor, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::RegisterActorOwner")
	if (!actor) return;
	GetActorState(actor).ownerKey = FindScriptKey(context.self);
	CORE_GUARD_END
}

Script* UForeverStoryFrameworkComponent::ResolveActorScript(AActor* caller) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ResolveActorScript")
	if (!caller) return nullptr;
	if (const FActorScriptState* state = actorStates.Find(caller)) {
		if (!state->ownerKey.empty()) return FindScriptByKey(state->ownerKey);
	}
	// 没登记过：载具/物品本身有自己的脚本。
	if (AVehicleElement* vehicleElement = Cast<AVehicleElement>(caller)) {
		return vehicleElement->GetVehicle() ? vehicleElement->GetVehicle()->GetScript() : nullptr;
	}
	if (AAssetElement* assetElement = Cast<AAssetElement>(caller)) {
		return assetElement->GetAsset() ? assetElement->GetAsset()->GetScript() : nullptr;
	}
	CORE_GUARD_END
	return nullptr;
}

namespace {
	// 登记的局部变量名能不能用：name被actor_event自己的事件名占用(ActorEvent::GetLocalValue)，登记了也读不到，警告并忽略。
	bool IsValidLocalName(const AActor* caller, const FString& name) {
		if (name.IsEmpty()) return false;
		if (name.Equals(TEXT("name"), ESearchCase::CaseSensitive)) {
			UE_LOG(LogTemp, Warning, TEXT("SetLocal(%s): \"name\" is reserved ($$local.name is the event name), ignored. Use another name."), *GetNameSafe(caller));
			return false;
		}
		return true;
	}
}

void UForeverStoryFrameworkComponent::SetActorLocal(AActor* caller, const FString& name, const FString& value) {
	if (!caller || !IsValidLocalName(caller, name)) return;
	FActorLocal& local = GetActorState(caller).locals.FindOrAdd(name);
	local.kind = FActorLocal::EKind::String;
	local.text = value;
}

void UForeverStoryFrameworkComponent::SetActorLocal(AActor* caller, const FString& name, double value) {
	if (!caller || !IsValidLocalName(caller, name)) return;
	FActorLocal& local = GetActorState(caller).locals.FindOrAdd(name);
	local.kind = FActorLocal::EKind::Number;
	local.number = value;
}

void UForeverStoryFrameworkComponent::SetActorLocal(AActor* caller, const FString& name, const FVector& value) {
	if (!caller || !IsValidLocalName(caller, name)) return;
	FActorLocal& local = GetActorState(caller).locals.FindOrAdd(name);
	local.kind = FActorLocal::EKind::Vector;
	local.vector = value;
}

void UForeverStoryFrameworkComponent::ClearActorLocals(AActor* caller) {
	if (FActorScriptState* state = actorStates.Find(caller)) state->locals.Reset();
}

void UForeverStoryFrameworkComponent::FillActorLocals(AActor* caller, ActorEvent& event) {
	const FActorScriptState* state = caller ? actorStates.Find(caller) : nullptr;
	if (!state) return;
	for (const TPair<FString, FActorLocal>& pair : state->locals) {
		const string name = TCHAR_TO_UTF8(*pair.Key);
		switch (pair.Value.kind) {
		case FActorLocal::EKind::String: event.SetField(name, ValueType(string(TCHAR_TO_UTF8(*pair.Value.text)))); break;
		case FActorLocal::EKind::Number: event.SetField(name, ValueType(pair.Value.number)); break;
		case FActorLocal::EKind::Vector: event.SetVec3(name, pair.Value.vector.X, pair.Value.vector.Y, pair.Value.vector.Z); break;
		}
	}
}

ScriptContext UForeverStoryFrameworkComponent::MakeActorContext(AActor* caller, const FString& scriptKey, ActorEvent& locals) {
	FillActorLocals(caller, locals);
	ScriptContext context;
	context.self = scriptKey.IsEmpty() ? ResolveActorScript(caller) : FindScriptByKey(string(TCHAR_TO_UTF8(*scriptKey)));
	context.system = story->GetSystemScript();
	context.global = story->GetGlobalScript();
	context.local = &locals;
	return context;
}

struct UForeverStoryFrameworkComponent::FCachedExpression {
	Expression expression;
	bool bParsed = false;
	bool bReported = false; // 求值出错已经报过一次
};

bool UForeverStoryFrameworkComponent::EvaluateAs(AActor* caller, const FString& scriptKey, const FString& expression, ValueType& out) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::EvaluateAs")
	if (!story || expression.IsEmpty()) return false;
	const string text = TCHAR_TO_UTF8(*expression);
	auto found = expressionCache.find(text);
	if (found == expressionCache.end()) {
		if (expressionCache.size() >= kMaxCachedExpressions) expressionCache.clear();
		auto entry = make_shared<FCachedExpression>();
		entry->bParsed = entry->expression.Parse(text); // 写错了也缓存，不会每帧重新解析、重新报
		if (!entry->bParsed) {
			UE_LOG(LogTemp, Warning, TEXT("Evaluate(%s): invalid expression \"%s\""), *GetNameSafe(caller), *expression);
		}
		found = expressionCache.emplace(text, move(entry)).first;
	}
	FCachedExpression& cached = *found->second;
	if (!cached.bParsed) return false;

	ActorEvent locals;
	const ScriptContext context = MakeActorContext(caller, scriptKey, locals);
	ErrorReport report;
	const bool bEvaluated = GuardData([&]() { out = cached.expression.EvaluateValue(context); }, report);
	if (!bEvaluated && !cached.bReported) {
		cached.bReported = true;
		UE_LOG(LogTemp, Warning, TEXT("Evaluate(%s) \"%s\": %s"), *GetNameSafe(caller), *expression, UTF8_TO_TCHAR(report.ToLine().c_str()));
	}
	return bEvaluated;
	CORE_GUARD_END
	return false;
}

bool UForeverStoryFrameworkComponent::ApplyActorChange(AActor* caller, const FString& changeJson) {
	return ApplyChangeAs(caller, FString(), changeJson);
}

bool UForeverStoryFrameworkComponent::ApplyChangeAs(AActor* caller, const FString& scriptKey, const FString& changeJson) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyChangeAs")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (!story || !framework || changeJson.IsEmpty()) return false;

	// 解析(按文本缓存)：一个对象或一个数组，条目写法同.script的"changes"。写错了是数据错误，只丢这一次调用。
	const string text = TCHAR_TO_UTF8(*changeJson);
	auto cached = actorChangeCache.find(text);
	if (cached == actorChangeCache.end()) {
		vector<Change*> parsed;
		ErrorReport report;
		const bool bParsed = GuardData([&]() {
			ErrorScope scope(kErrorScopeScript, "apply_change");
			JsonReader reader;
			JsonValue root;
			if (!reader.Parse(text, root, false)) {
				THROW_EXCEPTION(DataException, "apply_change: invalid JSON: " + text + ".\n");
			}
			if (!root.IsArray()) {
				JsonValue list;
				list.append(root);
				root = list;
			}
			parsed = Script::ParseChanges(root);
		}, report);
		if (!bParsed) {
			UE_LOG(LogTemp, Warning, TEXT("ApplyChange(%s): %s"), *GetNameSafe(caller), UTF8_TO_TCHAR(report.ToLine().c_str()));
			parsed.clear(); // 解析失败也记进缓存(空表)，同一段写错的文本不用每帧重新解析、重新报
		}
		cached = actorChangeCache.emplace(text, move(parsed)).first;
		if (!bParsed) return false;
	}
	if (cached->second.empty()) return false;

	ActorEvent locals;
	const ScriptContext context = MakeActorContext(caller, scriptKey, locals);
	TGuardValue<TWeakObjectPtr<AActor>> senderScope(eventSender, caller);
	// 拷一份指针再遍历：执行过程中可能再次进到这里(Change又生成Actor、Actor的BeginPlay又调ApplyChange)，缓存表会增长。
	const vector<Change*> changes = cached->second;
	for (Change* change : changes) framework->ApplyChange(change, context);
	return true;
	CORE_GUARD_END
	return false;
}

bool UForeverStoryFrameworkComponent::SendActorEvent(AActor* caller, const FString& name) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::SendActorEvent")
	if (!story || !caller || name.IsEmpty()) return false;
	Script* owner = ResolveActorScript(caller);
	if (!owner) return false;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	ActorEvent event(string(TCHAR_TO_UTF8(*name)));
	FillActorLocals(caller, event);
	TGuardValue<TWeakObjectPtr<AActor>> senderScope(eventSender, caller);
	BroadcastToScript(event, owner, requestImplement);
	return true;
	CORE_GUARD_END
	return false;
}

void UForeverStoryFrameworkComponent::NotifyAssetResult(bool bGet, const string& type, const string& result, Script* sender) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyAssetResult")
	if (!story || !sender) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	if (bGet) {
		GetAssetEvent event(type, result);
		BroadcastToScript(event, sender, requestImplement);
	}
	else {
		LoseAssetEvent event(type, result);
		BroadcastToScript(event, sender, requestImplement);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastGlobalMessage(const string& message, const string& category) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastGlobalMessage")
	if (!story) return;
	if (globalMessageDepth >= kMaxGlobalMessageDepth) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverStoryFrameworkComponent::BroadcastGlobalMessage: nested global_message depth exceeded %d, dropped \"%s\" (do two milestones keep triggering each other?)"),
			kMaxGlobalMessageDepth, UTF8_TO_TCHAR(message.c_str()));
		return;
	}

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	GlobalMessageEvent event(message);
	globalMessageDepth++;
	BroadcastToAllScripts(event, requestImplement, /*includeMain=*/true, category);
	globalMessageDepth--;
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastWeatherChange(const string& weather, double intensity) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastWeatherChange")
	if (!story) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	WeatherChangeEvent event(weather, intensity);
	BroadcastToAllScripts(event, requestImplement, /*includeMain=*/true);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastToEveryone(Event& event) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToEveryone")
	if (!story) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	BroadcastToAllScripts(event, requestImplement, /*includeMain=*/true);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::OptionDialog(const FString& name, const FString& option) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::OptionDialog")
	if (!story || !GEngine || IsPlayerDead()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Populace* populace = framework ? framework->GetPopulace() : nullptr;

	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		populace,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	string nameUtf8 = TCHAR_TO_UTF8(*name);
	string optionUtf8 = TCHAR_TO_UTF8(*option);
	OptionDialogEvent event(nameUtf8, optionUtf8);

	auto matchOne = [&](Script* script) {
		if (!script) return;
		ScriptContext context;
		context.self = script;
		context.system = story->GetSystemScript();
		context.global = story->GetGlobalScript();
		context.local = &event;
		ProcessScriptActions(framework, script->MatchEvent(&event, context, &requestImplement), context);
		};

	matchOne(story->GetMainScript());

	Citizen* target = populace ? populace->FindCitizenByName(nameUtf8) : nullptr;
	if (target && target->GetScheduler()) {
		matchOne(target->GetScheduler()->GetScript());
	}
	// 岗位的Job脚本：工作中的市民可以在自己岗位的Job脚本里加选项，
	// 点击事件也要发给它。
	if (target && target->GetJob()) {
		matchOne(target->GetJob()->GetScript());
	}

	// name也可能是一辆车(车辆自己的脚本可以给自己加选项，比如"上车")，额外匹配它自己的Script，和其它分支并列。
	Traffic* traffic = framework ? framework->GetTraffic() : nullptr;
	Vehicle* targetVehicle = traffic ? traffic->FindVehicleByName(nameUtf8) : nullptr;
	if (targetVehicle && targetVehicle->GetScript()) {
		matchOne(targetVehicle->GetScript());
	}

	// name也可能是一扇门的交互名(见door_shop_entrance.script的"敲门"选项)，额外匹配它的Script。
	Map* map = framework ? framework->GetMap() : nullptr;
	Door* targetDoor = map ? map->FindDoorByName(nameUtf8) : nullptr;
	if (targetDoor && targetDoor->GetScript()) {
		matchOne(targetDoor->GetScript());
	}

	// 资产：name是场景里一个带脚本的资产的名字(靠近它弹出的选项)。
	if (UForeverAssetFrameworkComponent* assetFramework = framework ? framework->GetAssetFramework() : nullptr) {
		if (AAssetElement* element = assetFramework->FindElementByName(name)) {
			if (Asset* asset = element->GetAsset()) matchOne(asset->GetScript());
		}
	}

	// 电梯：name是电梯的交互名("<building名> 电梯<n>")。
	ElevatorCabin* targetCabin = map ? map->FindElevatorCabinByName(nameUtf8) : nullptr;
	if (targetCabin && targetCabin->GetScript()) {
		matchOne(targetCabin->GetScript());
	}
	// 电梯门口："<building名> 电梯<n>门口"，和轿厢是两个实体，各自的Script只收自己名字的点击。
	ElevatorFront* targetFront = map ? map->FindElevatorFrontByName(nameUtf8) : nullptr;
	if (targetFront && targetFront->GetScript()) {
		matchOne(targetFront->GetScript());
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastNpcArrive(Citizen* citizen, Room* room) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastNpcArrive")
	if (!room) return;
	BroadcastNpcArrive(citizen, room->GetAddress());
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastNpcArrive(Citizen* citizen, const string& address) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastNpcArrive")
	if (!story || !GEngine || !citizen || address.empty()) return;
	if (npcArriveDepth >= kMaxNpcArriveDepth) {
		UE_LOG(LogTemp, Warning, TEXT("npc_arrive nesting too deep, dropped."));
		return;
	}

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	NpcArriveEvent event(citizen->GetName(), address);
	npcArriveDepth++;
	if (citizen->GetScheduler()) BroadcastToScript(event, citizen->GetScheduler()->GetScript(), requestImplement);
	if (citizen->GetJob()) BroadcastToScript(event, citizen->GetJob()->GetScript(), requestImplement);
	npcArriveDepth--;
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastMeeting(Citizen* citizen, bool bStart, const string& party, const string& address) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastMeeting")
	if (!story || !GEngine || !citizen || !citizen->GetScheduler()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	// 家的地址随事件带给脚本($$local.home)：散会后npc_navigate回家用，脚本里没有"家"这个关键字。
	const string home = citizen->GetRoom() ? citizen->GetRoom()->GetAddress() : string();
	if (bStart) {
		MeetingStartEvent event(party, address, home);
		BroadcastToScript(event, citizen->GetScheduler()->GetScript(), requestImplement);
	}
	else {
		MeetingEndEvent event(party, address, home);
		BroadcastToScript(event, citizen->GetScheduler()->GetScript(), requestImplement);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastExecuteTask(Citizen* citizen, const string& task, const string& destination) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastExecuteTask")
	if (!story || !GEngine || !citizen || !citizen->GetJob()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	// 只发给被派任务的员工自己的Job脚本。
	ExecuteTaskEvent event(task, destination);
	BroadcastToScript(event, citizen->GetJob()->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastTaskComplete(Organization* organization, const string& task, const string& destination,
	const string& worker, const string& origin) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastTaskComplete")
	if (!story || !GEngine || !organization || !organization->GetScript()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	// 只发给派任务的组织自己的脚本。
	TaskCompleteEvent event(task, destination, worker, origin);
	BroadcastToScript(event, organization->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastTaskFailed(Organization* organization, const string& task, const string& destination,
	const string& worker, const string& origin, const string& reason) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastTaskFailed")
	if (!story || !GEngine || !organization || !organization->GetScript()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	TaskFailedEvent event(task, destination, worker, origin, reason);
	BroadcastToScript(event, organization->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastCitizenDecease(const FString& name, const FString& reason) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastCitizenDecease")
	CitizenDeceaseEvent event(string(TCHAR_TO_UTF8(*name)), string(TCHAR_TO_UTF8(*reason)));
	BroadcastCitizenDecease(event);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastCitizenDecease(CitizenDeceaseEvent& event) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastCitizenDecease")
	if (!story || !GEngine) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());

	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	const string nameUtf8 = event.GetName();

	auto matchOne = [&](Script* script) {
		if (!script) return;
		ScriptContext context;
		context.self = script;
		context.system = story->GetSystemScript();
		context.global = story->GetGlobalScript();
		context.local = &event;
		ProcessScriptActions(framework, script->MatchEvent(&event, context, &requestImplement), context);
		};

	// 和OptionDialog同一个模式：主线脚本 + 死者自己的Scheduler脚本(按name找)。死亡时只销毁了
	// UE侧的Actor，Core里的Citizen还在(标记为死亡)，这时它的Scheduler脚本仍然有效。
	matchOne(story->GetMainScript());

	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	Citizen* target = populace ? populace->FindCitizenByName(nameUtf8) : nullptr;
	if (target && target->GetScheduler()) {
		matchOne(target->GetScheduler()->GetScript());
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastCitizenInjured(CitizenInjuredEvent& event) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastCitizenInjured")
	if (!story || !GEngine) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());

	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	// 和citizen_decease一样：主线脚本 + 受伤者自己的Scheduler脚本(按name找)。
	if (story->GetMainScript()) BroadcastToScript(event, story->GetMainScript(), requestImplement);
	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	Citizen* target = populace ? populace->FindCitizenByName(event.GetName()) : nullptr;
	if (target && target->GetScheduler() && target->GetScheduler()->GetScript()) {
		BroadcastToScript(event, target->GetScheduler()->GetScript(), requestImplement);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastFleeStart(const string& name, const string& from, const string& destination) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastFleeStart")
	if (!story || !GEngine) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	Citizen* target = populace ? populace->FindCitizenByName(name) : nullptr;
	if (!target || !target->GetScheduler() || !target->GetScheduler()->GetScript()) return;
	FleeStartEvent event(name, from, destination);
	BroadcastToScript(event, target->GetScheduler()->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastFleeEnd(const string& name, const string& from, const string& reason) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastFleeEnd")
	if (!story || !GEngine) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	Citizen* target = populace ? populace->FindCitizenByName(name) : nullptr;
	if (!target || !target->GetScheduler() || !target->GetScheduler()->GetScript()) return;
	FleeEndEvent event(name, from, reason);
	BroadcastToScript(event, target->GetScheduler()->GetScript(), requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyControlChange(const ChangeControlChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyControlChange")
	FString name = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetName(), context)).data());
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	Citizen* target = populace ? populace->FindCitizenByName(TCHAR_TO_UTF8(*name)) : nullptr;

	// 开车/坐车中换人：先强制下车(不做遮挡判定，同teleport_player)，不然原来的角色会一直隐身、没碰撞地留在上车的地方；
	// 换走以后他从下车的地方走回家。目标就是自己时只下车。目标找不到就不动，免得白白下车。
	APlayerController* controller = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	Citizen* rider = nullptr;
	if (target && target->IsActive() && controller && Cast<AVehicleElement>(controller->GetPawn()) && framework->GetTrafficFramework()) {
		rider = framework->GetControlledCitizen();
		framework->GetTrafficFramework()->ApplyLeaveVehicle(FString(), controller, /*bForce=*/true);
	}
	if (!PossessCitizenByName(name)) {
		debugf(DebugLevel::Warning, "ChangeControlChange target citizen not found: %s.\n", TCHAR_TO_UTF8(*name));
	}
	if (rider && framework->GetPopulaceFramework()) framework->GetPopulaceFramework()->WalkHomeFromHere(rider); // 没换成(还是他)就不走
	CORE_GUARD_END
}

ACitizenElement* UForeverStoryFrameworkComponent::PossessCitizenByName(const FString& name) {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverPopulaceFrameworkComponent* populaceFramework = framework ? framework->GetPopulaceFramework() : nullptr;
	if (!populaceFramework) return nullptr;

	ACitizenElement* target = populaceFramework->FindOrSpawnCitizenByName(name);
	if (!target) return nullptr;

	if (APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0)) {
		playerController->Possess(target);
	}
	// 切换控制权时建筑近处LOD可能还没建完(如游戏刚开始)，玩家会先掉到没有细节的地面上：
	// 请求冻结世界直到LOD切换队列清空，见UForeverBuildingFrameworkComponent::RequestFreezeUntilLodSettled。
	if (framework->GetBuildingFramework()) {
		framework->GetBuildingFramework()->RequestFreezeUntilLodSettled();
	}
	return target;
}

void UForeverStoryFrameworkComponent::ApplyStartPuzzle(const StartPuzzleChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyStartPuzzle")
	FString puzzleId = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetPuzzle(), context)).data());
	// param是剧情脚本给小游戏的启动参数，空串表示脚本没传，不求值
	FString param;
	if (!change->GetParam().empty()) {
		param = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetParam(), context)).data());
	}

	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (!playerController || !playerController->GetPuzzleWidget()) return;
	// 玩家死了(比如player_decease的处理里)：没人玩，不开，也不发puzzle_result。
	if (IsPlayerDead()) {
		UE_LOG(LogTemp, Warning, TEXT("start_puzzle %s: the player is dead, ignored."), *puzzleId);
		return;
	}

	puzzleOwnerKey = FindScriptKey(context.self);
	playerController->GetPuzzleWidget()->StartPuzzle(puzzleId, param);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::NotifyPuzzleFinished(PuzzleResultEvent& event) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::NotifyPuzzleFinished")
	if (!story || puzzleOwnerKey.empty()) return;
	Script* owner = FindScriptByKey(puzzleOwnerKey);
	puzzleOwnerKey.clear();
	if (!owner) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	BroadcastToScript(event, owner, requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastPartyLeader(Event& event, Citizen* citizen, const Citizen* controlled) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastPartyLeader")
	if (!story) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	BroadcastToScript(event, story->GetMainScript(), requestImplement);
	if (citizen && citizen != controlled && citizen->GetScheduler()) {
		BroadcastToScript(event, citizen->GetScheduler()->GetScript(), requestImplement);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplySendSms(const SendSmsChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplySendSms")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!change || !player || !player->GetTime()) return;
	const string from = ToString(EvaluateExpression(change->GetFrom(), context));
	const string to = ToString(EvaluateExpression(change->GetTo(), context));
	if (from.empty() || to.empty()) {
		UE_LOG(LogTemp, Warning, TEXT("send_sms: 发件人或收件人为空(from=%s to=%s)，没有发送。"), UTF8_TO_TCHAR(from.c_str()), UTF8_TO_TCHAR(to.c_str()));
		return;
	}
	const string content = change->GetContent().empty() ? string() : ToString(EvaluateExpression(change->GetContent(), context));
	const string label = change->GetLabel().empty() ? string() : ToString(EvaluateExpression(change->GetLabel(), context));
	vector<string> options;
	for (const string& option : change->GetOptions()) options.push_back(ToString(EvaluateExpression(option, context)));
	// 记下执行这条Change的脚本，玩家回复时把receive_sms送回给它(键跨存档有效，见FindScriptKey)。
	player->GetSms().Send(from, to, content, options, label, FindScriptKey(context.self), *player->GetTime());
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::DeliverSms(const Citizen* controlled) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::DeliverSms")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	Populace* populace = framework ? framework->GetPopulace() : nullptr;
	if (!story || !player) return;
	SmsStore& sms = player->GetSms();

	RequestImplement requestImplement(
		framework->GetMap(), populace, framework->GetSociety(), story, framework->GetIndustry(), framework->GetTraffic(), player);
	// 收到短信的脚本可能又send_sms：一帧最多排8轮，剩下的留到下一帧(队列在Core里，不会丢)。
	for (int round = 0; round < 8; round++) {
		const vector<SmsDelivery> deliveries = sms.ConsumeDeliveries();
		if (deliveries.empty()) break;
		for (const SmsDelivery& delivery : deliveries) {
			const SmsMessage* found = sms.Find(delivery.id);
			if (!found) continue; // 已经被上限挤掉了
			// 拷出来：脚本处理事件时可能又发短信，SmsStore的vector扩容后指针就失效了。
			const SmsMessage message = *found;
			const SmsMessage* originalPtr = message.replyTo >= 0 ? sms.Find(message.replyTo) : nullptr;
			const string original = originalPtr ? originalPtr->content : string();
			const int option = originalPtr ? originalPtr->reply : -1;

			Citizen* recipient = populace ? populace->FindCitizenByName(message.to) : nullptr;
			if (controlled && (recipient == controlled || message.to == controlled->GetName())) {
				// 玩家自己收短信不发事件：左上角提示一下，手机桌面有角标。
				if (GEngine) {
					GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Cyan,
						FString::Printf(TEXT("收到 %s 的短信"), UTF8_TO_TCHAR(message.from.c_str())));
				}
				continue;
			}

			ReceiveSmsEvent event(message.from, message.to, message.label, message.content, static_cast<int>(message.id),
				option, static_cast<int>(message.replyTo), original);
			Script* ownScripts[2] = {
				recipient && recipient->GetScheduler() ? recipient->GetScheduler()->GetScript() : nullptr,
				recipient && recipient->GetJob() ? recipient->GetJob()->GetScript() : nullptr,
			};
			const bool recipientActive = recipient && recipient->IsActive();
			vector<Script*> targets;
			if (recipientActive) {
				for (Script* script : ownScripts) if (script) targets.push_back(script);
			}
			if (!delivery.extraScript.empty()) {
				Script* extra = FindScriptByKey(delivery.extraScript);
				const bool isOwn = extra && (extra == ownScripts[0] || extra == ownScripts[1]);
				// 收件人已死亡/离城时，他本人的脚本一律不发；其余发件脚本(主线剧情、组织等)照常收到回复。
				if (extra && !(isOwn && !recipientActive) && find(targets.begin(), targets.end(), extra) == targets.end()) targets.push_back(extra);
			}
			for (Script* script : targets) BroadcastToScript(event, script, requestImplement);
		}
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyOpenShop(const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyOpenShop")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Society* society = framework ? framework->GetSociety() : nullptr;
	if (!society) return;
	Organization* organization = society->FindOrganizationOfJobScript(context.self);
	if (!organization) {
		UE_LOG(LogTemp, Warning, TEXT("open_shop: the script is not a Job script, ignored."));
		return;
	}

	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (!playerController || !playerController->GetShopWidget()) return;
	if (IsPlayerDead()) {
		UE_LOG(LogTemp, Warning, TEXT("open_shop: the player is dead, ignored."));
		return;
	}
	playerController->GetShopWidget()->OpenShop(organization);
	CORE_GUARD_END
}

namespace {
	// open_widget/close_widget的widget字段 -> 界面类。路径只写包路径时补上蓝图生成类的名字(<名>_C)，同spawn_actor。
	UClass* LoadModWidgetClass(const string& value, const TCHAR* changeName) {
		return UModWidgetLibrary::LoadWidgetClass(UTF8_TO_TCHAR(value.c_str()), changeName);
	}
}

void UForeverStoryFrameworkComponent::ApplyOpenWidget(const OpenWidgetChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyOpenWidget")
	UWorld* world = GetWorld();
	if (!world || change->GetWidget().empty()) return;
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(world->GetFirstPlayerController());
	if (!playerController) return;
	UClass* widgetClass = LoadModWidgetClass(ToString(EvaluateExpression(change->GetWidget(), context)), TEXT("open_widget"));
	if (!widgetClass) return;
	bool bModal = true;
	if (!change->GetModal().empty()) bModal = ToBool(EvaluateExpression(change->GetModal(), context));
	const FString scriptKey = UTF8_TO_TCHAR(FindScriptKey(context.self).c_str());
	playerController->ShowModWidget(nullptr, widgetClass, bModal, scriptKey);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyCloseWidget(const CloseWidgetChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyCloseWidget")
	UWorld* world = GetWorld();
	if (!world || change->GetWidget().empty()) return;
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(world->GetFirstPlayerController());
	if (!playerController) return;
	UClass* widgetClass = LoadModWidgetClass(ToString(EvaluateExpression(change->GetWidget(), context)), TEXT("close_widget"));
	if (widgetClass) playerController->HideModWidgetsOfClass(widgetClass);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplySpawnActor(const SpawnActorChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplySpawnActor")
	UWorld* world = GetWorld();
	if (!world || change->GetAssetPath().empty()) return;

	// 网格也行：生成一个只有这个网格的Actor(ModProp)。
	const string animPath = change->GetAnimPath().empty() ? string() : ToString(EvaluateExpression(change->GetAnimPath(), context));
	const FModAsset asset = UModAssetSubsystem::Load(this, ToString(EvaluateExpression(change->GetAssetPath(), context)), animPath, TEXT("spawn_actor"));
	UClass* actorClass = ModProp::ActorClassOf(asset);
	if (!actorClass) return;

	FVector location;
	if (change->GetPosition().empty() ||
		!FForeverDamage::ParseVec3(ToString(EvaluateExpression(change->GetPosition(), context)), location)) {
		UE_LOG(LogTemp, Warning, TEXT("spawn_actor: position missing or invalid, skipped."));
		return;
	}
	FRotator rotation = FRotator::ZeroRotator;
	if (!change->GetDirection().empty()) {
		FVector direction;
		if (FForeverDamage::ParseVec3(ToString(EvaluateExpression(change->GetDirection(), context)), direction) && !direction.IsNearlyZero()) {
			rotation = FRotationMatrix::MakeFromX(direction).Rotator();
		}
	}
	float scale = 1.f;
	if (!change->GetScale().empty()) scale = static_cast<float>(ToDouble(EvaluateExpression(change->GetScale(), context)));
	if (scale <= 0.f) scale = 1.f;

	float speed = 0.f;
	if (!change->GetSpeed().empty()) speed = static_cast<float>(ToDouble(EvaluateExpression(change->GetSpeed(), context)));
	float lifetime = 0.f;
	if (!change->GetLifetime().empty()) lifetime = static_cast<float>(ToDouble(EvaluateExpression(change->GetLifetime(), context)));

	const FTransform transform(rotation, location, FVector(scale));
	// Instigator：触发这次执行的Actor(载具脚本响应载具动作=这辆车；蓝图调ApplyChange=那个Actor或它的Instigator)，
	// 没有(普通脚本事件)就是玩家当前操控的Pawn。弹射物靠它忽略发射者自己。
	APawn* instigator = nullptr;
	if (AActor* sender = eventSender.Get()) {
		instigator = Cast<APawn>(sender);
		if (!instigator) instigator = sender->GetInstigator();
	}
	if (!instigator) instigator = UGameplayStatics::GetPlayerPawn(world, 0);
	// 延迟生成：BeginPlay之前先登记所属脚本、写好初速度，Actor的BeginPlay里就能调ApplyChange/SendScriptEvent。
	AActor* actor = world->SpawnActorDeferred<AActor>(actorClass, transform, nullptr, instigator,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!actor) return;
	ModProp::SetupActor(actor, asset);
	RegisterActorOwner(actor, context);
	if (speed > 0.f) {
		if (UProjectileMovementComponent* movement = actor->FindComponentByClass<UProjectileMovementComponent>()) {
			movement->InitialSpeed = speed;
			movement->MaxSpeed = FMath::Max(movement->MaxSpeed, speed);
		}
	}
	actor->FinishSpawning(transform);
	if (lifetime > 0.f) actor->SetLifeSpan(lifetime);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyPayWage(const PayWageChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyPayWage")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Society* society = framework ? framework->GetSociety() : nullptr;
	Citizen* citizen = framework ? framework->GetControlledCitizen() : nullptr;
	if (!society || !citizen) return;
	Organization* organization = society->FindOrganizationOfJobScript(context.self);
	if (!organization) {
		UE_LOG(LogTemp, Warning, TEXT("pay_wage: the script is not a Job script, ignored."));
		return;
	}

	// 表达式写错(比如变量漏了$$前缀被当成字符串去做算术)会抛异常，脚本数据错误不能把游戏带崩。
	int64_t amount = 0;
	try {
		amount = static_cast<int64_t>(ToInt(EvaluateExpression(change->GetAmount(), context)));
	}
	catch (const std::exception& e) {
		UE_LOG(LogTemp, Warning, TEXT("pay_wage: amount expression failed (%s), ignored."), UTF8_TO_TCHAR(e.what()));
		return;
	}
	Economy::PayWage(*society, organization, citizen, amount);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyEnterVehicle(const EnterVehicleChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyEnterVehicle")
	FString name = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetVehicle(), context)).data());

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverTrafficFrameworkComponent* trafficFramework = framework ? framework->GetTrafficFramework() : nullptr;
	if (!trafficFramework) return;

	APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!playerController) return;

	trafficFramework->ApplyEnterVehicle(name, playerController);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyBoardVehicle(const BoardVehicleChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyBoardVehicle")
	FString name = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetVehicle(), context)).data());

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverTrafficFrameworkComponent* trafficFramework = framework ? framework->GetTrafficFramework() : nullptr;
	APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!trafficFramework || !playerController) return;

	trafficFramework->ApplyBoardVehicle(name, playerController);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyLeaveVehicle(const LeaveVehicleChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyLeaveVehicle")
	FString name = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetVehicle(), context)).data());

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverTrafficFrameworkComponent* trafficFramework = framework ? framework->GetTrafficFramework() : nullptr;
	APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!trafficFramework || !playerController) return;

	trafficFramework->ApplyLeaveVehicle(name, playerController, /*bForce=*/false);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ApplyForceLeave(const ForceLeaveChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyForceLeave")
	FString name;
	if (!change->GetVehicle().empty()) {
		name = UTF8_TO_TCHAR(ToString(EvaluateExpression(change->GetVehicle(), context)).data());
	}

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverTrafficFrameworkComponent* trafficFramework = framework ? framework->GetTrafficFramework() : nullptr;
	APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!trafficFramework || !playerController) return;

	trafficFramework->ApplyLeaveVehicle(name, playerController, /*bForce=*/true);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastToVehicle(Event& event, Vehicle* vehicle) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToVehicle")
	if (!story || !vehicle || !vehicle->GetScript()) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	BroadcastToScript(event, vehicle->GetScript(), requestImplement);
	CORE_GUARD_END
}

bool UForeverStoryFrameworkComponent::EnqueueDialog(const Dialog* dialog, const ScriptContext& context, int32 insertIndex,
	FDialogHistoryGroupRef& history, bool bParentRecord) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::EnqueueDialog")
	if (!dialog) return false;

	// Dialog自己的condition：非空且求值为假就整段不展示(求值时机是入队的这一刻，所以同一个里程碑里
	// 排在前面的changes已经生效，见Script::MatchEvent先放changes再放dialogs)。
	if (!dialog->GetCondition().empty() && !EvaluateExpressionBool(dialog->GetCondition(), context)) return false;

	// self/system指向长期存活的Script*/systemScript，照抄传入的context；local指向调用方栈上的Event，
	// 这次调用一结束就悬垂，强制清空。
	ScriptContext deferredContext = context;
	deferredContext.local = nullptr;

	// 对话历史：入队(求值)的这一刻就记，没播完/被跳时间清掉的也在。record逐层取"与"：Dialog的、台词的、选项的，
	// 选项为false时它下面嵌套的一切都不记(SelectDialogOption把选项的结果当bParentRecord传下去)。见Core/story/dialog_history.md。
	const bool bDialogRecord = bParentRecord && dialog->GetRecord();
	AForeverFrameworkActor* historyFramework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* historyPlayer = historyFramework ? historyFramework->GetPlayer() : nullptr;
	DialogHistory* historyStore = story ? &story->GetDialogHistory() : nullptr;
	const Time historyTime = historyPlayer && historyPlayer->GetTime() ? *historyPlayer->GetTime() : Time();
	auto ensureGroup = [&]() {
		if (history.group < 0) history.group = historyStore->BeginGroup(historyTime, history.sourceKind, history.sourceName, history.option);
		return history.group;
	};

	TArray<FPendingItem> items;
	Script* ownerScript = dynamic_cast<Script*>(deferredContext.self);
	for (Section section : dialog->GetDialogs()) {
		FPendingItem item;
		item.context = deferredContext;
		item.ownerScript = ownerScript;

		if (section.IsBranch()) {
			item.bBranch = true;
			vector<string> recordedTexts;
			for (const Option& option : section.GetOptions()) {
				// 分支选项的condition：求值为假的选项不出现。
				if (!option.GetCondition().empty() && !EvaluateExpressionBool(option.GetCondition(), context)) continue;
				string textUtf8 = ToString(EvaluateExpression(option.GetOption(), context));
				const bool bRecord = historyStore && bDialogRecord && option.GetRecord();
				item.optionHistory.Add(bRecord ? static_cast<int32>(recordedTexts.size()) : -1);
				if (bRecord) recordedTexts.push_back(textUtf8);
				item.optionTexts.Add(UTF8_TO_TCHAR(textUtf8.data()));
				item.options.Add(option);
			}
			if (item.options.Num() > 0 && !recordedTexts.empty()) item.historyLine = historyStore->AddOptions(ensureGroup(), recordedTexts);
		}
		else {
			section.EvaluateText(context);
			auto [speaker, content, label, voice] = section.GetSpeaking();
			item.speaker = UTF8_TO_TCHAR(speaker.data());
			item.content = UTF8_TO_TCHAR(content.data());
			item.label = label;
			item.voice = UTF8_TO_TCHAR(voice.data());
			item.background = section.GetBackground();
			item.bInterrupt = section.GetInterrupt();
			// 玩家死了：后台台词(路人闲聊)没人听，直接丢；前台的照常入队，压到复活以后再播。
			if (item.background > 0.f && IsPlayerDead()) continue;
			if (historyStore && bDialogRecord && section.GetRecord()) {
				if (item.background > 0.f) historyStore->AddBackground(historyTime, speaker, content);
				else historyStore->AddLine(ensureGroup(), speaker, content);
			}
		}
		item.history = history;
		item.id = ++nextItemId;

		// 分支的选项全被condition过滤掉了：没有可点的选项，整个分支跳过，免得界面卡在空选项上。
		if (item.bBranch && item.options.Num() == 0) continue;

		items.Add(MoveTemp(item));
	}

	// 打断：同一个Dialog里的台词仍按顺序走，带interrupt的台词等本Dialog前面的条目走完、轮到它时才打断。
	// 所以只有开头连续带interrupt的那几句不排队，插到pendingQueue队头(正在显示的前台台词/分支被挤到后面，
	// 相当于塞回队列，之后从头重新显示)；从第一句不带interrupt的开始，后面全部照常插到insertIndex。
	// 后台的打断在它从pendingQueue队首转进backgroundQueue时生效，见ShowCurrentItem。
	int32 leadCount = 0;
	while (leadCount < items.Num() && !items[leadCount].bBranch && items[leadCount].bInterrupt) leadCount++;

	TArray<FPendingItem> lead;
	for (int32 i = 0; i < leadCount; i++) lead.Add(MoveTemp(items[i]));
	items.RemoveAt(0, leadCount);

	insertIndex = FMath::Clamp(insertIndex, 0, pendingQueue.Num());
	pendingQueue.Insert(items, insertIndex);
	if (lead.Num() > 0) pendingQueue.Insert(lead, 0);
	return lead.Num() > 0;
	CORE_GUARD_END
	return false;
}

void UForeverStoryFrameworkComponent::ShowDialog(const Dialog* dialog, const ScriptContext& context, FDialogHistoryGroupRef* historyGroup) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ShowDialog")
	FDialogHistoryGroupRef ownGroup;
	FDialogHistoryGroupRef& history = historyGroup ? *historyGroup : ownGroup;
	if (!history.bSourceResolved) {
		ResolveHistorySource(context, history);
		history.bSourceResolved = true;
	}
	bool wasEmpty = pendingQueue.Num() == 0;
	const bool interrupted = EnqueueDialog(dialog, context, pendingQueue.Num(), history, true);
	// 开头有打断的台词插到了队头：重新显示(前台换句；后台的由ShowCurrentItem转走去打断后台)，重复显示同一项没有副作用。
	if (wasEmpty || interrupted) {
		ShowCurrentItem();
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ResolveHistorySource(const ScriptContext& context, FDialogHistoryGroupRef& history) const {
	// 只有option_dialog特殊处理：点的是谁(按OptionDialog同样的顺序查)、点的哪个选项；查不到/没有显示名的留空，界面上算"其他"。
	if (!context.local || context.local->GetType() != "option_dialog") return;
	const OptionDialogEvent* event = static_cast<const OptionDialogEvent*>(context.local);
	const string& name = event->GetName();
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (!framework) return;
	auto set = [&](const char* kind, const string& display) {
		if (display.empty()) return false;
		history.sourceKind = kind;
		history.sourceName = display;
		history.option = event->GetOption();
		return true;
	};
	Populace* populace = framework->GetPopulace();
	if (Citizen* citizen = populace ? populace->FindCitizenByName(name) : nullptr) { if (set("citizen", citizen->GetName())) return; }
	Traffic* traffic = framework->GetTraffic();
	if (Vehicle* vehicle = traffic ? traffic->FindVehicleByName(name) : nullptr) { if (set("vehicle", vehicle->GetDisplayName())) return; }
	Map* map = framework->GetMap();
	if (Door* door = map ? map->FindDoorByName(name) : nullptr) { if (set("door", door->GetInteractName())) return; }
	if (UForeverAssetFrameworkComponent* assetFramework = framework->GetAssetFramework()) {
		if (AAssetElement* element = assetFramework->FindElementByName(UTF8_TO_TCHAR(name.c_str()))) {
			if (Asset* asset = element->GetAsset()) { if (set("asset", asset->GetDisplayName())) return; }
		}
	}
	if (ElevatorCabin* cabin = map ? map->FindElevatorCabinByName(name) : nullptr) { if (set("elevator_cabin", cabin->GetInteractName())) return; }
	if (ElevatorFront* front = map ? map->FindElevatorFrontByName(name) : nullptr) { set("elevator_front", front->GetInteractName()); }
}

void UForeverStoryFrameworkComponent::AdvanceDialog() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::AdvanceDialog")
	if (pendingQueue.Num() == 0) return;

	std::string finishedLabel = pendingQueue[0].bBranch ? std::string() : pendingQueue[0].label;
	pendingQueue.RemoveAt(0);
	// 先广播再显示下一项：命中的milestone如果又弹出对话，会通过ShowDialog排到队尾(队列空时
	// ShowDialog自己就显示)；下面的ShowCurrentItem重复显示同一项没有副作用。
	if (!finishedLabel.empty()) BroadcastSpeakingFinish(finishedLabel);
	ShowCurrentItem();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastPlayerLocation(Event& event, const string& kind, const string& name, bool entering,
	Script* target) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastPlayerLocation")
	if (!story) return;

	if (Script* systemScript = story->GetSystemScript()) {
		string key = "player." + kind;
		if (entering) {
			systemScript->SetValue(key, ValueType(name));
		}
		else {
			const ValueType* current = systemScript->FindValue(key);
			if (current && ToString(*current) == name) systemScript->SetValue(key, ValueType(string()));
		}
	}

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	BroadcastToScript(event, target, requestImplement);
	CORE_GUARD_END
}

string UForeverStoryFrameworkComponent::FindScriptKey(const Container* script) const {
	if (!script) return string();
	// 脚本自己记着它的稳定键：第一次算出来存进去，之后(对自己建/删计时器、小游戏归属)不做任何查找。
	const Script* self = dynamic_cast<const Script*>(script);
	if (self && !self->GetStableKey().empty()) return self->GetStableKey();
	string key = FindScriptKeySlow(script);
	if (self && !key.empty()) self->SetStableKey(key);
	return key;
}

string UForeverStoryFrameworkComponent::FindScriptKeySlow(const Container* script) const {
	if (!script) return string();
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (!framework) return string();
	// 故事的三个固定脚本(main/system/global)直接认，不然下面会先扫全部岗位/市民、再落到CollectScripts(重建并排序全城脚本，
	// 实测每次create_timer/remove_timer 30ms+)。
	if (story) {
		if (script == story->GetMainScript()) return "story.main";
		if (script == story->GetSystemScript()) return "story.system";
		if (script == story->GetGlobalScript()) return "story.global";
	}
	// 命中缓存并核对通过就直接返回(门/房间/建筑/园区/载具/资产等没有直达路径的脚本靠它)。
	if (auto cached = scriptKeyCache.find(script); cached != scriptKeyCache.end()) {
		if (FindScriptByKey(cached->second) == script) return cached->second;
	}
	// 岗位/日程脚本数量大(几千)、timer创建和到时都要来回查，先走不分配的直接扫描，
	// 再退回CollectScripts(它每次都重建并排序全部脚本，几千个timer同时触发时会卡很久)。
	if (Society* society = framework->GetSociety()) {
		const vector<Organization*>& organizations = society->GetOrganizations();
		for (size_t i = 0; i < organizations.size(); i++) {
			Organization* organization = organizations[i];
			if (!organization) continue;
			if (organization->GetScript() == script) return "org:" + to_string(i);
			const vector<Job*>& jobs = organization->GetJobs();
			for (size_t k = 0; k < jobs.size(); k++) {
				if (jobs[k] && jobs[k]->GetScript() == script) return "job:" + to_string(i) + ":" + to_string(k);
			}
		}
	}
	if (Populace* populace = framework->GetPopulace()) {
		const vector<Citizen*>& citizens = populace->GetCitizens();
		for (size_t i = 0; i < citizens.size(); i++) {
			Scheduler* scheduler = citizens[i] ? citizens[i]->GetScheduler() : nullptr;
			if (scheduler && scheduler->GetScript() == script) return "scheduler:" + to_string(i);
		}
	}
	// 最后才整张重建，并把结果全部记进缓存，之后同类脚本都是命中。
	scriptKeyCache.clear();
	string found;
	for (auto& [key, candidate] : ScriptSaveCodec::CollectScripts(framework->GetMap(), framework->GetPopulace(),
		framework->GetSociety(), framework->GetTraffic(), story, framework->GetPlayer())) {
		scriptKeyCache[candidate] = key;
		if (candidate == script) found = key;
	}
	return found;
}

Script* UForeverStoryFrameworkComponent::FindScriptByKey(const string& key) const {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (!framework || key.empty()) return nullptr;
	if (story) {
		if (key == "story.main") return story->GetMainScript();
		if (key == "story.system") return story->GetSystemScript();
		if (key == "story.global") return story->GetGlobalScript();
	}
	// 同FindScriptKey：岗位/组织/日程键直接解析，不重建全部脚本(CollectScripts每次都重建并排序全城脚本，
	// 几百个组织的送货计时器同时到时，每个都走它就是每个几十毫秒)。
	if (key.compare(0, 4, "org:") == 0) {
		Society* society = framework->GetSociety();
		if (!society) return nullptr;
		const size_t i = static_cast<size_t>(atoll(key.c_str() + 4));
		const vector<Organization*>& organizations = society->GetOrganizations();
		return i < organizations.size() && organizations[i] ? organizations[i]->GetScript() : nullptr;
	}
	if (key.compare(0, 10, "scheduler:") == 0) {
		Populace* populace = framework->GetPopulace();
		if (!populace) return nullptr;
		const size_t i = static_cast<size_t>(atoll(key.c_str() + 10));
		const vector<Citizen*>& citizens = populace->GetCitizens();
		Scheduler* scheduler = i < citizens.size() && citizens[i] ? citizens[i]->GetScheduler() : nullptr;
		return scheduler ? scheduler->GetScript() : nullptr;
	}
	if (key.compare(0, 4, "job:") == 0) {
		size_t sep = key.find(':', 4);
		if (sep == string::npos) return nullptr;
		Society* society = framework->GetSociety();
		if (!society) return nullptr;
		size_t i = static_cast<size_t>(atoll(key.c_str() + 4)), k = static_cast<size_t>(atoll(key.c_str() + sep + 1));
		const vector<Organization*>& organizations = society->GetOrganizations();
		if (i >= organizations.size() || !organizations[i]) return nullptr;
		const vector<Job*>& jobs = organizations[i]->GetJobs();
		return k < jobs.size() && jobs[k] ? jobs[k]->GetScript() : nullptr;
	}
	// 实体类脚本：按键里的名字/地址/id直接找对象。键的写法必须和CollectScripts一致。
	if (Map* map = framework->GetMap()) {
		if (key.compare(0, 5, "door:") == 0) {
			Door* door = map->FindDoorById(key.substr(5));
			return door ? door->GetScript() : nullptr;
		}
		if (key.compare(0, 15, "elevator_cabin:") == 0) {
			ElevatorCabin* cabin = map->FindElevatorCabinByName(key.substr(15));
			return cabin ? cabin->GetScript() : nullptr;
		}
		if (key.compare(0, 15, "elevator_front:") == 0) {
			ElevatorFront* front = map->FindElevatorFrontByName(key.substr(15));
			return front ? front->GetScript() : nullptr;
		}
		if (key.compare(0, 9, "building:") == 0) {
			Building* building = map->GetBuilding(key.substr(9));
			return building ? building->GetScript() : nullptr;
		}
		if (key.compare(0, 5, "zone:") == 0) {
			Zone* zone = map->GetZone(key.substr(5));
			return zone ? zone->GetScript() : nullptr;
		}
		if (key.compare(0, 5, "room:") == 0) {
			Room* room = map->LocateRoom(key.substr(5));
			return room && room->GetAddress() == key.substr(5) ? room->GetScript() : nullptr;
		}
	}
	if (key.compare(0, 8, "vehicle:") == 0) {
		Traffic* traffic = framework->GetTraffic();
		Vehicle* vehicle = traffic ? traffic->FindVehicleByName(key.substr(8)) : nullptr;
		return vehicle ? vehicle->GetScript() : nullptr;
	}
	if (key.compare(0, 7, "weapon:") == 0) {
		// 武器脚本：每个已启用的武器都有一份，由Player常驻持有(不随装备/换枪增删)，键里是武器id。
		Weapon* weapon = framework->GetPlayer() ? framework->GetPlayer()->FindWeapon(key.substr(7)) : nullptr;
		return weapon ? weapon->GetScript() : nullptr;
	}
	if (key.compare(0, 6, "asset:") == 0) {
		// 资产名全局唯一：先找玩家身上/地上的，再找房间里的(都是不分配的遍历)。
		const string name = key.substr(6);
		Asset* asset = framework->GetPlayer() ? framework->GetPlayer()->FindAssetByName(name) : nullptr;
		if (!asset && framework->GetMap()) asset = framework->GetMap()->FindAssetByName(name);
		return asset ? asset->GetScript() : nullptr;
	}
	for (auto& [candidateKey, script] : ScriptSaveCodec::CollectScripts(framework->GetMap(), framework->GetPopulace(),
		framework->GetSociety(), framework->GetTraffic(), story, framework->GetPlayer())) {
		if (candidateKey == key) return script;
	}
	return nullptr;
}

const Container* UForeverStoryFrameworkComponent::ResolveTimerOwner(const string& category, const string& label, const Container* self) const {
	if (category.empty()) return self;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (category == "global" || category == "main") return story ? story->GetMainScript() : nullptr;
	if (category == "citizen") {
		Populace* populace = framework ? framework->GetPopulace() : nullptr;
		Citizen* citizen = populace ? populace->FindCitizenByName(label) : nullptr;
		return citizen && citizen->GetScheduler() ? citizen->GetScheduler()->GetScript() : nullptr;
	}
	if (category == "vehicle") {
		Traffic* traffic = framework ? framework->GetTraffic() : nullptr;
		Vehicle* vehicle = traffic ? traffic->FindVehicleByName(label) : nullptr;
		return vehicle ? vehicle->GetScript() : nullptr;
	}
	if (category == "door") {
		Map* map = framework ? framework->GetMap() : nullptr;
		Door* door = map ? map->FindDoorByName(label) : nullptr;
		return door ? door->GetScript() : nullptr;
	}
	if (category == "elevator") {
		Map* map = framework ? framework->GetMap() : nullptr;
		// label写轿厢或门口的交互名都行。
		if (ElevatorCabin* cabin = map ? map->FindElevatorCabinByName(label) : nullptr) return cabin->GetScript();
		ElevatorFront* front = map ? map->FindElevatorFrontByName(label) : nullptr;
		return front ? front->GetScript() : nullptr;
	}
	// 建筑/房间/园区：label写名字(实体脚本的$$self.name)或地址($$self.address)都行。
	if (category == "zone") {
		Map* map = framework ? framework->GetMap() : nullptr;
		Zone* zone = map ? map->GetZone(label) : nullptr;
		if (!zone && map) zone = map->LocateZone(label);
		return zone ? zone->GetScript() : nullptr;
	}
	if (category == "building") {
		Map* map = framework ? framework->GetMap() : nullptr;
		Building* building = map ? map->GetBuilding(label) : nullptr;
		if (!building && map) building = map->LocateBuilding(label);
		return building ? building->GetScript() : nullptr;
	}
	if (category == "room") {
		Map* map = framework ? framework->GetMap() : nullptr;
		Room* room = map ? map->LocateRoom(label) : nullptr;
		if (!room && map) {
			for (auto& [buildingName, building] : map->GetBuildings()) {
				if (!building) continue;
				for (Room* candidate : building->GetRooms()) {
					if (candidate && candidate->GetName() == label) { room = candidate; break; }
				}
				if (room) break;
			}
		}
		return room ? room->GetScript() : nullptr;
	}
	UE_LOG(LogTemp, Warning, TEXT("create_timer: unknown category \"%s\" (global/citizen/vehicle/door/elevator/zone/building/room, or omit for the script itself)."),
		UTF8_TO_TCHAR(category.c_str()));
	return nullptr;
}

namespace {
	// create_timer的relative/real/next模式把time解析成“天数+钟点”：日期部分是相对天数(年月日减0年1月1日，
	// 日期不限范围，如1月40日=39天)。支持：
	//   "[Y年]M月D日[ H:M:S 或 H时M分S秒]"、"YYYY-MM-DD[ H:M:S]"、"H:M:S"(只有钟点，天数0)。
	// 不用Time类解析：Time会校验日期范围(1月40日非法)。
	struct TimerOffset {
		int days = 0;
		int hour = 0;
		int minute = 0;
		int second = 0;
		int millisecond = 0;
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
			month = stoi(match[2]);
			day = stoi(match[3]);
			readTime(4);
		}
		else if (regex_match(text, match, iso)) {
			year = stoi(match[1]);
			month = stoi(match[2]);
			day = stoi(match[3]);
			readTime(4);
		}
		else if (regex_match(text, match, clockOnly)) {
			readTime(1);
			return true;
		}
		else {
			return false;
		}

		if (month < 1 || month > 12 || day < 1) return false;
		// 年月日减0年1月1日：整年 + 整月 + (日-1)。
		int days = Time::DaysBetweenYears(0, year);
		for (int m = 1; m < month; m++) days += Time::DaysInMonth(year, m);
		out.days = days + (day - 1);
		return true;
	}

	enum class TimerResolve { Ok, Real, Past, NeedsDate, Unparsable, UnknownMode };

	// create_timer与jump_time共用：把mode+time解析成目标时刻。mode为real时不产生Time，返回Real并把秒数写进*realSeconds
	// (jump_time传nullptr)。
	TimerResolve ResolveTimerTarget(const string& mode, const string& timeText, const Time& now, Time& target, double* realSeconds) {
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
			if (realSeconds) {
				*realSeconds = offset.days * 86400.0 + offset.hour * 3600.0 + offset.minute * 60.0 + offset.second
					+ offset.millisecond / 1000.0;
			}
			return TimerResolve::Real;
		}
		// next：日期是相对天数，时间是绝对钟点；钟点不晚于当前钟点(早于或正好等于)就再晚一天，所以结果总在未来。例：现在10点，
		// 1日8点=明天8点，2日8点=后天8点，1日11点=当天11点，1日10点=明天10点。
		// 等于也要算明天：time_up里用next重设同一个钟点的计时器(上下班)时，跳时间每步正好落在整点，算成"此刻"会在同一时刻无限重复触发。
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

void UForeverStoryFrameworkComponent::ApplyCreateTimer(const CreateTimerChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyCreateTimer")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!story || !player || !player->GetTime()) return;

	string name = ToString(EvaluateExpression(change->GetName(), context));
	string timeText = ToString(EvaluateExpression(change->GetTime(), context));
	string label = ToString(EvaluateExpression(change->GetLabel(), context));

	string ownerKey = FindScriptKey(ResolveTimerOwner(change->GetCategory(), label, context.self));
	if (ownerKey.empty()) {
		UE_LOG(LogTemp, Warning, TEXT("create_timer \"%s\": target script not found (category=\"%s\", label=\"%s\")."),
			UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(change->GetCategory().c_str()), UTF8_TO_TCHAR(label.c_str()));
		return;
	}

	// mode决定time怎么解释，见CreateTimerChange::SetMode：absolute(默认)/relative/real/next。
	string mode = change->GetMode().empty() ? string("absolute") : ToString(EvaluateExpression(change->GetMode(), context));
	const Time& now = *player->GetTime();

	auto warn = [&](const char* reason) {
		UE_LOG(LogTemp, Warning, TEXT("create_timer \"%s\" (mode=%s, time=\"%s\"): %s"),
			UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(mode.c_str()), UTF8_TO_TCHAR(timeText.c_str()), UTF8_TO_TCHAR(reason));
	};

	Time target;
	double realSeconds = 0.0;
	switch (ResolveTimerTarget(mode, timeText, now, target, &realSeconds)) {
	case TimerResolve::Ok: story->CreateTimer(name, target, ownerKey); break;
	case TimerResolve::Real: story->CreateRealTimer(name, realSeconds, ownerKey); break;
	case TimerResolve::Past: warn("time is in the past, ignored."); break;
	case TimerResolve::NeedsDate: warn("absolute needs a full date; use mode \"next\" for a time of day."); break;
	case TimerResolve::Unparsable: warn("cannot parse time."); break;
	case TimerResolve::UnknownMode: warn("unknown mode (absolute/relative/real/next)."); break;
	}
	CORE_GUARD_END
}

bool UForeverStoryFrameworkComponent::ResolveJumpTarget(const JumpTimeChange* change, const ScriptContext& context, Time& outTarget) {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!player || !player->GetTime()) return false;

	string timeText = ToString(EvaluateExpression(change->GetTime(), context));
	string mode = change->GetMode().empty() ? string("absolute") : ToString(EvaluateExpression(change->GetMode(), context));
	const Time& now = *player->GetTime();

	switch (ResolveTimerTarget(mode, timeText, now, outTarget, nullptr)) {
	case TimerResolve::Ok:
		// 只往前跳：目标不晚于现在(relative偏移为0、next恰好等于此刻等)同样什么都不做。
		return outTarget > now;
	case TimerResolve::Past:
		return false; // 过去的绝对时间：静默不执行
	case TimerResolve::Real:
		UE_LOG(LogTemp, Warning, TEXT("jump_time: mode \"real\" is not supported, ignored."));
		return false;
	case TimerResolve::NeedsDate:
		UE_LOG(LogTemp, Warning, TEXT("jump_time (time=\"%s\"): absolute needs a full date; use mode \"next\" for a time of day."),
			UTF8_TO_TCHAR(timeText.c_str()));
		return false;
	case TimerResolve::Unparsable:
		UE_LOG(LogTemp, Warning, TEXT("jump_time: cannot parse time \"%s\"."), UTF8_TO_TCHAR(timeText.c_str()));
		return false;
	case TimerResolve::UnknownMode:
		UE_LOG(LogTemp, Warning, TEXT("jump_time: unknown mode \"%s\" (absolute/relative/next)."), UTF8_TO_TCHAR(mode.c_str()));
		return false;
	}
	return false;
}

void UForeverStoryFrameworkComponent::ApplyRemoveTimer(const RemoveTimerChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyRemoveTimer")
	if (!story) return;
	// 只删执行这个change的脚本自己名下的计时器(不同脚本可以有同名计时器)。
	string ownerKey = FindScriptKey(context.self);
	if (ownerKey.empty()) return;
	story->RemoveTimer(ToString(EvaluateExpression(change->GetName(), context)), ownerKey);
	CORE_GUARD_END
}

// 每帧最多处理的到时计时器数；8点/9点这类几千个岗位脚本同时到时，多出的留到后面几帧。
static constexpr size_t kMaxStoryTimersPerFrame = 16;

void UForeverStoryFrameworkComponent::FireExpiredTimers(float deltaSeconds) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::FireExpiredTimers")
	if (!story) return;
	story->AdvanceRealTimers(deltaSeconds);
	FireTimerBatch(kMaxStoryTimersPerFrame);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::DrainExpiredTimers(int32 maxIterations) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::DrainExpiredTimers")
	for (int32 i = 0; i < maxIterations; i++) {
		if (!FireTimerBatch(kMaxStoryTimersPerFrame)) return;
	}
	UE_LOG(LogTemp, Warning, TEXT("DrainExpiredTimers: still has due timers after %d batches (a timer re-arming at the same instant?)."), maxIterations);
	CORE_GUARD_END
}

bool UForeverStoryFrameworkComponent::FireTimerBatch(size_t maxCount) {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!story || !player || !player->GetTime()) return false;

	const double batchStart = FPlatformTime::Seconds();
	vector<StoryTimer> expired = story->PopExpiredTimers(*player->GetTime(), maxCount);
	if (expired.empty()) return false;
	const double popSeconds = FPlatformTime::Seconds() - batchStart;

	RequestImplement requestImplement(
		framework->GetMap(), framework->GetPopulace(), framework->GetSociety(), story,
		framework->GetIndustry(), framework->GetTraffic(), player);

	for (const StoryTimer& timer : expired) {
		// 只发给计时器的归属脚本，不广播。归属对象已经不在了就丢弃。
		Script* script = FindScriptByKey(timer.ownerKey);
		if (!script) continue;
		TimeUpEvent event(timer.name);
		ScriptContext context;
		context.self = script;
		context.system = story->GetSystemScript();
		context.global = story->GetGlobalScript();
		context.local = &event;
		const double matchStart = FPlatformTime::Seconds();
		const vector<ScriptAction> actions = script->MatchEvent(&event, context, &requestImplement);
		const double processStart = FPlatformTime::Seconds();
		ProcessScriptActions(framework, actions, context);
		const double timerEnd = FPlatformTime::Seconds();
		if (timerEnd - matchStart > 0.01) {
			UE_LOG(LogTemp, Warning, TEXT("慢计时器 %s (owner=%s): MatchEvent %.1f ms, 执行动作 %.1f ms, 动作数 %d"),
				UTF8_TO_TCHAR(timer.name.c_str()), UTF8_TO_TCHAR(timer.ownerKey.c_str()),
				(processStart - matchStart) * 1000.0, (timerEnd - processStart) * 1000.0, static_cast<int32>(actions.size()));
		}
	}
	// 卡顿排查：一批计时器超过10ms就打日志，区分是取到时计时器慢还是处理脚本动作慢。
	const double batchSeconds = FPlatformTime::Seconds() - batchStart;
	if (batchSeconds > 0.01) {
		UE_LOG(LogTemp, Warning, TEXT("FireTimerBatch: %d timers took %.1f ms (PopExpiredTimers %.1f ms)."),
			static_cast<int32>(expired.size()), batchSeconds * 1000.0, popSeconds * 1000.0);
	}
	return true;
}

void UForeverStoryFrameworkComponent::ShowCurrentBackground() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ShowCurrentBackground")
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	UBackgroundSpeakingWidget* widget = playerController ? playerController->GetBackgroundSpeakingWidget() : nullptr;

	if (backgroundQueue.Num() == 0) {
		if (widget) widget->HideLine();
		backgroundVoiceItem = 0;
		StopVoice(backgroundVoice);
		return;
	}

	// 不碰输入模式/鼠标/MeetOption——后台对话不抢操控。控件没配置时照样计时推进队列。
	const FPendingItem& item = backgroundQueue[0];
	if (widget) widget->ShowLine(item.speaker, item.content);
	// 后台语音一律2D。显示多久：有语音就按语音时长(再留kBackgroundVoiceTail秒收尾)，没有语音或解析不到才用
	// 脚本里的background秒数——background>0仍是"这是后台台词"的标记。这一句到时撤下时才发speaking_finish(AdvanceBackground)。
	constexpr float kBackgroundVoiceTail = 0.4f;
	if (item.id == backgroundVoiceItem) return; // 同一句已经在播、计时器已经开着
	backgroundVoiceItem = item.id;
	float duration = item.background;
	const float voiceDuration = PlayVoice(backgroundVoice, item.voice, item.voiceOffset);
	if (voiceDuration > 0.f) duration = voiceDuration + kBackgroundVoiceTail;
	// 被打断后塞回来的：只播剩下的时长，语音从voiceOffset接着播(见InterruptBackground)。
	if (item.remaining > 0.f) duration = item.remaining;
	// 世界计时器跟随时间缩放：暂停(时间缩放为0)期间计时冻结。
	if (UWorld* world = GetWorld()) {
		world->GetTimerManager().SetTimer(backgroundTimer, this, &UForeverStoryFrameworkComponent::AdvanceBackground, duration, false);
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::AdvanceBackground() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::AdvanceBackground")
	if (backgroundQueue.Num() == 0) return;

	std::string finishedLabel = backgroundQueue[0].label;
	backgroundQueue.RemoveAt(0);
	// 先显示下一条再广播：广播命中的milestone弹出的新对话会走ShowDialog->ShowCurrentItem，可能
	// 往backgroundQueue里追加后台台词，这时后台已经在播(或确实空闲)，不会重复启动计时。
	ShowCurrentBackground();
	if (!finishedLabel.empty()) BroadcastSpeakingFinish(finishedLabel);
	CORE_GUARD_END
}

std::string UForeverStoryFrameworkComponent::InterruptBackground(TArray<FPendingItem>&& items) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::InterruptBackground")
	if (items.Num() == 0) return std::string();

	// 正在播的是backgroundQueue队首(backgroundVoiceItem记着它的id，计时器开着)。
	std::string droppedLabel;
	UWorld* world = GetWorld();
	if (backgroundQueue.Num() > 0 && backgroundQueue[0].id == backgroundVoiceItem && world &&
		world->GetTimerManager().IsTimerActive(backgroundTimer)) {
		FTimerManager& timers = world->GetTimerManager();
		const float remaining = timers.GetTimerRemaining(backgroundTimer);
		const float elapsed = timers.GetTimerElapsed(backgroundTimer);
		timers.ClearTimer(backgroundTimer);
		if (remaining < kBackgroundInterruptMinRemaining) {
			// 快播完了：直接作废，算它播完(带label照样广播，脚本里等这个label的门禁不用等兜底)。
			droppedLabel = backgroundQueue[0].label;
			backgroundQueue.RemoveAt(0);
		}
		else {
			// 塞回队列，之后只播剩下的时长，语音接着当前进度播。
			FPendingItem& current = backgroundQueue[0];
			current.remaining = remaining;
			current.voiceOffset += elapsed;
		}
	}

	backgroundQueue.Insert(MoveTemp(items), 0);
	// 队首换成了插队的那句(id和backgroundVoiceItem不同)，ShowCurrentBackground会重新播语音、重设计时器。
	ShowCurrentBackground();
	// 不在这里广播：调用方(ShowCurrentItem)正在转移队首的后台台词，转完再广播，免得广播嵌套改动pendingQueue。
	return droppedLabel;
	CORE_GUARD_END
	return std::string();
}

void UForeverStoryFrameworkComponent::BeginPlay() {
	Super::BeginPlay();
	Script::SetDestroyedCallback(&UForeverStoryFrameworkComponent::ScriptDestroyedCallback, this);
}

void UForeverStoryFrameworkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	CORE_GUARD_ALWAYS_BEGIN("UForeverStoryFrameworkComponent::EndPlay")
	Script::ClearDestroyedCallback(this);
	activeDialogExecutions.Reset();
	dialogSelectDepth = 0;
	// ApplyActorChange缓存的Change是宿主自己new的，在这里(mod卸载之前)释放；Actor的登记一并清掉。
	for (auto& entry : actorChangeCache) {
		for (Change* change : entry.second) delete change;
	}
	actorChangeCache.clear();
	expressionCache.clear();
	actorStates.Reset();
	if (UWorld* world = GetWorld()) world->GetTimerManager().ClearTimer(backgroundTimer);
	backgroundQueue.Reset();
	StopVoice(foregroundVoice);
	StopVoice(backgroundVoice);
	foregroundVoiceItem = backgroundVoiceItem = 0;
	CORE_GUARD_END
	Super::EndPlay(EndPlayReason);
}

void UForeverStoryFrameworkComponent::StopVoice(TWeakObjectPtr<UAudioComponent>& slot) {
	if (UAudioComponent* component = slot.Get()) component->Stop();
	slot = nullptr;
}

float UForeverStoryFrameworkComponent::PlayVoice(TWeakObjectPtr<UAudioComponent>& slot, const FString& voice, float startTime) {
	StopVoice(slot);
	if (voice.IsEmpty()) return 0.f;
	UGameInstance* gameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UForeverVoiceSubsystem* voices = gameInstance ? gameInstance->GetSubsystem<UForeverVoiceSubsystem>() : nullptr;
	USoundBase* sound = voices ? voices->ResolveVoice(voice, startTime) : nullptr;
	if (!sound) return 0.f;
	// 从startTime接着播：文件语音(程序化声音)不认SpawnSound2D的StartTime，ResolveVoice已经裁掉了前面的PCM；
	// UE资产才用StartTime。
	const float spawnStartTime = sound->IsA<USoundWaveProcedural>() ? 0.f : startTime;
	// 2D、非UI声音：暂停游戏时跟着暂停；播完自动销毁组件(弱引用随之失效)。
	slot = UGameplayStatics::SpawnSound2D(this, sound, 1.f, 1.f, spawnStartTime, nullptr, false, true);
	// 循环/时长未知的声音GetDuration返回INDEFINITELY_LOOPING_DURATION(很大)或0，都当作"不知道"。
	const float duration = sound->GetDuration();
	return (duration > 0.f && duration < 600.f) ? duration : 0.f;
}

void UForeverStoryFrameworkComponent::BroadcastSpeakingFinish(const string& label) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastSpeakingFinish")
	if (!story) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	RequestImplement requestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		story,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	SpeakingFinishEvent event(label);
	BroadcastToAllScripts(event, requestImplement, /*includeMain=*/true);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::SelectDialogOption(int32 index) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::SelectDialogOption")
	if (pendingQueue.Num() == 0 || !pendingQueue[0].bBranch) return;

	// 值拷贝一份再RemoveAt——selected是对这份拷贝里的Option取引用，RemoveAt(0)之后原数组
	// 元素的生命周期就跟这次调用无关了。
	FPendingItem current = pendingQueue[0];
	if (!current.options.IsValidIndex(index)) return;

	pendingQueue.RemoveAt(0);

	const Option& selected = current.options[index];
	// 对话历史：标出选中的选项；这个选项记不记决定它下面嵌套的对话记不记(record逐层取"与")。
	const int32 historyOptionIndex = current.optionHistory.IsValidIndex(index) ? current.optionHistory[index] : -1;
	if (story && current.historyLine >= 0 && historyOptionIndex >= 0) {
		story->GetDialogHistory().ChooseOption(current.history.group, current.historyLine, historyOptionIndex);
	}
	FDialogHistoryGroupRef nestedHistory = current.history;

	FDialogExecution execution;
	execution.ownerScript = current.ownerScript;
	const bool bOuterSelection = dialogSelectDepth == 0;
	if (bOuterSelection) bDialogsInvalidatedDuringSelect = false;
	activeDialogExecutions.Add(&execution);
	dialogSelectDepth++;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (framework) {
		for (const Change* change : selected.GetChanges()) {
			if (execution.cancelled) break;
			framework->ApplyChange(change, current.context);
			if (execution.cancelled) break;
		}
	}

	// 选中后追加的对话应该紧接着这个分支之后立刻播放，插到队头而不是排到队尾；多个嵌套
	// Dialog之间要保持相对顺序，insertCursor随每次插入新增的条目数往后走。
	if (!execution.cancelled) {
		int32 insertCursor = 0;
		for (Dialog* nested : selected.GetDialogs()) {
			if (execution.cancelled) break;
			int32 before = pendingQueue.Num();
			EnqueueDialog(nested, current.context, insertCursor, nestedHistory, historyOptionIndex >= 0);
			insertCursor += pendingQueue.Num() - before;
		}
	}

	activeDialogExecutions.Remove(&execution);
	dialogSelectDepth--;
	if ((execution.cancelled || bDialogsInvalidatedDuringSelect) && bOuterSelection) {
		bDialogsInvalidatedDuringSelect = false;
		RefreshDialogsAfterInvalidation();
		return;
	}
	ShowCurrentItem();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ScriptDestroyedCallback(void* context, Script* script) {
	if (context) static_cast<UForeverStoryFrameworkComponent*>(context)->HandleScriptDestroyed(script);
}

void UForeverStoryFrameworkComponent::HandleScriptDestroyed(Script* script) {
	if (!script) return;
	for (FDialogExecution* execution : activeDialogExecutions) {
		if (execution && execution->ownerScript == script) execution->cancelled = true;
	}

	const uint64 oldForegroundId = pendingQueue.Num() > 0 ? pendingQueue[0].id : 0;
	const uint64 oldBackgroundId = backgroundQueue.Num() > 0 ? backgroundQueue[0].id : 0;
	auto removeOwnedBy = [script](TArray<FPendingItem>& queue) {
		for (int32 i = queue.Num() - 1; i >= 0; --i) {
			if (queue[i].ownerScript == script) queue.RemoveAt(i);
		}
	};
	removeOwnedBy(pendingQueue);
	removeOwnedBy(backgroundQueue);
	const uint64 newForegroundId = pendingQueue.Num() > 0 ? pendingQueue[0].id : 0;
	const uint64 newBackgroundId = backgroundQueue.Num() > 0 ? backgroundQueue[0].id : 0;

	// 正在SelectDialogOption里执行时，等它退出后统一刷新界面；当前循环会检查取消标记。
	if (dialogSelectDepth > 0) {
		bDialogsInvalidatedDuringSelect = true;
		return;
	}
	if (newForegroundId != oldForegroundId) ShowCurrentItem();
	if (newBackgroundId != oldBackgroundId) {
		if (UWorld* world = GetWorld()) world->GetTimerManager().ClearTimer(backgroundTimer);
		backgroundVoiceItem = 0;
		ShowCurrentBackground();
	}
}

void UForeverStoryFrameworkComponent::RefreshDialogsAfterInvalidation() {
	ShowCurrentItem();
	if (UWorld* world = GetWorld()) world->GetTimerManager().ClearTimer(backgroundTimer);
	backgroundVoiceItem = 0;
	ShowCurrentBackground();
}

bool UForeverStoryFrameworkComponent::IsPlayerDead() const {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverDeathFrameworkComponent* death = framework ? framework->GetDeathFramework() : nullptr;
	return death && death->IsPlayerDead();
}

void UForeverStoryFrameworkComponent::AbortDialogsForDeath() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::AbortDialogsForDeath")
	pendingQueue.Reset();
	backgroundQueue.Reset();
	if (UWorld* world = GetWorld()) world->GetTimerManager().ClearTimer(backgroundTimer);
	StopVoice(foregroundVoice);
	StopVoice(backgroundVoice);
	foregroundVoiceItem = backgroundVoiceItem = 0;

	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (!playerController) {
		bForegroundDialogActive = false;
		savedFocus.Reset();
		return;
	}
	if (USectionSpeakingWidget* speakingWidget = playerController->GetSectionSpeakingWidget()) speakingWidget->HideLine();
	if (USectionOptionWidget* optionWidget = playerController->GetSectionOptionWidget()) optionWidget->HideOptions();
	if (UBackgroundSpeakingWidget* backgroundWidget = playerController->GetBackgroundSpeakingWidget()) backgroundWidget->HideLine();
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (USectionSpeakingWidget* speakingWidget = playerController->GetSectionSpeakingWidget()) ui->RemovePanel(speakingWidget);
		if (USectionOptionWidget* optionWidget = playerController->GetSectionOptionWidget()) ui->RemovePanel(optionWidget);
	}

	// 对话前开着的手机等面板已经被CloseGameplayPanels关掉了；MeetOption由死亡流程统一收起，这里不碰。
	if (bForegroundDialogActive) {
		bForegroundDialogActive = false;
		savedFocus.Reset();
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ClearDialogsForTimeSkip() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ClearDialogsForTimeSkip")
	// 和死亡同一套清法(两条队列、背景计时器、语音、三个对话控件、前景对话占的输入)，不广播speaking_finish：
	// 被清掉的标签就当没说完，带选项的对话由脚本设计成回去重新对话即可，内容在对话历史里能查到。
	const bool bHadForeground = bForegroundDialogActive;
	AbortDialogsForDeath();
	// 前景对话开始时收起了MeetOption，这里露出来(死亡复活的跳时间由死亡流程自己管MeetOption，不碰)。
	if (bHadForeground && !IsPlayerDead()) {
		AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
		if (UMeetOptionWidget* meetOption = playerController ? playerController->GetMeetOptionWidget() : nullptr) {
			meetOption->SetVisibility(ESlateVisibility::Visible);
		}
	}
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ReclaimDialogFocus() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ReclaimDialogFocus")
	if (!bForegroundDialogActive || pendingQueue.Num() == 0) return;
	savedFocus.Reset();
	bSavedCursor = false;
	// 重新把当前台词/分支面板压回栈顶（正常由界面栈在下方关闭后自动完成，这里兜底旧调用）。
	ShowCurrentItem();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ReclaimDialogFocus(const UObject* worldContext) {
	UWorld* world = worldContext ? worldContext->GetWorld() : nullptr;
	if (!world) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
	if (UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr) story->ReclaimDialogFocus();
}

void UForeverStoryFrameworkComponent::ResumeDialogsAfterRevive() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ResumeDialogsAfterRevive")
	if (pendingQueue.Num() > 0) ShowCurrentItem();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ShowCurrentItem() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ShowCurrentItem")
	// 玩家死了：死亡期间新来的前台对话压在队列里不显示，复活后由ResumeDialogsAfterRevive接着显示(后台台词入队时就丢了)。
	if (IsPlayerDead()) return;

	// 队首的后台台词放行：它能排到队首，说明它前面的前台条目都播完了(后台等前台)；转走后马上
	// 显示下一条前台条目(前台不等后台)。
	// 带interrupt的不排到backgroundQueue队尾，而是打断正在播的后台台词(连续几句一起插，保持顺序)。
	bool backgroundWasIdle = backgroundQueue.Num() == 0;
	TArray<std::string> droppedLabels;
	TArray<FPendingItem> interruptRun;
	auto flushInterruptRun = [&]() {
		if (interruptRun.Num() == 0) return;
		std::string dropped = InterruptBackground(MoveTemp(interruptRun));
		interruptRun.Reset();
		if (!dropped.empty()) droppedLabels.Add(MoveTemp(dropped));
	};
	while (pendingQueue.Num() > 0 && !pendingQueue[0].bBranch && pendingQueue[0].background > 0.f) {
		FPendingItem item = MoveTemp(pendingQueue[0]);
		pendingQueue.RemoveAt(0);
		if (item.bInterrupt) {
			interruptRun.Add(MoveTemp(item));
			continue;
		}
		flushInterruptRun();
		backgroundQueue.Add(MoveTemp(item));
	}
	flushInterruptRun();
	if (backgroundWasIdle && backgroundQueue.Num() > 0) ShowCurrentBackground();
	// 被打断作废的后台台词算播完：后台已经换好再广播(同AdvanceBackground)。广播命中的里程碑可能又弹对话、
	// 嵌套调用本函数，下面重新读pendingQueue队首显示，重复显示同一项没有副作用(同AdvanceDialog先广播再显示)。
	for (const std::string& label : droppedLabels) BroadcastSpeakingFinish(label);
	if (IsPlayerDead()) return;

	// 前台语音：显示的那一项换了才重新播(本函数会对同一项重复调用)；换成分支/对话结束时停掉。
	const uint64 headId = pendingQueue.Num() > 0 ? pendingQueue[0].id : 0;
	if (headId != foregroundVoiceItem) {
		foregroundVoiceItem = headId;
		PlayVoice(foregroundVoice, pendingQueue.Num() > 0 && !pendingQueue[0].bBranch ? pendingQueue[0].voice : FString());
	}

	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (!playerController) return;

	USectionSpeakingWidget* speakingWidget = playerController->GetSectionSpeakingWidget();
	USectionOptionWidget* optionWidget = playerController->GetSectionOptionWidget();
	UMeetOptionWidget* meetOptionWidget = playerController->GetMeetOptionWidget();

	if (pendingQueue.Num() == 0) {
		// 没有前台对话(只有后台台词，或本来就没对话)：不碰MeetOption——后台对话不能抢走手机等面板的焦点。
		if (!bForegroundDialogActive) return;
		bForegroundDialogActive = false;

		if (speakingWidget) speakingWidget->HideLine();
		if (optionWidget) optionWidget->HideOptions();
		// 对话结束，重新露出MeetOption（Visible是AddToViewport()之后的默认可见状态）。
		if (meetOptionWidget) meetOptionWidget->SetVisibility(ESlateVisibility::Visible);
		savedFocus.Reset();
		if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
			ui->RemovePanel(speakingWidget);
			ui->RemovePanel(optionWidget);
		}
		return;
	}

	// 从"没有前台对话"进入。输入/焦点由界面栈管理，不再保存和恢复Slate控件。
	if (!bForegroundDialogActive) {
		bForegroundDialogActive = true;
		savedFocus.Reset();
	}

	// 对话展示期间把MeetOption藏起来，免得"靠近市民能问什么"的列表和剧情对话同屏抢注意力/抢点击。
	if (meetOptionWidget) meetOptionWidget->SetVisibility(ESlateVisibility::Collapsed);

	const FPendingItem& item = pendingQueue[0];
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());

	UWidget* widgetToFocus = nullptr;
	if (item.bBranch) {
		if (speakingWidget) speakingWidget->HideLine();
		if (optionWidget) optionWidget->ShowOptions(framework, item.optionTexts);
		widgetToFocus = optionWidget;
	}
	else {
		if (optionWidget) optionWidget->HideOptions();
		if (speakingWidget) speakingWidget->ShowLine(framework, item.speaker, item.content);
		widgetToFocus = speakingWidget;
	}

	// 前台对话作为UIOnly面板入栈；商店/小游戏等从对话里打开时叠在它上面，关闭后自动回到当前台词/选项。
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		ui->PushPanel(widgetToFocus, EForeverUIInputMode::UIOnly, NAME_None, nullptr, 10);
	}
	CORE_GUARD_END
}
