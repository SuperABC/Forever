#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverVegetationFrameworkComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialParameterCollection;
class Map;

// 全图植被的统一渲染：每个StaticMesh一个ISM，所有树都是它的实例。GenerateVegetation一开始就把
// Core(Map::GetVegetation())里用到的mesh全部加载好、建好ISM，再批量添加初始实例；之后运行时
// 只通过AddTree/RemoveTree增删实例，不再创建组件。详见ForeverVegetationFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverVegetationFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverVegetationFrameworkComponent();

	// 由AForeverFrameworkActor在Map::InitBuildings跑完、地形生成之后调用一次。map生命周期由
	// 调用方持有。
	void GenerateVegetation(Map* inMap);

	// 运行时新增一棵树，mapX/mapY是地图element坐标，yaw是弧度，scale是最终缩放(不再叠加随机)，
	// Z按地形高度自动取。mesh不在预加载列表里时现场加载一次(会打Warning)。返回树id，失败返回-1。
	int32 AddTree(const FString& meshPath, float mapX, float mapY, float yaw, float scale);

	// 按id删除一棵树，id不存在返回false。
	bool RemoveTree(int32 treeId);

	// 每帧由AForeverFrameworkActor::Tick调用：累加风相位，把相位/风力/风向写进MPC_Wind，树的
	// 材质(WPO)读这张表来摆动。见ForeverVegetationFrameworkComponent.md"风"一节。
	void UpdateWind(float deltaTime);

	// 雨雪粒子借用风向。
	FVector GetWindDirection() const { return windDirection; }

	// 天气对风的倍数(1=微风基准)：strengthScale乘windStrength，speedScale乘windSpeed。由
	// UForeverWeatherFrameworkComponent每帧写入已经平滑好的值。
	void SetWindScale(float strengthScale, float speedScale) {
		windStrengthScale = strengthScale;
		windSpeedScale = speedScale;
	}

private:
	struct FTreeSlot {
		int32 meshIndex = INDEX_NONE;
		int32 instanceIndex = INDEX_NONE;
	};

	// 返回mesh在meshComponents里的下标，加载失败返回INDEX_NONE。
	int32 GetOrCreateMesh(const FString& meshPath);
	FTransform MakeTreeTransform(float mapX, float mapY, float yaw, float scale) const;
	void RegisterInstance(int32 treeId, int32 meshIndex, int32 instanceIndex);

	Map* map = nullptr; // 非持有,AForeverFrameworkActor拥有生命周期

	// ISM实例的剔除距离(UU)，超过End的树不渲染。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation")
	int32 cullDistanceStart = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation")
	int32 cullDistanceEnd = 60000;

	// 按网格本身的高度(包围盒，cm，不含实例缩放)分档的渲染设置，见.md"按网格大小的渲染设置"：
	// 矮于shrubHeight的算灌木：剔除距离=max(shrubCullDistanceMin, 高度*shrubCullDistancePerHeight)(不超过cullDistanceEnd)、
	// 无碰撞、不进距离场、超过shrubWpoDisableDistance不算WPO；矮于noShadowHeight的再关掉投影。树(不矮于shrubHeight)保持原样。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Small")
	float shrubHeight = 300.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Small")
	float noShadowHeight = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Small")
	int32 shrubCullDistanceMin = 12000;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Small")
	float shrubCullDistancePerHeight = 160.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Small")
	int32 shrubWpoDisableDistance = 4000;

	// 风：摆动速度(弧度/秒，相位增速)、树梢最大偏移(cm)、水平风向(Z分量不使用)。
	UPROPERTY(EditAnywhere, Category = "Vegetation|Wind")
	float windSpeed = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Vegetation|Wind")
	float windStrength = 60.f;

	UPROPERTY(EditAnywhere, Category = "Vegetation|Wind")
	FVector windDirection = FVector(1.0, 0.4, 0.0);

	float windStrengthScale = 1.f;
	float windSpeedScale = 1.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> windCollection;
	bool windCollectionFailed = false;
	bool windParameterWarned = false;
	float windPhase = 0.f;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> meshComponents;

	TMap<FString, int32> meshIndexByPath;
	// treeId -> 它当前所在的ISM和实例下标
	TMap<int32, FTreeSlot> treeSlots;
	// 每个ISM的实例下标 -> treeId(RemoveAtSwap之后用来修正被换过来的那棵树)
	TArray<TArray<int32>> instanceTreeIds;
	int32 nextTreeId = 0;
};
