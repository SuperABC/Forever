#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "StreamFadeComponent.generated.h"

class UMaterialInterface;
class UMeshComponent;

// 渐变期间被换掉材质的一个材质槽。
USTRUCT()
struct FStreamFadeSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> mesh;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> source;         // 原来显示的材质
	UPROPERTY()
	TObjectPtr<UMaterialInterface> sourceOverride; // 原来组件上的覆盖材质，空=用网格自带的
	UPROPERTY()
	TObjectPtr<UMaterialInterface> fade;           // 临时顶替的渐变材质
	int32 index = 0;
};

// 流式生成/销毁时的渐显渐隐，车(AVehicleElement)和市民(ACitizenElement)共用。渐变期间把每个材质槽临时换成
// UStreamFadeMaterials给的模板材质，用自定义图元数据控制透明程度；完全显示后换回原材质。时长=控制台变量Forever.FadeSeconds。
// 只管外观：什么时候销毁由调用方决定(先FadeOut，等IsFadedOut再销毁)。见StreamFadeComponent.md。
UCLASS()
class FOREVER_API UStreamFadeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStreamFadeComponent();

	// 隐藏程度写在图元的第几个自定义数据(0=车灯亮度，见VehicleElement.md"车灯")。模板材质里是同一个序号。
	static constexpr int32 kHiddenDataIndex = 1;

	// 刚生成：从完全透明开始渐显。
	void Appear();
	// 渐显/渐隐，从当前程度接着变；已经在往这个方向变时什么也不做，可以每帧调。
	void FadeIn();
	void FadeOut();
	// 立刻完全显示(被玩家接管时)。
	void ShowNow();
	bool IsFadedOut() const { return bHiding && hidden >= 1.f; }
	// 0=完全显示，1=完全透明。
	float GetHidden() const { return hidden; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Start(bool bInHiding);
	void SetHidden(float value);
	void SwapToTemplates();
	void RestoreMaterials();

	UPROPERTY()
	TArray<FStreamFadeSlot> slots;
	float hidden = 0.f;
	bool bHiding = false;
	bool bSwapped = false;
};
