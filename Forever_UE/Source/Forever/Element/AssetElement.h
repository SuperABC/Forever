#pragma once

#include "CoreMinimal.h"
#include "Element/SceneElement.h"
#include <string>

#include "Element/ModProp.h"
#include "Mod/ModAssetSubsystem.h"

#include "AssetElement.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UBoxComponent;
class UPrimitiveComponent;
struct FHitResult;
class Asset;

// 物品/资产在世界里的可视化表示，不持有Asset的所有权，见AssetElement.md。两种形态：
//   普通物品(有AssetMod)：物理体(Cube占位或mod指定的网格)，能被推动、捡走。
//   Fixture(Asset::IsFixture()，有AssetMod)：和普通物品用同一套模型，但不模拟物理；
//   自己显示、阻挡和弹选项，按地面物品距离流式。
UCLASS()
class FOREVER_API AAssetElement : public ASceneElement
{
	GENERATED_BODY()

public:
	AAssetElement();

	// 由UForeverAssetFrameworkComponent::SpawnWorldAsset()在SpawnActor之后立刻调用一次。
	void Init(Asset* inAsset);

	Asset* GetAsset() const { return asset; }

	// 按AssetMod::assetPath/animPath加载模型(静态网格/骨骼网格/Actor)：路径为空返回默认Cube占位；路径非空但加载失败时
	// 打Warning并回退引擎自带的球体，所以返回值总是有效的。投掷预览模型也用这个函数，保证和掉落物同一个模型。
	static FModAsset LoadModel(const UObject* context, const std::string& assetPath, const std::string& animPath);
	// 普通物品生成时Actor的变换。静态网格就是原样(Actor的根是网格本身)；骨骼网格和Actor的根是一个和包围盒一样大的方块，
	// 所以缩放是盒子大小、位置要从模型原点挪到盒子中心。modelTransform=模型原点处的变换(缩放=物品缩放)。
	static FTransform MakeBodyTransform(const UObject* context, const FModAsset& model, const FTransform& modelTransform);

	// 加载界面预热：用这个网格临时生成一个物品实体(不Init，没有Asset)再立刻销毁，把组件注册/物理体创建的一次性开销
	// 摊到加载界面(同UForeverTrafficFrameworkComponent::WarmVehicleClasses)。mesh为空用默认Cube。
	static void SpawnWarmup(UWorld* world, UStaticMesh* mesh, const FVector& location);

	// 投掷：给物理体一个初速度。thrower不为空时忽略与它的碰撞(起点在投掷者胶囊体附近，
	// 不忽略会被顶开)；小而快的球体开连续碰撞检测，避免穿过薄墙/地面。
	// 扔出去以后第一次碰到东西时若是窗就打碎(UForeverWindowFrameworkComponent)；只武装到第一次接触，之后不再响应。
	void Launch(const FVector& velocity, AActor* thrower);

	// 交互选项在运行中变了(add_option/remove_option，由AForeverFrameworkActor::RefreshInteractOptions
	// 调用)：重新烘焙快照；玩家站在触发盒里时同步换掉屏幕上的选项。没有触发盒(资产没有脚本)时空操作。
	void RefreshOptions();
	// 按当前玩家Pawn重新判定自己有没有被玩家人物压着并弹/收选项(换Pawn不会补发Overlap)。
	void SyncOptionsForPlayer();

	// 允不允许弹选项：房间里的物品只在玩家就在这个房间里时才弹(隔着墙站在隔壁房间不弹)，由物品组件在玩家换房间时设置。
	// 玩家正站在触发盒里时立刻显示/撤掉屏幕上的选项。默认允许。
	void SetOptionsAllowed(bool bAllowed);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Fixture：加载同一模型，关物理/重力，留阻挡碰撞和选项触发盒。
	void SetupFixture();

	// 资产带脚本(asset->GetScript()非空)才建：只overlap的触发盒(普通物品是原点周围120x120x80cm；Fixture是网格包围盒
	// 向外扩一圈)，玩家的AForeverCharacter进入时
	// 把asset->GetOptions()推给MeetOption，照抄AVehicleElement::BuildProximityBox。
	void BuildProximityBox();

	// 扔出去的物品碰到东西(Launch里才开通知)：碰到的是窗就打碎。
	UFUNCTION()
	void OnThrownHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void BakeOptions();
	void ShowOptions();
	void HideOptions();

	UPROPERTY()
	TObjectPtr<UBoxComponent> proximityBox;

	// 名字和选项的快照，Overlap回调只读这份，不解引用asset(和AVehicleElement同一套安全原则)。
	FString assetNameOnly;
	TArray<FString> cachedOptions;
	bool bPlayerInBox = false;
	bool bOptionsAllowed = true;
	bool bThrownArmed = false; // Launch后为真，第一次OnThrownHit后为假(之后轻碰不再算投掷)

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> mesh;

	// 骨骼网格/Actor的物品：mesh是看不见的方块(管物理和碰撞)，看得见的是这个，挂在mesh上。
	void SetupModel(bool bVisualOnly = true);
	FModAsset model;
	FModProp visual;

	Asset* asset = nullptr; // 非owning，见类注释
};
