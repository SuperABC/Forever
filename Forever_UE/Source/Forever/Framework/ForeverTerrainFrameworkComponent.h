#pragma once

#define NOMINMAX

#include <vector>
#include <utility>
#include <memory>
#include <cstdint>

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ProceduralMeshComponent.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverTerrainFrameworkComponent.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class Map;

// 某一级LOD mesh经过接缝修正后的四条边界顶点(每条边TERRAIN_LOD_GRID_SUBDIV+1个点,
// 见ForeverTerrainFrameworkComponent.cpp里这个常量)
struct FForeverLodBoundary {
	TArray<FVector> bottom; // vy=0
	TArray<FVector> top;    // vy=TERRAIN_LOD_GRID_SUBDIV
	TArray<FVector> left;   // vx=0
	TArray<FVector> right;  // vx=TERRAIN_LOD_GRID_SUBDIV
};

// 一级LOD网格算出来的结果(后台线程算，游戏线程提交)，见.md"显示网格的重建"。
struct FForeverTerrainLevelMesh {
	int32 level = 0;
	TArray<FVector> vertices;
	TArray<int32> triangles;
	TArray<FVector> normals;
	TArray<FColor> colors;
	TArray<FProcMeshTangent> tangents;
};

// 一次重建要做的事：从粗到细的若干级，和这批全部生效后的状态。
struct FForeverTerrainBuildBatch {
	struct FJob {
		int32 level = 0;
		std::pair<int, int> pivot;
		float size = 0.f;
		int childPos = 0;      // 4x4挖洞位掩码，最细画的那级=0(填满)
		int edgeFlags = 0;     // bit0左 bit1右 bit2下 bit3上：与粗一级重合的边
		int parentOffsetX = 0, parentOffsetY = 0;
	};
	TArray<FJob> jobs;                                  // 从粗到细
	std::vector<std::pair<int, int>> pivots;            // 这批生效后每级的pivot(含不画的级)
	int32 finest = 0;                                   // 这批生效后最细画到第几级
	std::vector<FForeverLodBoundary> boundaries;        // 起始=提交时的lodBoundaries拷贝，算的过程中更新
	TArray<FForeverTerrainLevelMesh> meshes;            // 和jobs一一对应
};

// 动态LOD(clipmap式)地形网格 + 隧道口侧壁(水面见ForeverWaterFrameworkComponent)。挖洞在网格生成时用凸多边形裁剪完成。
// 详见ForeverTerrainFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverTerrainFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverTerrainFrameworkComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	// 由AForeverFrameworkActor在Map::InitTerrains跑完后调用一次:创建LOD网格
	// 组件、构建材质/纹理数组、构建隧道口侧壁。map生命周期由调用方(AForeverFrameworkActor)持有。
	void GenerateTerrain(Map* inMap);

	// 地图正中心的世界坐标(含地形高度采样,向上留出安全余量),供ForeverPlayerGameMode计算出生点用。
	FVector GetMapCenterWorldLocation() const;

	bool IsTerrainGenerated() const { return map != nullptr; }

	// 各级LOD的中心：{{pivotX,pivotY}, 边长(element)}，下标=级别，区域=[(pivot-1)×半边长, (pivot+1)×半边长]。
	// 水面网格跟着同一组中心走(UForeverWaterFrameworkComponent)。第一批网格提交之前(IsLodBuilt为false)里面还不是有效值。
	const std::vector<std::pair<std::pair<int, int>, float>>& GetLodPivots() const { return currentPivots; }
	bool IsLodBuilt() const { return bLodBuilt; }

	// 等后台的显示网格计算结束(结果丢弃，下一帧重新算)。删map之前、以及将来运行时改地图(挖洞、改高度)之前必须调，
	// 后台线程正在读map。见.md"显示网格的重建"。
	void WaitForPendingBuild();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 地形碰撞(BuildCollisionChunks开局一次建好、后台线程烘焙)是否都烘焙完了。开局的"加载场景外壳"那一步等它，
	// 免得世界解冻时脚下还没有地面。烘焙失败或超时(kCollisionWaitSeconds)也返回true，并打Error。
	bool IsCollisionReady();

private:
	// 按玩家位置和相机离地高度规划这一帧要重建哪几级(带迟滞)，没有要做的返回false(只改了不画的级的pivot时直接记下)。
	bool PlanBuild(const FVector& pawnMap, const FVector& cameraMap, FForeverTerrainBuildBatch& batch);
	// 按jobs从粗到细算出每级网格(只读map，可以在后台线程跑)。
	void RunBuild(FForeverTerrainBuildBatch& batch) const;
	// 游戏线程：同一帧换上这批所有网格、隐藏不画的级、记下pivot/边界/最细级。
	void CommitBuild(FForeverTerrainBuildBatch& batch);
	// 算一级网格(纯计算，不碰UObject)。parentBoundary是粗一级修正后的边界(没有/不重合时不用)。
	void ComputeLevel(const FForeverTerrainBuildBatch::FJob& job, const FForeverLodBoundary* parentBoundary,
		FForeverTerrainLevelMesh& out, FForeverLodBoundary& outBoundary) const;

	// 地形碰撞：全图按TERRAIN_COLLISION_CHUNK见方分块，每块一个只碰不画的程序网格，开局一次建好、后台线程烘焙，之后不再重建。
	// 和显示用的LOD网格无关，精度按地形数据本身：没有细化高度的格子正好是2个三角形(Map::SampleHeight在这种格子里就是两片平面)，
	// 自己或8邻有细化高度的格子按16x16小格建(和L0显示网格完全一致，邻格之间没有裂缝)，有hatch的三角形按洞裁剪。见.md"碰撞"。
	void BuildCollisionChunks();
	void BuildCollisionChunk(int32 ex0, int32 ey0, int32 ex1, int32 ey1, TArray<FVector>& outVertices, TArray<int32>& outTriangles) const;

	// 隧道口侧壁mesh：对Map::GetTunnelWallHatches()的每个hatch在洞的两条长边各做一条竖直的墙(有厚度，
	// 内面可见、可碰撞)，其它hatch没有墙，见.cpp注释。
	void BuildTunnelWalls();

	// 采样地图高度(mapX/mapY为地图元素单位坐标),转发Map::SampleHeight(含细化高度),BuildLevel与出生点计算共用
	float SampleHeight(float mapX, float mapY) const;

	Map* map = nullptr; // 非持有,AForeverFrameworkActor拥有生命周期

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> gridMeshes;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> tunnelWallMesh;

	// 地形碰撞分块(只碰不画)，见BuildCollisionChunks。
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> collisionChunks;
	// 每块是否已经烘焙完(或者没有三角形、不用烘焙)；全部完成后bCollisionReady置true，不再检查。
	TArray<bool> collisionChunkReady;
	bool bCollisionReady = false;
	double collisionStartSeconds = 0.0;

	// 侧壁材质：地形材质按世界XY投影采样，竖直面上是拉伸的竖条纹，所以侧壁用单色Pure材质(Color参数)；
	// 以后有三平面/UV贴图的材质时换这个。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain")
	TObjectPtr<UMaterialInterface> tunnelWallBaseMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> tunnelWallMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> terrainMaterial;

	// 固定的基础材质M_Terrain(编辑器可覆盖),构造函数里ConstructorHelpers加载。材质实例的全部纹理/参数由FTerrainMaterialBuilder创建。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain")
	TObjectPtr<UMaterialInterface> terrainBaseMaterial;

	// 每个element的最近水面高度(见FTerrainMaterialBuilder::BuildWaterLevelField)，BuildLevel用它给顶点算水深(顶点色R)。
	std::vector<float> waterLevelField;
	int32 waterFieldWidth = 0;

	// 顶点处的水深(米，正=在水下)，没有水返回WaterDepthMinMeters。mapX/mapY是element坐标，height是该点地面高度(element)。
	float SampleWaterDepthMeters(float mapX, float mapY, float height) const;

	// {{pivotX,pivotY}, size(地图元素单位)},下标即LOD等级(0最细)。不画的级也照常更新pivot。
	std::vector<std::pair<std::pair<int, int>, float>> currentPivots;
	std::vector<FForeverLodBoundary> lodBoundaries;

	// ---- 显示网格的重建(见.md"显示网格的重建"，2026-12-19) ----
	// 后台线程在算的那一批；算完下一帧在游戏线程提交。
	TFuture<TSharedPtr<FForeverTerrainBuildBatch>> pendingBuild;
	bool bLodBuilt = false;          // 第一批是否已经提交(第一批同步算，免得开局脚下没有地面)
	int32 committedFinest = 0;       // 当前最细画到第几级(更细的级隐藏)
	FVector lastPawnMap = FVector::ZeroVector;

	// 每级pivot的迟滞(以半边长为单位)：玩家离当前中心超过 0.5+这个值 才移动。<=0.25 能保证细一级总落在粗一级允许的位置上。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain|LOD")
	float lodPivotHysteresis = 0.1f;
	// 相机离地高度超过 lodSkipBaseHeight×2^i(UE单位)就不画第i级(最细画的那级把中间填满)：默认20米不画L0、40米不画L1……
	UPROPERTY(EditDefaultsOnly, Category = "Terrain|LOD")
	float lodSkipBaseHeight = 2000.f;
	// 最细画的级最多到这一级(用户定4：L4是还能显示洞口的最粗一级)。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain|LOD")
	int32 lodMaxFinestLevel = 4;
	// 往下降时要降到门槛×(1-这个值)以下才恢复细一级，免得在门槛附近来回切。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain|LOD")
	float lodSkipHysteresis = 0.2f;
	// 一帧里玩家移动超过这个距离(UE单位，传送/跳时间/读档)就同步算，不等后台(否则新位置下面暂时没有细网格)。
	UPROPERTY(EditDefaultsOnly, Category = "Terrain|LOD")
	float lodSyncJumpDistance = 20000.f;
};
