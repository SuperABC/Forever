#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Mod/ModAssetSubsystem.h"
#include "ForeverPlacementComponent.generated.h"

class AForeverCharacter;
class AAssetElement;
class Player;
class Asset;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UCameraComponent;
class UForeverAssetFrameworkComponent;
struct FHitResult;

// 从背包往场景放物品/按住E拿回物品：只看屏幕中心射线，和武器瞄准共用镜头位但不共用bIsAiming。
UCLASS()
class FOREVER_API UForeverPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UForeverPlacementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 背包"放置"按钮调用：asset必须正是拿在左手或右手的Object/Fixture。
	bool BeginPlacement(Asset* asset);
	void CancelPlacement();
	void ConfirmPlacement();
	void RotatePlacement();        // 放置中按R：额外转90°
	void ToggleWallAlignment();    // 放置中按X：跟随朝向 <-> 对齐墙壁

	// 按住E：按下进入和武器相同的瞄准镜头位，松开时取此刻屏幕中心命中的物品。
	void PickupPressed();
	void PickupReleased();

	// 换Pawn/死亡/离开世界：销毁预览并取消两种状态，不改变物品所有权。
	void CancelAll();

	bool IsPlacing() const { return bPlacing; }
	bool IsPickupAiming() const { return bPickupHeld; }
	bool IsPlacementValid() const { return bPreviewValid; }
	bool IsPickupTargetValid() const { return PickupAsset != nullptr; }
	FString GetHudText() const { return HudText; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	float interactionRangeCm = 1000.f; // 放置和E共用的屏幕中心线检测距离

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	float supportProbeCm = 200.f;    // 瞄准墙面时从交点外退后向下找支撑的最大距离

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	float hitBackoffCm = 2.f;

private:
	AForeverCharacter* GetCharacter() const;
	Player* GetPlayer() const;
	UForeverAssetFrameworkComponent* GetAssetFramework() const;
	UCameraComponent* GetAimCamera() const;

	bool TraceCenter(FHitResult& OutHit) const;
	bool FindSupport(const FHitResult& AimHit, FVector& OutSupport, FVector& OutNormal) const;
	bool IsBlocked(const FTransform& ModelTransform) const;
	void UpdatePlacementPreview();
	void ApplyPreviewMaterialToActor(AActor* Actor) const;
	void SetPreviewMaterialColor(bool bValid) const;
	void HidePreviewActor();

	AAssetElement* FindPickupTarget(FHitResult& OutHit) const;
	void UpdatePickupHighlight();
	void EndPickupAim();
	void ClearPickupHighlight();
	void ApplyHighlight(AActor* Actor);
	void RestoreHighlightedMaterials();
	bool TryTakeCurrentTarget();

	FString SidePathForAsset(const Asset* asset) const;
	void NotifyLoseAsset(Asset* asset) const;
	void RemoveWorldOwnership(Asset* asset) const;

	bool EnsurePreviewMaterial();
	bool SpawnPreviewActor(Asset* asset);

	bool bPlacing = false;
	bool bPickupHeld = false;
	bool bAlignToWall = true;
	bool bPreviewBlocked = true;
	bool bPreviewValid = false;
	int32 ManualQuarterTurns = 0;

	// 只读的当前预览状态。Asset本身仍归Player持有，确认才转移所有権。
	// Asset是Core的普通C++对象不是UObject；只在Player仍持有它(手/场景)期间使用，取消时置空。
	Asset* PlacementAsset = nullptr;
	Asset* PickupAsset = nullptr;
	UPROPERTY()
	TObjectPtr<AActor> PreviewActor;
	UPROPERTY()
	TObjectPtr<AActor> HighlightActor;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PreviewMaterial;
	UPROPERTY()
	TArray<TObjectPtr<UPrimitiveComponent>> HighlightComponents;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> HighlightOriginalMaterials;
	TArray<int32> HighlightMaterialCounts;

	FModAsset PreviewModel;
	FBox PreviewLocalBounds;
	FVector PreviewModelLocation = FVector::ZeroVector;
	FRotator PreviewRotation = FRotator::ZeroRotator;
	FVector PreviewModelScale = FVector::OneVector;
	FString PreviewModelKey;
	FString HudText;
};
