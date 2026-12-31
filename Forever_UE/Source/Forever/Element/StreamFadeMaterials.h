#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "StreamFadeMaterials.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

USTRUCT()
struct FStreamFadeEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> fade;
	int32 users = 0;
	double idleSince = 0.0;
};

// 给任意原材质找一个可以渐变的顶替材质：选模板(/Game/Asset/Core/Common/Material/Fade，由Tools/Internal/StreamFade生成)，
// 再把原材质的贴图、颜色等填进去。同一个原材质共用一份，没人用30秒后释放。原材质资产从不改动。
// 怎么选模板、怎么认参数和贴图见StreamFadeMaterials.md。
UCLASS()
class FOREVER_API UStreamFadeMaterials : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 加载全部模板(开局加载界面调一次)。
	void WarmUp();
	// 让引擎提前准备全部模板画在这种网格上的渲染管线(把模板挨个换到第0个槽再换回)。管线没准备好时引擎会先不画这个网格，
	// 不预热的话第一次渐变会少画一小段时间。开局对一个临时的骨骼网格做一次就行。
	void PrecacheOn(UMeshComponent* mesh);

	// 借一个source的顶替材质，用完Release(source)。不能顶替的(空、贴花/后处理等不是表面材质)返回nullptr，不用还。
	UMaterialInterface* Acquire(UMaterialInterface* source);
	void Release(UMaterialInterface* source);
	// 现在缓存了几份(测试用)。
	int32 GetCachedCount() const { return entries.Num(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UMaterialInterface* LoadTemplate(const FString& name);
	UMaterialInstanceDynamic* MakeFade(UMaterialInterface* source);
	// 通用模板：按参数名、贴图格式和名字认出颜色/法线/粗糙度/金属度/自发光/不透明度。
	void FillGeneric(UMaterialInstanceDynamic* fade, UMaterialInterface* source);
	void ReleaseIdle();

	UPROPERTY()
	TMap<TObjectPtr<UMaterialInterface>, FStreamFadeEntry> entries;
	UPROPERTY()
	TMap<FString, TObjectPtr<UMaterialInterface>> templates;
	TSet<FString> reportedMaterials; // 认不出颜色的材质，每个只打一次日志
	FTimerHandle releaseTimer;
};
