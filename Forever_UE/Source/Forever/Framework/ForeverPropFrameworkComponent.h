#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"

#include "Element/ModProp.h"
#include "Element/SceneElement.h"
#include "Mod/ModAssetSubsystem.h"

#include "ForeverPropFrameworkComponent.generated.h"

// 自由摆放的骨骼网格和Actor按相机距离分帧生成/销毁：建筑外的(园区/绿化区装饰、站牌、树)，以及建筑装饰里自己定了距离的Actor
// (继承ASceneElement并填了loadDistance)。静态网格不走这里(各域自己合并成ISM常驻)，建筑里其余的跟建筑近处LOD走。
// 详见ForeverPropFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverPropFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverPropFrameworkComponent();

	// 登记一件，返回id(>0)；资产无效返回0。
	// bReceivesDecals=false: 生成出来的全部组件都不接收任何贴花(天气贴花用，例如非静态树)。
	int32 AddProp(const FModAsset& asset, const FTransform& worldTransform, bool bReceivesDecals = true);
	// 注销，已经生成的立刻销毁。id不存在时空操作。
	void RemoveProp(int32 id);

	// 现在生成着几件(测试用)。
	int32 GetSpawnedCount() const { return spawned.Num(); }
	// 某一件现在的句柄，没生成时无效(测试用)。
	FModProp GetProp(int32 id) const { return spawned.FindRef(id); }

	virtual void TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction) override;

	// 相机走到这个距离(cm)以内生成，超过despawnDistance销毁。Actor的类自己定了范围(ASceneElement)的用它自己的。
	UPROPERTY(EditAnywhere, Category = "Prop")
	float spawnDistance = 20000.f;
	UPROPERTY(EditAnywhere, Category = "Prop")
	float despawnDistance = 23000.f;
	// 每帧最多生成和销毁几件。
	UPROPERTY(EditAnywhere, Category = "Prop")
	int32 maxOpsPerFrame = 2;
	// 隔多久按距离重新挑一遍(秒)。
	UPROPERTY(EditAnywhere, Category = "Prop")
	float scanInterval = 0.25f;

private:
	struct FEntry
	{
		FModAsset asset; // 由UModAssetSubsystem的缓存持有，不用UPROPERTY
		FTransform transform;
		FSceneElementRange range; // Actor的类自己定的范围，bCustom=false用上面两个默认距离
		bool bReceivesDecals = true;
	};
	void Scan(const FVector& view);

	TMap<int32, FEntry> entries;
	TMap<int32, FModProp> spawned;
	TArray<int32> pendingSpawn; // 最近的在末尾
	TArray<int32> pendingDestroy;
	float scanTimer = 0.f;
	int32 nextId = 1;
};
