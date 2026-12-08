#include "Element/AnimatedDecoration.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"

#include "map/feature.h"

namespace {
	USkeletalMesh* LoadMesh(const DecorationInstance& decoration) {
		USkeletalMesh* mesh = LoadObject<USkeletalMesh>(nullptr, UTF8_TO_TCHAR(decoration.meshPath.c_str()));
		if (!mesh) {
			UE_LOG(LogTemp, Warning, TEXT("AnimatedDecoration: failed to load skeletal mesh %s"), UTF8_TO_TCHAR(decoration.meshPath.c_str()));
		}
		return mesh;
	}

	UAnimSequenceBase* LoadAnimation(const DecorationInstance& decoration) {
		UAnimSequenceBase* animation = LoadObject<UAnimSequenceBase>(nullptr, UTF8_TO_TCHAR(decoration.animationPath.c_str()));
		if (!animation) {
			UE_LOG(LogTemp, Warning, TEXT("AnimatedDecoration: failed to load animation %s"), UTF8_TO_TCHAR(decoration.animationPath.c_str()));
		}
		return animation;
	}
}

USkeletalMeshComponent* AnimatedDecoration::Create(AActor* owner, USceneComponent* attachParent,
	const DecorationInstance& decoration, const FTransform& worldTransform) {
	if (!owner) return nullptr;
	USkeletalMesh* mesh = LoadMesh(decoration);
	UAnimSequenceBase* animation = LoadAnimation(decoration);
	if (!mesh || !animation) return nullptr;

	USkeletalMeshComponent* comp = NewObject<USkeletalMeshComponent>(owner, NAME_None, RF_Transient);
	comp->SetSkeletalMeshAsset(mesh);
	if (attachParent) comp->SetupAttachment(attachParent);
	comp->SetMobility(EComponentMobility::Movable);
	// 碰撞和静态模型一样用资产自带的：骨骼网格的碰撞形状来自它的物理资产(不模拟，碰撞体跟着骨骼走)，预设同
	// UStaticMeshComponent默认的BlockAll。物理资产里没有形状就没有碰撞。只在被看到时才更新姿势，远处降低更新频率。
	comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	comp->SetGenerateOverlapEvents(false);
	comp->SetCanEverAffectNavigation(false);
	comp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	comp->bEnableUpdateRateOptimizations = true;
	comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	comp->SetWorldTransform(worldTransform);
	comp->RegisterComponent();
	owner->AddInstanceComponent(comp);

	comp->PlayAnimation(animation, true);
	// 随机起始时间：同一段动画的几个实例不同步。纯表现，不走Core随机流。
	const float length = animation->GetPlayLength();
	if (length > 0.f) comp->SetPosition(FMath::FRandRange(0.f, length), false);
	return comp;
}

void AnimatedDecoration::WarmUp(const DecorationInstance& decoration, TArray<TObjectPtr<UObject>>& keepAlive) {
	if (USkeletalMesh* mesh = LoadMesh(decoration)) keepAlive.AddUnique(mesh);
	if (UAnimSequenceBase* animation = LoadAnimation(decoration)) keepAlive.AddUnique(animation);
}
