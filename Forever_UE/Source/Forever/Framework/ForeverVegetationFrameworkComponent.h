#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverVegetationFrameworkComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
struct FModAsset;
class UMaterialParameterCollection;
class Map;
class USceneCaptureComponent2D;

// 全图植被的统一渲染：所有树都是ISM实例。灌木(矮于shrubHeight)每个StaticMesh一个ISM；树按"网格×空间格子"
// 分ISM，好按格子离玩家的距离开关投影(见.md"树的阴影和远处")。GenerateVegetation一开始就把Core(Map::GetVegetation())
// 里用到的mesh全部加载好，再按组件批量添加初始实例；之后运行时只通过AddTree/RemoveTree增删实例。
// 详见ForeverVegetationFrameworkComponent.md。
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
	// Z按地形高度自动取。资产没加载过时现场加载一次。返回树id，失败返回-1。
	int32 AddTree(const FString& assetPath, const FString& animPath, float mapX, float mapY, float yaw, float scale);

	// 按id删除一棵树，id不存在返回false。
	bool RemoveTree(int32 treeId);

	// 每帧由AForeverFrameworkActor::Tick调用：累加风相位，把相位/风力/风向写进MPC_Wind，树的
	// 材质(WPO)读这张表来摆动。见ForeverVegetationFrameworkComponent.md"风"一节。
	void UpdateWind(float deltaTime);

	// 每帧由AForeverFrameworkActor::Tick调用(内部每treeShadowUpdateInterval秒算一次)：按相机到每个树格子的水平距离
	// 开关那个格子的投影，进treeShadowDistance开、出treeShadowExitDistance关。
	void UpdateTreeShadows(float deltaTime);

	// 雨雪粒子借用风向。
	FVector GetWindDirection() const { return windDirection; }

	// 天气遮挡图不拍植被：全部 ISM 植被组件进 HiddenComponents，已生成的非静态树 Prop 进 HiddenComponents/HiddenActors。
	void AddSceneCaptureExclusions(USceneCaptureComponent2D* capture) const;

	// 天气对风的倍数(1=微风基准)：strengthScale乘windStrength，speedScale乘windSpeed。由
	// UForeverWeatherFrameworkComponent每帧写入已经平滑好的值。
	void SetWindScale(float strengthScale, float speedScale) {
		windStrengthScale = strengthScale;
		windSpeedScale = speedScale;
	}

private:
	struct FTreeSlot {
		int32 meshIndex = INDEX_NONE;     // 所在组件在meshComponents里的下标
		int32 instanceIndex = INDEX_NONE;
	};

	// 每个ISM组件的附加信息，和meshComponents同下标。
	struct FComponentInfo {
		bool bTree = false;      // 树(按格子分、投影按距离开关)；灌木一个网格一个组件、投影固定
		FIntPoint cell = FIntPoint::ZeroValue;
		bool bCasting = false;
	};

	// 不是静态网格的树(骨骼网格/Actor)：交给UForeverPropFrameworkComponent按距离生成，没有统一的风摆和按格投影。
	void AddPropTree(int32 treeId, const FModAsset& asset, const FTransform& transform);
	TMap<int32, int32> propTrees; // 树id -> prop id
	// 返回这个网格在location处该用的组件下标(树按格子，灌木只有一个)，没有就新建。
	int32 GetOrCreateComponent(UStaticMesh* mesh, const FVector& location);
	FTransform MakeTreeTransform(float mapX, float mapY, float yaw, float scale) const;
	void RegisterInstance(int32 treeId, int32 meshIndex, int32 instanceIndex);

	Map* map = nullptr; // 非持有,AForeverFrameworkActor拥有生命周期

	// 灌木剔除距离的上限(UU)，见下面shrub*。树不用它(见treeCullDistance)。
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

	// 树(不矮于shrubHeight)，见.md"树的阴影和远处"：远处的树要一直看得到(用户定)，只去掉阴影和摆动。
	// 剔除距离(UU)，0=不剔除(Nanite自己给远处减面)。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	int32 treeCullDistance = 0;

	// 超过这个距离(UU)不算风摆WPO：不晃，也不再每帧让它盖住的阴影页作废。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	int32 treeWpoDisableDistance = 8000;

	// 树按这个边长(UU)的水平格子分组件；格子到相机的水平距离不超过treeShadowDistance时投影，超过treeShadowExitDistance关(中间保持，免得在边界来回翻)。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeCellSize = 25600.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowDistance = 30000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowExitDistance = 35000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowUpdateInterval = 0.25f;

	float treeShadowTimer = 0.f;

	// 树影代理：有代理 LOD 的树，高模只画主画面；80m 格子内用中模(WPO)投影，离开格子边界 40m 后才回无 WPO 粗模。
	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowProxyCellSize = 8000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowProxyEnterDistance = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vegetation|Tree")
	float treeShadowProxyExitDistance = 4000.f;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> shadowProxyComponents;

	TArray<FIntPoint> shadowProxyCells;
	TArray<uint8> shadowProxyState; // 2=尚未初始化，1=中模，0=粗模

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
	TArray<FComponentInfo> componentInfos;

	// "网格路径|格子X,格子Y"(灌木没有格子部分) -> 组件下标
	TMap<FString, int32> componentIndexByKey;
	// treeId -> 它当前所在的ISM和实例下标
	TMap<int32, FTreeSlot> treeSlots;
	// 每个ISM的实例下标 -> treeId(RemoveAtSwap之后用来修正被换过来的那棵树)
	TArray<TArray<int32>> instanceTreeIds;
	int32 nextTreeId = 0;
};
