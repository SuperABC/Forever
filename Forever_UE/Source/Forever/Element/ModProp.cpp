#include "Element/ModProp.h"
#include "Framework/CoreGuard.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

#include "Mod/ModAssetSubsystem.h"

namespace {
	void SetupSkeletal(USkeletalMeshComponent* comp, const FModAsset& asset)
	{
		comp->SetMobility(EComponentMobility::Movable);
		comp->SetSkeletalMeshAsset(asset.skeletalMesh);
		// 碰撞和静态模型一样用资产自带的：形状来自物理资产(不模拟，碰撞体跟着骨骼走)，没有形状就没有碰撞。
		// 只在被看到时才更新姿势，远处降低更新频率。
		comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		comp->SetGenerateOverlapEvents(false);
		comp->SetCanEverAffectNavigation(false);
		comp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		comp->bEnableUpdateRateOptimizations = true;
		if (asset.animClass) {
			comp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			comp->SetAnimInstanceClass(asset.animClass);
		}
		else if (asset.animation) {
			// 随机起始时间：同一段动画的几个实例不同步。纯表现，不走Core随机流。
			const float length = asset.animation->GetPlayLength();
			comp->AnimationData.AnimToPlay = asset.animation;
			comp->AnimationData.bSavedLooping = true;
			comp->AnimationData.bSavedPlaying = true;
			comp->AnimationData.SavedPosition = length > 0.f ? FMath::FRandRange(0.f, length) : 0.f;
			comp->SetAnimationMode(EAnimationMode::AnimationSingleNode); // 组件注册时按AnimationData开始播放
		}
	}
}

void FModProp::Destroy()
{
	if (USceneComponent* comp = component.Get()) {
		if (AActor* owner = comp->GetOwner()) owner->RemoveInstanceComponent(comp);
		comp->DestroyComponent();
	}
	if (AActor* placed = actor.Get()) placed->Destroy();
	component.Reset();
	actor.Reset();
}

FModProp ModProp::Place(AActor* owner, USceneComponent* attachParent, const FModAsset& asset, const FTransform& worldTransform)
{
	FModProp prop;
	if (!owner || !asset.IsValid()) return prop;
	if (asset.kind == EModAssetKind::Actor) {
		prop.actor = SpawnActor(owner->GetWorld(), asset, worldTransform, FActorSpawnParameters());
		return prop;
	}

	USceneComponent* placed = nullptr;
	if (asset.IsStaticMesh()) {
		UStaticMeshComponent* comp = NewObject<UStaticMeshComponent>(owner, NAME_None, RF_Transient);
		comp->SetStaticMesh(asset.staticMesh);
		comp->SetMobility(EComponentMobility::Static);
		comp->SetGenerateOverlapEvents(false);
		placed = comp;
	}
	else {
		USkeletalMeshComponent* comp = NewObject<USkeletalMeshComponent>(owner, NAME_None, RF_Transient);
		SetupSkeletal(comp, asset);
		placed = comp;
	}
	if (attachParent) placed->SetupAttachment(attachParent);
	placed->SetWorldTransform(worldTransform);
	placed->RegisterComponent();
	owner->AddInstanceComponent(placed);
	prop.component = placed;
	return prop;
}

UClass* ModProp::ActorClassOf(const FModAsset& asset)
{
	switch (asset.kind) {
	case EModAssetKind::StaticMesh: return AStaticMeshActor::StaticClass();
	case EModAssetKind::SkeletalMesh: return ASkeletalMeshActor::StaticClass();
	case EModAssetKind::Actor: return asset.actorClass;
	default: return nullptr;
	}
}

void ModProp::SetupActor(AActor* actor, const FModAsset& asset)
{
	if (asset.kind == EModAssetKind::StaticMesh) {
		if (AStaticMeshActor* meshActor = Cast<AStaticMeshActor>(actor)) {
			meshActor->SetMobility(EComponentMobility::Movable);
			meshActor->GetStaticMeshComponent()->SetStaticMesh(asset.staticMesh);
		}
	}
	else if (asset.kind == EModAssetKind::SkeletalMesh) {
		if (ASkeletalMeshActor* meshActor = Cast<ASkeletalMeshActor>(actor)) SetupSkeletal(meshActor->GetSkeletalMeshComponent(), asset);
	}
}

AActor* ModProp::SpawnActor(UWorld* world, const FModAsset& asset, const FTransform& transform, const FActorSpawnParameters& params)
{
	UClass* actorClass = ActorClassOf(asset);
	if (!world || !actorClass) return nullptr;
	FActorSpawnParameters deferred = params;
	deferred.bDeferConstruction = true;
	deferred.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* actor = CoreGuard::RunEngineCall([&]() {
		return world->SpawnActor<AActor>(actorClass, transform, deferred);
	});
	if (!actor) return nullptr;
	SetupActor(actor, asset);
	CoreGuard::RunEngineCall([&]() { actor->FinishSpawning(transform); });
	return actor;
}

void ModProp::MakeVisualOnly(AActor* actor)
{
	if (!actor) return;
	actor->ForEachComponent<UPrimitiveComponent>(/*bIncludeFromChildActors=*/true, [](UPrimitiveComponent* component) {
		component->SetSimulatePhysics(false);
		component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		component->SetGenerateOverlapEvents(false);
	});
}
