#include "Framework/ForeverPropFrameworkComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Kismet/GameplayStatics.h"

#include "Framework/CoreGuard.h"
#include "Framework/ForeverFrameworkActor.h"

UForeverPropFrameworkComponent::UForeverPropFrameworkComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // 登记了第一件才开
}

int32 UForeverPropFrameworkComponent::AddProp(const FModAsset& asset, const FTransform& worldTransform, bool bReceivesDecals)
{
	if (!asset.IsValid()) return 0;
	const int32 id = nextId++;
	FEntry entry{ asset, worldTransform };
	entry.bReceivesDecals = bReceivesDecals;
	if (asset.kind == EModAssetKind::Actor) entry.range = ASceneElement::GetRange(asset.actorClass);
	entries.Add(id, MoveTemp(entry));
	scanTimer = 0.f;
	SetComponentTickEnabled(true);
	return id;
}

void UForeverPropFrameworkComponent::RemoveProp(int32 id)
{
	entries.Remove(id);
	FModProp prop;
	if (spawned.RemoveAndCopyValue(id, prop)) prop.Destroy();
	if (entries.IsEmpty()) SetComponentTickEnabled(false);
}

void UForeverPropFrameworkComponent::Scan(const FVector& view)
{
	pendingSpawn.Reset();
	pendingDestroy.Reset();
	const double nearSquared = FMath::Square(static_cast<double>(spawnDistance));
	const double farSquared = FMath::Square(static_cast<double>(FMath::Max(spawnDistance, despawnDistance)));
	TArray<TPair<double, int32>> candidates;
	for (const auto& [id, entry] : entries) {
		const double distance = FVector::DistSquared(view, entry.transform.GetLocation());
		const bool bSpawned = spawned.Contains(id);
		if (entry.range.bAlways) { // 常驻：只生成不销毁
			if (!bSpawned) candidates.Emplace(distance, id);
			continue;
		}
		const double entryNear = entry.range.bCustom ? FMath::Square(static_cast<double>(entry.range.load)) : nearSquared;
		const double entryFar = entry.range.bCustom ? FMath::Square(static_cast<double>(entry.range.unload)) : farSquared;
		if (bSpawned) {
			if (distance > entryFar) pendingDestroy.Add(id);
		}
		else if (distance < entryNear) candidates.Emplace(distance, id);
	}
	candidates.Sort([](const TPair<double, int32>& a, const TPair<double, int32>& b) { return a.Key > b.Key; });
	for (const TPair<double, int32>& candidate : candidates) pendingSpawn.Add(candidate.Value);
}

void UForeverPropFrameworkComponent::TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction)
{
	Super::TickComponent(deltaTime, tickType, thisTickFunction);
	CORE_GUARD_BEGIN("UForeverPropFrameworkComponent::TickComponent")
	const AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(GetOwner());
	if (!framework || !framework->IsInitialGenerationDone()) return;

	// 用相机位置(坐飞机/火车时pawn可能是载具，相机才是真正看的地方)。
	scanTimer -= deltaTime;
	if (scanTimer <= 0.f) {
		const APlayerCameraManager* camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
		if (!camera) return;
		scanTimer = scanInterval;
		Scan(camera->GetCameraLocation());
	}
	for (int32 ops = FMath::Max(1, maxOpsPerFrame); ops > 0; ops--) {
		if (!pendingDestroy.IsEmpty()) {
			FModProp prop;
			if (spawned.RemoveAndCopyValue(pendingDestroy.Pop(EAllowShrinking::No), prop)) prop.Destroy();
		}
		else if (!pendingSpawn.IsEmpty()) {
			const int32 id = pendingSpawn.Pop(EAllowShrinking::No);
			const FEntry* entry = entries.Find(id);
			if (!entry || spawned.Contains(id)) continue;
			// 蓝图自己销毁了自己(比如被打碎)也记着，走远再回来才重新出现，不会马上又生成一个。
			const FEntry copy = *entry; // 生成Actor会跑蓝图，可能回来增删登记
			FModProp prop = ModProp::Place(GetOwner(), GetOwner()->GetRootComponent(), copy.asset, copy.transform);
			if (!copy.bReceivesDecals) {
				if (UPrimitiveComponent* component = Cast<UPrimitiveComponent>(prop.component.Get())) component->SetReceivesDecals(false);
				if (prop.actor.IsValid()) {
					TInlineComponentArray<UPrimitiveComponent*> components(prop.actor.Get());
					for (UPrimitiveComponent* component : components) component->SetReceivesDecals(false);
				}
			}
			spawned.Add(id, prop);
		}
		else break;
	}
	CORE_GUARD_END
}
