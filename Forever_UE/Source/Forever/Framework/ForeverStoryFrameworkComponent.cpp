#include "Framework/ForeverStoryFrameworkComponent.h"
#include "map/geometry.h"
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
#include "Components/CapsuleComponent.h"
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
#include "story/runtime.h"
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
	// Core的ScriptRuntime通过这个适配器回调UE做只有引擎能做的效果；不继承UObject，不做多重继承。
	class FForeverScriptHost final : public ScriptHost {
	public:
		FForeverScriptHost(UForeverStoryFrameworkComponent* inComponent, AForeverFrameworkActor* inFramework)
			: component(inComponent), framework(inFramework) {}
		void ShowDialog(const Dialog* dialog, const ScriptContext& context, bool newGroup) override {
			if (newGroup) history = UForeverStoryFrameworkComponent::FDialogHistoryGroupRef();
			component->ShowDialog(dialog, context, &history);
		}
		void ApplyEffectChange(const Change* change, const ScriptContext& context) override {
			framework->ApplyScriptEffectChange(change, context);
		}
		bool HandlesEffectChange(const Change*) const override {
			// 有UE时所有需要表现的Change仍由原组件执行(它同时会做其中的Core部分)；Core默认分支用于无UE/测试。
			return true;
		}
		bool RequestWalk(Citizen* citizen, Room* destination, Green* greenDest, int greenCircle) override {
			// UE覆盖默认Core同步寻路：保持原有的异步线程池、Actor接手、时间跳过快走和时间抖动表现。
			if (UForeverPopulaceFrameworkComponent* populace = framework->GetPopulaceFramework()) {
				if (greenDest) populace->RequestWalkToGreen(citizen, greenDest, greenCircle);
				else populace->RequestWalk(citizen, destination);
				return true;
			}
			return false;
		}
	private:
		UForeverStoryFrameworkComponent* component;
		AForeverFrameworkActor* framework;
		UForeverStoryFrameworkComponent::FDialogHistoryGroupRef history;
	};

}

void UForeverStoryFrameworkComponent::Init(Story* inStory) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::Init")
	delete scriptRuntime;
	scriptRuntime = nullptr;
	delete scriptHost;
	scriptHost = nullptr;
	story = inStory;
	if (story) {
		if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner())) {
			WorldDomains domains;
			domains.map = framework->GetMap();
			domains.populace = framework->GetPopulace();
			domains.society = framework->GetSociety();
			domains.industry = framework->GetIndustry();
			domains.traffic = framework->GetTraffic();
			domains.story = story;
			domains.player = framework->GetPlayer();
			domains.polit = framework->GetPolit();
			FForeverScriptHost* host = new FForeverScriptHost(this, framework);
			scriptHost = host;
			scriptRuntime = new ScriptRuntime(domains, *host);
		}
	}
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
	if (!story || !scriptRuntime) return;
	// 主线广播、打开补发队列、其余全部脚本的快照广播都在Core的ScriptRuntime里；这里只同步系统变量。
	UpdateSystemTime();
	scriptRuntime->BroadcastGameStart();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::StartPendingScripts() {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::StartPendingScripts")
	if (!scriptRuntime) return;
	scriptRuntime->StartPendingScripts();
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastToScript(Event& event, Script* script, RequestImplement& requestImplement) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToScript")
	if (!scriptRuntime) return;
	scriptRuntime->BroadcastToScript(event, script, &requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::BroadcastToAllScripts(Event& event, RequestImplement& requestImplement, bool includeMain, const string& category) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::BroadcastToAllScripts")
	if (!scriptRuntime) return;
	scriptRuntime->BroadcastToAllScripts(event, includeMain, category, &requestImplement);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::ForEachScript(bool includeMain, const string& category, const TFunctionRef<void(Script*, Asset*)>& visit) {
	if (!scriptRuntime) return;
	scriptRuntime->ForEachScript(includeMain, category, [&](Script* script, Asset* asset) { visit(script, asset); });
}

std::string UForeverStoryFrameworkComponent::GetActiveTasks() {
	string tasks;
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::GetActiveTasks")
	if (scriptRuntime) tasks = scriptRuntime->GetActiveTasks();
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
	if (!scriptRuntime) return;
	scriptRuntime->BroadcastGlobalMessage(message, category);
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
	if (!scriptRuntime) return;
	scriptRuntime->BroadcastToEveryone(event);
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
		BroadcastToScript(event, script, requestImplement);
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
		BroadcastToScript(event, script, requestImplement);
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
	APlayerController* controller = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	// 步行中换人：玩家操控期间Citizen的currentRoom不更新，换走前先把它同步到玩家当前所在位置。
	// 在房间里就记房间，不在房间里就记玩家脚下的3D位置(和ACitizenElement::Init同一套脚底坐标)。
	ACitizenElement* oldElement = controller ? Cast<ACitizenElement>(controller->GetPawn()) : nullptr;
	Citizen* oldCitizen = oldElement ? oldElement->GetCitizen() : nullptr;
	Room* playerRoom = framework && framework->GetPlayer() ? framework->GetPlayer()->GetCurrentRoom() : nullptr;
	const FVector oldLocation = oldElement ? oldElement->GetActorLocation() : FVector::ZeroVector;
	const float oldFeetZ = oldElement ? oldLocation.Z - oldElement->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;

	// 开车/坐车中换人：先强制下车(不做遮挡判定，同teleport_player)，不然原来的角色会一直隐身、没碰撞地留在上车的地方；
	// 换走以后他从下车的地方走回家。目标就是自己时只下车。目标找不到就不动，免得白白下车。
	Citizen* rider = nullptr;
	if (target && target->IsActive() && controller && Cast<AVehicleElement>(controller->GetPawn()) && framework->GetTrafficFramework()) {
		rider = framework->GetControlledCitizen();
		framework->GetTrafficFramework()->ApplyLeaveVehicle(FString(), controller, /*bForce=*/true);
	}
	ACitizenElement* newElement = PossessCitizenByName(name);
	if (!newElement) {
		debugf(DebugLevel::Warning, "ChangeControlChange target citizen not found: %s.\n", TCHAR_TO_UTF8(*name));
	}
	else if (oldCitizen && oldCitizen != newElement->GetCitizen()) {
		oldCitizen->EndWalk();
		if (playerRoom) {
			oldCitizen->SetCurrentRoom(playerRoom);
			oldCitizen->ClearPosition();
		}
		else {
			oldCitizen->SetCurrentRoom(nullptr);
			oldCitizen->SetCurrentGreen(nullptr, -1);
		oldCitizen->SetPosition(oldLocation.X / MapGeometry::kMapUnitCm, oldLocation.Y / MapGeometry::kMapUnitCm, oldFeetZ / MapGeometry::kMapUnitCm);
		}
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
		CoreGuard::RunEngineCall([&]() { playerController->Possess(target); });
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

	// 只有新局真的启动成功才把结果接收者改成这个脚本：新局被界面状态拒绝/构造失败时旧局还在跑，
	// 它结束时的puzzle_result仍应发给原来启动它的脚本。新局顶掉旧局时沿用关闭/Abort的约定，不给旧局发结果。
	if (playerController->GetPuzzleWidget()->StartPuzzle(puzzleId, param)) {
		puzzleOwnerKey = FindScriptKey(context.self);
	}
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
	AActor* actor = CoreGuard::RunEngineCall([&]() {
		return world->SpawnActorDeferred<AActor>(actorClass, transform, nullptr, instigator,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	});
	if (!actor) return;
	ModProp::SetupActor(actor, asset);
	RegisterActorOwner(actor, context);
	if (speed > 0.f) {
		if (UProjectileMovementComponent* movement = actor->FindComponentByClass<UProjectileMovementComponent>()) {
			movement->InitialSpeed = speed;
			movement->MaxSpeed = FMath::Max(movement->MaxSpeed, speed);
		}
	}
	CoreGuard::RunEngineCall([&]() { actor->FinishSpawning(transform); });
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
	const Script* s = dynamic_cast<const Script*>(script);
	return s ? s->GetStableKey() : string();
}

Script* UForeverStoryFrameworkComponent::FindScriptByKey(const string& key) const {
	return Script::FindByStableKey(key);
}

void UForeverStoryFrameworkComponent::ApplyCreateTimer(const CreateTimerChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyCreateTimer")
	if (!scriptRuntime) return;
	scriptRuntime->ApplyCreateTimer(change, context);
	CORE_GUARD_END
}

bool UForeverStoryFrameworkComponent::ResolveJumpTarget(const JumpTimeChange* change, const ScriptContext& context, Time& outTarget) {
	return scriptRuntime && scriptRuntime->ResolveJumpTarget(change, context, outTarget);
}

void UForeverStoryFrameworkComponent::ApplyRemoveTimer(const RemoveTimerChange* change, const ScriptContext& context) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::ApplyRemoveTimer")
	if (!scriptRuntime) return;
	scriptRuntime->ApplyRemoveTimer(change, context);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::FireExpiredTimers(float deltaSeconds) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::FireExpiredTimers")
	if (!scriptRuntime) return;
	scriptRuntime->FireExpiredTimers(deltaSeconds);
	CORE_GUARD_END
}

void UForeverStoryFrameworkComponent::DrainExpiredTimers(int32 maxIterations) {
	CORE_GUARD_BEGIN("UForeverStoryFrameworkComponent::DrainExpiredTimers")
	if (!scriptRuntime) return;
	scriptRuntime->DrainExpiredTimers(maxIterations);
	CORE_GUARD_END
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
