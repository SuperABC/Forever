#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
struct FActorSpawnParameters;
struct FModAsset;

// 摆在场景里的一件东西：静态网格/骨骼网格是宿主身上的一个组件，Actor蓝图是单独的Actor。谁摆的谁负责Destroy。
struct FModProp
{
	TWeakObjectPtr<USceneComponent> component;
	TWeakObjectPtr<AActor> actor;

	bool IsValid() const { return component.IsValid() || actor.IsValid(); }
	void Destroy();
};

// 自由摆放的资产(FModAsset，三种类型)怎么变成场景里的东西，设计见ModProp.md。
namespace ModProp
{
	// 摆一件：网格建成owner的组件(挂到attachParent下)，Actor直接生成在worldTransform。资产无效返回空句柄。
	FModProp Place(AActor* owner, USceneComponent* attachParent, const FModAsset& asset, const FTransform& worldTransform);

	// 一律变成一个Actor(手持武器、spawn_actor、投掷预览这些要移动/挂接的)：网格用引擎自带的网格Actor，可移动。
	AActor* SpawnActor(UWorld* world, const FModAsset& asset, const FTransform& transform, const FActorSpawnParameters& params);
	// 拆开的两步，给要延迟生成的调用方用：按ActorClassOf生成之后、FinishSpawning之前调SetupActor。
	UClass* ActorClassOf(const FModAsset& asset);
	void SetupActor(AActor* actor, const FModAsset& asset);

	// 只当模型用：关掉这个Actor全部组件的碰撞和物理。
	void MakeVisualOnly(AActor* actor);
}
