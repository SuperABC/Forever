#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "Mod/ModAssetSubsystem.h"

#include <string>

#include "ForeverBuildingFrameworkComponent.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCompoundCollisionComponent;
class Map;
class Building;
class Room;

// 六材质槽Box网格的ISM池key：每个面一种材质，下标=Core的SURFACE_SIDE(西东北南上下)，和Box网格的槽位顺序一致。
struct FBoxMaterialKey {
	UMaterialInterface* slots[6] = {};
	bool operator==(const FBoxMaterialKey& other) const {
		for (int32 i = 0; i < 6; i++) if (slots[i] != other.slots[i]) return false;
		return true;
	}
	bool operator<(const FBoxMaterialKey& other) const {
		for (int32 i = 0; i < 6; i++) if (slots[i] != other.slots[i]) return slots[i] < other.slots[i];
		return false;
	}
	bool IsUniform() const {
		for (int32 i = 1; i < 6; i++) if (slots[i] != slots[0]) return false;
		return true;
	}
	friend uint32 GetTypeHash(const FBoxMaterialKey& key) {
		uint32 hash = 0;
		for (int32 i = 0; i < 6; i++) hash = HashCombine(hash, GetTypeHash(key.slots[i]));
		return hash;
	}
};

// 外壳实例的贴图坐标系：建筑的朝向(水平单位向量)和楼体角点(世界坐标，cm，Z=地坪)。写进每实例自定义数据[0..4]，
// 建筑母材质M_Building按它铺贴图，砖缝/面板缝从墙角和地坪开始、整栋楼连续。
struct FShellFrame {
	float cosR = 1.f, sinR = 0.f;
	FVector origin = FVector::ZeroVector;
	static constexpr int32 kFloats = 5;
	void Append(TArray<float>& out) const { out.Append({ cosR, sinR, static_cast<float>(origin.X), static_cast<float>(origin.Y), static_cast<float>(origin.Z) }); }
};

// 每栋Building各有一个专属ABuildingElement(Source/Forever/Element/BuildingElement.h)，两级LOD
// (Far是真实外壳，Near再加室内细节)、外壳ISM和电梯轿厢表现都在Element里。这个组件负责按
// map->GetBuildings()生成Element、缓存全地图共用的默认资产和外壳池、提供全局共享的LOD/外壳预算
// 和"冻结世界"机制。设计与性能背景见ForeverBuildingFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverBuildingFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverBuildingFrameworkComponent();

	// 由AForeverFrameworkActor在Map::InitBuildings()跑完后调用一次。map生命周期由调用方持有。
	// 遍历map->GetBuildings()给每栋building各SpawnActor一个ABuildingElement并Init()；Init只绑定
	// 数据并排近处阶段，墙/地板/天花板外壳由各Element的BuildShell排队建完，Near细节随后按距离构建。
	void GenerateBuildings(Map* inMap);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	// PIE停止/退出游戏时置空map——这个组件自己的TickComponent只用来重置每帧LOD操作预算，
	// 不解引用任何Building*/Map*，理论上不置空也不会崩，但和其它Framework组件保持同一套
	// 约定(见AForeverFrameworkActor::EndPlay的说明：各域在EndPlay里同步delete)。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 供ABuildingElement调用——按BuildingMod软路径覆盖返回对应的材质/网格，路径为空或加载
	// 失败时回退到调用方传入的fallback(通常是下面几个Get默认值)。按软路径缓存，避免同一个
	// 软路径被不同building各自重复LoadObject。
	UMaterialInstanceDynamic* ResolveMaterial(const std::string& softPath, UMaterialInstanceDynamic* fallback);
	// 同上，按Core的材质编号(SurfaceStyle::materials，0=没指定)查：外壳有几十万个面，不能每个面都拼一次路径字符串。
	UMaterialInstanceDynamic* ResolveSurface(uint16 id, UMaterialInstanceDynamic* fallback);
	// 只认静态网格(楼梯、坡道、轿厢、窗，以及已经知道是静态网格的家具)。
	UStaticMesh* ResolveMesh(const std::string& softPath, UStaticMesh* fallback);
	// 自由摆放的(装饰、家具、固定物品)：静态网格/骨骼网格/Actor都行。
	FModAsset ResolveAsset(const std::string& assetPath, const std::string& animPath);

	// 加载界面的"预热建筑"阶段：把所有建筑的自定义模型(BuildingMod::AddDecoration，如Mohar整栋楼的成品模型)提前同步加载好
	// (编辑器里等网格编译完)，每种网格再临时注册一个组件立刻销毁。这些模型只在走近(near LOD)时才建，不预热的话第一次走近
	// 要在游戏线程里同步加载网格+材质+贴图，大模型会卡很久。加载完的资产留在UModAssetSubsystem的缓存里，之后BuildDecorations直接命中。
	void WarmUpDecorations();

	// 全地图共用的默认资产——ABuildingElement在没有mod覆盖时用这些做ResolveMaterial/
	// ResolveMesh的fallback参数。
	UStaticMesh* GetCubeMesh() const { return cubeMesh; }
	// 第一次用到时才加载(不在构造函数里，见cpp)。
	UStaticMesh* GetDefaultStairMesh();
	UStaticMesh* GetDefaultRampMesh();
	UStaticMesh* GetDefaultCabinMesh();
	UMaterialInstanceDynamic* GetDefaultWallMaterial() const { return defaultWallMaterial; }
	UMaterialInstanceDynamic* GetDefaultFloorMaterial() const { return defaultFloorMaterial; }
	UMaterialInstanceDynamic* GetDefaultCeilingMaterial() const { return defaultCeilingMaterial; }

	// 共享配置，Element的Tick/动画计算直接读取。
	// 远->近的触发距离。比近->远的阈值小，两者之间是迟滞区，避免临界距离附近反复Near/Far切换。
	float GetLodNearEnterDistance() const { return lodNearEnterDistance; }
	// 近->远的触发距离。
	float GetLodFarExitDistance() const { return lodFarExitDistance; }
	// 家具碰撞的建/拆距离(地图单位，默认4/8，即40米/80米，用户定)：只有这么近的楼才建家具的组合碰撞体，家具显示仍按上面的近处距离。
	float GetFurnitureCollisionEnterDistance() const { return furnitureCollisionEnterDistance; }
	float GetFurnitureCollisionExitDistance() const { return furnitureCollisionExitDistance; }
	// 近处LOD距离里高度差的权重(和市民/载具流式一样放大5倍)，见ABuildingElement::GetLodDistance。
	static constexpr float kLodHeightWeight = 5.f;
	float GetCabinCruiseSpeed() const { return cabinCruiseSpeed; }
	float GetCabinEaseSeconds() const { return cabinEaseSeconds; }

	// 全地图共享的每帧LOD操作预算：Element执行任何LOD操作前先来申请，失败就下一帧再试。
	// 按时间算(2026-12-19，原来固定每帧1条，不看那条有多贵)：这一帧第一条一定给，之后从第一条开始算起没超过lodOpBudgetMs就继续给，
	// 冻结等近处细节时(开局/读档的黑屏)放宽到lodOpBudgetFrozenMs；另有每帧最多maxLodOpsPerTick条的上限。
	// 按GFrameCounter判断换帧，不依赖框架组件和各Element的Tick先后。
	bool TryConsumeLodOpBudget();

	// 外壳(整栋楼的墙/地板/天花板，开局每栋只建一次，常驻)的每帧预算，和近处LOD操作的预算分开：
	// 开局全城一千多栋要在冻结期间建完，不能受近处LOD"每帧1条"的限制。
	bool TryConsumeShellBudget() {
		if (frameShellBudgetRemaining <= 0) return false;
		frameShellBudgetRemaining--;
		return true;
	}

	// ---- 全城合并的外壳ISM(墙/地板/天花板) ----
	// 外壳开局建一次就不再增删，所以所有建筑共用ISM：按(网格单元, 材质)分池，每个池一个常驻UInstancedStaticMeshComponent，
	// 挂在框架Actor上。Element建外壳时只把实例排进来(QueueShell*)，全部建筑建完(NotifyShellBuilt数到
	// RegisterShellBuilding登记的数量)后一次性提交。网格单元是为了按距离开关阴影(ISM的阴影是组件级的)：
	// 只有离玩家近的单元投射阴影，见shellCellSize/UpdateShellShadows。
	// cellPos=这栋建筑的中心(地图单位)，决定放进哪个单元。transform是世界空间，frame写进每实例自定义数据。
	// collisionOwner：这个实例的碰撞归哪个Actor(建筑Element)。外壳ISM只画不碰，碰撞在提交时按collisionOwner合成每栋楼一个组合碰撞体，见.md"碰撞"。
	void QueueShellCube(AActor* collisionOwner, const FVector2D& cellPos, const FTransform& transform, const FShellFrame& frame, UMaterialInterface* material);
	void QueueShellBox(AActor* collisionOwner, const FVector2D& cellPos, const FTransform& transform, const FShellFrame& frame, const FBoxMaterialKey& key);
	// 常驻的整件模型(露天房间的家具：屋顶设备、露台桌椅；窗)：和外壳同一套分单元合并、按距离投影，一直显示。碰撞用资产自带的。
	// lightRoom：这是这个房间的一扇窗(走廊的窗不传)；房间灯亮着时玻璃发光，见ForeverRoomLightFrameworkComponent.md。
	// windowBuilding/windowIndex：这是这栋楼的第几扇窗(Building::GetWindowInstances的下标)。窗的碰撞单独成包、带编号，
	// 提交后登记给UForeverWindowFrameworkComponent(打碎窗户，见ForeverWindowFrameworkComponent.md)。
	void QueueShellProp(AActor* collisionOwner, const FVector2D& cellPos, const FTransform& transform, const FString& meshPath, const Room* lightRoom = nullptr,
		Building* windowBuilding = nullptr, int32 windowIndex = -1);
	void RegisterShellBuilding() { expectedShellBuildings++; }
	bool GetIndoorFurnitureShadow() const { return indoorFurnitureShadow; }
	void NotifyShellBuilt();

	// 冻结世界(全局时间倍率置0)直到所有building的LOD切换队列清空，TickComponent检测到清空后恢复1。
	// 由切换玩家控制权(ForeverStoryFrameworkComponent::ApplyControlChange)触发。Tick仍按正常帧率
	// 调用、只是DeltaTime缩放为0，而LOD队列的处理不读DeltaTime，所以冻结期间队列照常排空。
	void RequestFreezeUntilLodSettled();

	// 世界是否"视觉稳定"：没有处于RequestFreezeUntilLodSettled的冻结中，且没有building还在切换LOD。
	// 供开局黑屏(UFadeWidget)判断什么时候可以渐隐。
	// 还要求game_start广播完之后过了几帧(近处LOD从那时起才开始排队)。
	bool IsLodSettled() const { return IsShellSettled() && postGameStartFrames > kPostGenerationGateFrames; }
	// 同上但不看game_start：开局剧情之前等全城外壳建完("加载场景外壳")用。
	bool IsShellSettled() const { return postGenerationFrames > kPostGenerationGateFrames && !bFrozenForLod && pendingLodTransitionCount <= 0; }

	// 生成阶段是否已经全部执行完(AForeverFrameworkActor::IsWorldGenerated)：从这时起建全城外壳("加载场景外壳")，
	// 此时game_start可能还没广播，玩家还是过渡用的DefaultPawn。
	bool IsWorldGenerationDone() const;
	// game_start已广播完(AForeverFrameworkActor::IsInitialGenerationDone)：玩家已经是真正要操控的Pawn，
	// ABuildingElement从这时起才按玩家距离做近处LOD，免得先在过渡Pawn(地图中心)附近白建一圈近处LOD。
	bool IsGameStarted() const;

	// 供ABuildingElement在自己的Tick里transitionPending置true/false时同步调用，维护一个
	// 全局"还有多少栋building正在切换LOD"的计数——不需要框架组件反过来遍历所有Element逐个
	// 查询transitionPending，O(1)。
	void NotifyLodTransitionStarted();
	void NotifyLodTransitionFinished();

private:
	Map* map = nullptr;

	// 合并外壳ISM的池。ISM由框架Actor的组件树持有(AddInstanceComponent)，这里是裸指针。
	struct FShellCubeKey {
		int32 cx = 0, cy = 0;
		UMaterialInterface* material = nullptr;
		bool operator==(const FShellCubeKey& o) const { return cx == o.cx && cy == o.cy && material == o.material; }
		friend uint32 GetTypeHash(const FShellCubeKey& k) { return HashCombine(HashCombine(::GetTypeHash(k.cx), ::GetTypeHash(k.cy)), ::GetTypeHash(k.material)); }
	};
	struct FShellBoxKey {
		int32 cx = 0, cy = 0;
		FBoxMaterialKey box;
		bool operator==(const FShellBoxKey& o) const { return cx == o.cx && cy == o.cy && box == o.box; }
		friend uint32 GetTypeHash(const FShellBoxKey& k) { return HashCombine(HashCombine(::GetTypeHash(k.cx), ::GetTypeHash(k.cy)), GetTypeHash(k.box)); }
	};
	struct FShellPropKey {
		int32 cx = 0, cy = 0;
		FString meshPath;
		bool operator==(const FShellPropKey& o) const { return cx == o.cx && cy == o.cy && meshPath == o.meshPath; }
		friend uint32 GetTypeHash(const FShellPropKey& k) { return HashCombine(HashCombine(::GetTypeHash(k.cx), ::GetTypeHash(k.cy)), GetTypeHash(k.meshPath)); }
	};
	struct FShellWindow { // 排进外壳的一扇窗
		int32 instance = 0;            // 池里的实例下标
		const Room* room = nullptr;    // 走廊的窗为空
		TWeakObjectPtr<AActor> owner;  // 建筑Element
		Building* building = nullptr;
		int32 index = -1;              // 这栋楼的第几扇窗
		FTransform transform;
	};
	struct FShellPool {
		UInstancedStaticMeshComponent* ism = nullptr;
		TArray<FTransform> pending;
		TArray<float> pendingCustomData; // 每实例floats个
		int32 floats = FShellFrame::kFloats; // 整件模型多两个：房间灯亮度、房间的随机数(窗玻璃材质M_WindowGlass读)
		TArray<FShellWindow> windows; // 提交后登记给房间灯光组件(有房间的)和窗户组件
		bool casting = false;
		FVector2D cellMin, cellMax; // 这个单元的范围(地图单位)，按距离开阴影用
	};
	// 每栋楼(collisionOwner)排进来的外壳实例，提交时合成三组组合碰撞体：墙/楼板(BlockAll)，露天摆件、窗(家具的碰撞响应)。
	// 窗单独一组、每个形状带窗的编号：打碎时按编号把那扇窗的形状删掉。
	struct FShellCollisionQueue {
		TArray<FTransform> cubes;   // 外壳Cube网格的实例
		TArray<FTransform> boxes;   // 外壳Box网格的实例
		TArray<TPair<FString, FTransform>> props; // 露天摆件：网格路径+实例
		TArray<TTuple<FString, FTransform, int32>> windows; // 窗：网格路径+实例+第几扇
	};
	// BuildShellCollision建好后：(建筑Element, 第几扇窗) -> 它的形状在哪个组合体里。只在FlushShellInstances期间有内容。
	TMap<TPair<const AActor*, int32>, UCompoundCollisionComponent*> shellWindowBodies;
	TMap<TWeakObjectPtr<AActor>, FShellCollisionQueue> shellCollisionQueues;
	void BuildShellCollision(UStaticMesh* boxMesh);
	int32 ShellCellOf(float mapCoord) const;
	void ShellCellRange(int32 cx, int32 cy, FVector2D& outMin, FVector2D& outMax) const;
	UInstancedStaticMeshComponent* CreateShellISM(UStaticMesh* mesh, int32 customFloats);
	void FlushShellInstances();
	void UpdateShellShadows();
	TMap<FShellCubeKey, FShellPool> shellCubePools;
	TMap<FShellBoxKey, FShellPool> shellBoxPools;
	TMap<FShellPropKey, FShellPool> shellPropPools;
	int32 expectedShellBuildings = 0;
	int32 builtShellBuildings = 0;
	bool bShellFlushed = false;
	float shellShadowTimer = 0.f;

	// 室内家具投不投影(只有近处LOD里的；露天房间的家具跟外壳一样按shellShadowDistance投影)。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	bool indoorFurnitureShadow = true;

	// 外壳ISM按这个边长(地图单位)分单元；<=0=全城一个单元(组件最少，但阴影没法按距离开关：要么全城投射要么都不投射，此时投射)。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float shellCellSize = 64.f;

	// 外壳ISM投射阴影的距离(地图单位，1单位=10米)：玩家水平距离到单元矩形不超过它才投射阴影。与近处LOD阈值无关。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float shellShadowDistance = 64.f;

	// 外壳ISM的整组件最大绘制距离(地图单位，1单位=10米)，走引擎SetCullDistance，<=0不剔除(默认关)。
	// 要求外壳网格(Cube/Box)关掉Nanite，但实测关Nanite后整体性能比开Nanite画全图更差，所以默认不用。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float shellCullDistance = 0.f;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> defaultWallMaterial; // 没指定材质的墙：White(/Game/Asset/Core/Building/Material/White)

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> defaultFloorMaterial; // 近处地板默认白色

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> defaultCeilingMaterial; // 近处天花板默认白色

	UPROPERTY()
	TObjectPtr<UMaterialInterface> whiteMaterial; // defaultWallMaterial的底

	TArray<UMaterialInstanceDynamic*> surfaceMaterialCache; // 下标=材质编号，强引用在materialCache里
	TBitArray<> surfaceMaterialTried; // 查过的编号(加载失败的也记下，不反复LoadObject)

	UPROPERTY()
	TObjectPtr<UStaticMesh> defaultStairMesh; // 默认楼梯网格(/Game/Asset/Core/Building/Mesh/SM_Stair_Return_Residence_22，GetDefaultStairMesh第一次用到时加载)

	UPROPERTY()
	TObjectPtr<UStaticMesh> defaultRampMesh; // 默认坡道网格(/Game/Asset/Core/Building/Mesh/SM_Ramp_Concrete)

	UPROPERTY()
	TObjectPtr<UStaticMesh> cubeMesh; // 单位立方体网格(/Game/Asset/Core/Common/Mesh/Cube.Cube)，SpawnCube用

	UPROPERTY()
	TObjectPtr<UStaticMesh> defaultCabinMesh; // 默认电梯轿厢网格(/Game/Asset/Core/Building/Mesh/SM_Cabin_Residence)

	UPROPERTY()
	TMap<FString, TObjectPtr<UMaterialInstanceDynamic>> materialCache; // 按软路径缓存MID(墙/地/顶/空隙填充材质共用一份缓存)

	// 固定基础材质(编辑器可覆盖)，AGENTS.md §4的ConstructorHelpers模式。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	TObjectPtr<UMaterialInterface> buildingBaseMaterial;

	// LOD切换距离(地图单位，1地图单位=1000 UE单位=10米；都按到楼体边界的距离)，两个阈值不同形成迟滞区间，见
	// GetLodNearEnterDistance/GetLodFarExitDistance注释。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float lodNearEnterDistance = 8.f;

	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float lodFarExitDistance = 16.f;

	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float furnitureCollisionEnterDistance = 4.f;
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float furnitureCollisionExitDistance = 8.f;

	// 近处LOD操作的每帧时间预算(毫秒)和条数上限，见TryConsumeLodOpBudget()。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float lodOpBudgetMs = 2.f;
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float lodOpBudgetFrozenMs = 8.f;
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	int32 maxLodOpsPerTick = 16;

	uint64 lodBudgetFrame = 0;
	double lodBudgetStartSeconds = 0.0;
	int32 lodBudgetOps = 0;

	// 每帧最多建几栋楼的外壳(开局一次性建完全城，见TryConsumeShellBudget)。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	int32 maxShellOpsPerTick = 8;
	int32 frameShellBudgetRemaining = 0;

	// 见RequestFreezeUntilLodSettled/NotifyLodTransitionStarted/Finished注释。
	int32 pendingLodTransitionCount = 0;
	bool bFrozenForLod = false;
	// 生成完成之后经过的帧数：生成完的那一帧，各ABuildingElement的Tick可能排在本组件TickComponent之后才把
	// 近处LOD排进队列，立刻判定"没有待处理的转场"会提前解冻/误报稳定，所以多等几帧。
	int32 postGenerationFrames = 0;
	static constexpr int32 kPostGenerationGateFrames = 2;
	// game_start广播完(IsGameStarted)之后经过的帧数，理由同上：近处LOD从那时起才开始排队。
	int32 postGameStartFrames = 0;
	// 生成完成后一次性把所有建筑用到的楼梯/坡道/墙网格同步加载并等编译完成：否则运行中第一次用到某个网格时在游戏线程
	// 同步加载+等待静态网格编译，造成数百毫秒的卡顿(测试管线perf套件抓到过)。
	void PrewarmMeshes();
	bool bMeshesPrewarmed = false;

	// 电梯轿厢匀速巡航速度(UE单位/秒，默认600≈6m/s)。缓入/缓出速度曲线是cruiseSpeed*smoothstep(u)，
	// 加速度正比于cruiseSpeed/cabinEaseSeconds。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float cabinCruiseSpeed = 600.f;

	// 电梯轿厢两端缓入/缓出各自的时长(秒)，超过半程时间会被夹到半程(没有匀速段，不会算出负时间)。
	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float cabinEaseSeconds = 1.5f;
};
