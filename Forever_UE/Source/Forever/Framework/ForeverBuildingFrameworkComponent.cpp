#include "Framework/ForeverBuildingFrameworkComponent.h"

#include "Framework/CoreGuard.h"

#include "Element/AnimatedDecoration.h"
#include "Element/BuildingElement.h"
#include "Element/FurnitureCollision.h"
#include "Framework/ForeverFrameworkActor.h"

#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#endif
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"

#include "map/map.h"
#include "map/building.h"

using namespace std;

UForeverBuildingFrameworkComponent::UForeverBuildingFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> buildingFinder(
		TEXT("/Game/Asset/Common/Material/PureColor.PureColor"));
	if (buildingFinder.Succeeded()) {
		buildingBaseMaterial = buildingFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> whiteFinder(
		TEXT("/Game/Asset/Building/Material/White.White"));
	if (whiteFinder.Succeeded()) {
		whiteMaterial = whiteFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> cubeFinder(
		TEXT("/Game/Asset/Common/Mesh/Cube.Cube"));
	if (cubeFinder.Succeeded()) {
		cubeMesh = cubeFinder.Object;
	}

	// 默认楼梯/坡道/轿厢不在构造函数里加载(见GetDefaultStairMesh)。窗户不加载网格：它只是墙上的一个几何缺口(见ABuildingElement::BuildWallsForElement)。
}

// mod没指定时的默认楼梯/坡道/轿厢(Tools/Internal/Props/fam_parts.py 生成；Basic的建筑用building_style::ApplyParts按种类和层高选)。
// 第一次用到时才加载，不用ConstructorHelpers：构造函数里加载会让编辑器一启动就把这几个网格钉成常驻对象，
// Tools/Internal/Props重新导入时删不掉旧网格。/Game/Asset整个目录都会烘焙。坡道顶面正好在100(整体抬到地板面摆放，见ABuildingElement::BuildFloorSection)。
UStaticMesh* UForeverBuildingFrameworkComponent::GetDefaultStairMesh() {
	if (!defaultStairMesh) defaultStairMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Building/Mesh/SM_Stair_Return_Residence_22.SM_Stair_Return_Residence_22"));
	return defaultStairMesh;
}

UStaticMesh* UForeverBuildingFrameworkComponent::GetDefaultRampMesh() {
	if (!defaultRampMesh) defaultRampMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Building/Mesh/SM_Ramp_Concrete.SM_Ramp_Concrete"));
	return defaultRampMesh;
}

UStaticMesh* UForeverBuildingFrameworkComponent::GetDefaultCabinMesh() {
	if (!defaultCabinMesh) defaultCabinMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/Building/Mesh/SM_Cabin_Residence.SM_Cabin_Residence"));
	return defaultCabinMesh;
}

void UForeverBuildingFrameworkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	map = nullptr;
	Super::EndPlay(EndPlayReason);
}

void UForeverBuildingFrameworkComponent::GenerateBuildings(Map* inMap) {
	map = inMap;
	if (!map) return;
	if (!GetOwner()) return;

	if (buildingBaseMaterial) {
		defaultWallMaterial = UMaterialInstanceDynamic::Create(whiteMaterial ? whiteMaterial.Get() : buildingBaseMaterial.Get(), this);
		defaultFloorMaterial = UMaterialInstanceDynamic::Create(buildingBaseMaterial, this);
		defaultCeilingMaterial = UMaterialInstanceDynamic::Create(buildingBaseMaterial, this);
		// 墙/地/顶默认都是白色：只有没打标签、或标签没登记材质的面才会用到(比如外部mod自带的布局)。
	}

	// 独立建筑和园区内部建筑一视同仁，都在这里统一创建Element；LOD/电梯轿厢全部由Element自己管理。
	for (auto& [name, building] : map->GetBuildings()) {
		if (!building) continue;
		// 0层且没有自定义模型的建筑(只有植被的)不生成Element；0层但有自定义
		// 模型的(整栋楼是一个成品模型的建筑)要生成——模型靠Element的近处LOD加载，Element自己会跳过远处方块
		// 和进出触发盒，见BuildingElement.md"自定义模型"一节。
		if (building->GetBasementCount() + building->GetLayerCount() == 0 && building->GetDecorations().empty()) continue;

		ABuildingElement* element = GetWorld()->SpawnActor<ABuildingElement>();
		if (!element) continue;
		element->Init(building, this);
		// 有楼层的建筑会建外壳，Element建完调NotifyShellBuilt；全部到齐后一次性提交合并的ISM。
		if (building->GetBasementCount() + building->GetLayerCount() > 0) RegisterShellBuilding();
	}
}

UMaterialInstanceDynamic* UForeverBuildingFrameworkComponent::ResolveMaterial(const string& softPath,
	UMaterialInstanceDynamic* fallback) {
	if (softPath.empty()) return fallback;

	FString key = UTF8_TO_TCHAR(softPath.c_str());
	if (auto* found = materialCache.Find(key)) {
		return *found;
	}

	UMaterialInterface* base = LoadObject<UMaterialInterface>(nullptr, *key);
	if (!base) return fallback;

	UMaterialInstanceDynamic* mid = UMaterialInstanceDynamic::Create(base, this);
	materialCache.Add(key, mid);
	return mid;
}

UMaterialInstanceDynamic* UForeverBuildingFrameworkComponent::ResolveSurface(uint16 id, UMaterialInstanceDynamic* fallback) {
	if (id == 0) return fallback;
	if (id >= surfaceMaterialCache.Num()) {
		surfaceMaterialCache.SetNumZeroed(id + 1);
		surfaceMaterialTried.SetNum(id + 1, false);
	}
	if (!surfaceMaterialTried[id]) {
		surfaceMaterialTried[id] = true;
		surfaceMaterialCache[id] = ResolveMaterial(SurfaceNames::Get(id), nullptr);
		if (!surfaceMaterialCache[id]) {
			UE_LOG(LogTemp, Warning, TEXT("Building shell: failed to load material %s"), UTF8_TO_TCHAR(SurfaceNames::Get(id).c_str()));
		}
	}
	return surfaceMaterialCache[id] ? surfaceMaterialCache[id] : fallback;
}

UStaticMesh* UForeverBuildingFrameworkComponent::ResolveMesh(const string& softPath, UStaticMesh* fallback) {
	if (softPath.empty()) return fallback;

	FString key = UTF8_TO_TCHAR(softPath.c_str());
	if (auto* found = meshCache.Find(key)) {
		return *found;
	}

	UStaticMesh* mesh = LoadObject<UStaticMesh>(nullptr, *key);
	if (!mesh) return fallback;

	meshCache.Add(key, mesh);
	return mesh;
}

void UForeverBuildingFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CORE_GUARD_BEGIN("UForeverBuildingFrameworkComponent::TickComponent")

	// 每帧重置一次全地图共享的LOD操作预算，供所有ABuildingElement在自己的Tick里申请
	// (TryConsumeLodOpBudget)——具体队列/执行现在都在Element自己身上，这里只保留节流总闸。
	frameOpBudgetRemaining = maxLodOpsPerTick;
	frameShellBudgetRemaining = maxShellOpsPerTick;

	// 外壳阴影：每0.25秒按玩家位置刷一次(只有离玩家近的单元投射阴影)。
	shellShadowTimer += DeltaTime;
	if (bShellFlushed && shellShadowTimer >= 0.25f) {
		shellShadowTimer = 0.f;
		UpdateShellShadows();
	}

	// 世界因为RequestFreezeUntilLodSettled被冻结、且所有building都已经排空LOD切换队列——
	// 恢复正常时间倍率。这个检查本身不受时间倍率影响（TickComponent仍然按正常帧率被调用，
	// 只是DeltaTime被缩放），所以冻结期间也能正常侦测到"排空"这一刻。
	if (IsWorldGenerationDone()) {
		if (!bMeshesPrewarmed) PrewarmMeshes();
		postGenerationFrames++;
	}
	const bool bGameStarted = IsGameStarted();
	if (bGameStarted) postGameStartFrames++;
	// 开局剧情之后近处LOD才开始排队：game_start后同样多等几帧，免得剧情占有市民的冻结被提前解开。
	if (bFrozenForLod && postGenerationFrames > kPostGenerationGateFrames
		&& (!bGameStarted || postGameStartFrames > kPostGenerationGateFrames) && pendingLodTransitionCount <= 0) {
		bFrozenForLod = false;
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	}
	CORE_GUARD_END
}

void UForeverBuildingFrameworkComponent::PrewarmMeshes() {
	bMeshesPrewarmed = true;
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	TSet<FString> paths = { TEXT("/Game/Asset/Building/Mesh/Box.Box") };
	if (frameworkActor && frameworkActor->GetMap()) {
		for (const auto& [name, building] : frameworkActor->GetMap()->GetBuildings()) {
			if (!building) continue;
			for (const auto& [level, spec] : building->GetFloorSpecs()) {
				if (!spec.assets.stairMeshPath.empty()) paths.Add(UTF8_TO_TCHAR(spec.assets.stairMeshPath.c_str()));
				if (!spec.assets.rampMeshPath.empty()) paths.Add(UTF8_TO_TCHAR(spec.assets.rampMeshPath.c_str()));
			}
			for (const ElevatorSpec& elevator : building->GetElevators()) {
				if (!elevator.cabinMeshPath.empty()) paths.Add(UTF8_TO_TCHAR(elevator.cabinMeshPath.c_str()));
			}
		}
	}
	TArray<UStaticMesh*> loaded;
	for (const FString& path : paths) {
		if (UStaticMesh* mesh = ResolveMesh(string(TCHAR_TO_UTF8(*path)), nullptr)) loaded.Add(mesh);
	}
#if WITH_EDITOR
	// 静态网格异步编译只在编辑器里有；打包后的网格是烘焙好的，加载完就能用。
	if (loaded.Num() > 0) FStaticMeshCompilingManager::Get().FinishCompilation(loaded);
#endif
}

void UForeverBuildingFrameworkComponent::WarmUpDecorations() {
	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	if (!frameworkActor || !frameworkActor->GetMap()) return;
	const double startSeconds = FPlatformTime::Seconds();

	// 全城所有建筑用到的自定义模型，按路径去重(同一种建筑通常用同一个模型)。带动画的(骨骼网格)单独预加载并持有。
	TSet<FString> paths;
	TSet<FString> animatedKeys;
	for (const auto& [name, building] : frameworkActor->GetMap()->GetBuildings()) {
		if (!building) continue;
		for (const DecorationInstance& decoration : building->GetDecorations()) {
			if (decoration.meshPath.empty()) continue;
			if (!decoration.animationPath.empty()) {
				FString key = UTF8_TO_TCHAR((decoration.meshPath + "|" + decoration.animationPath).c_str());
				if (!animatedKeys.Contains(key)) {
					animatedKeys.Add(key);
					AnimatedDecoration::WarmUp(decoration, animatedDecorationAssets);
				}
				continue;
			}
			paths.Add(UTF8_TO_TCHAR(decoration.meshPath.c_str()));
		}
	}
	TArray<UStaticMesh*> loaded;
	for (const FString& path : paths) {
		if (UStaticMesh* mesh = ResolveMesh(string(TCHAR_TO_UTF8(*path)), nullptr)) loaded.Add(mesh);
		else UE_LOG(LogTemp, Warning, TEXT("UForeverBuildingFrameworkComponent::WarmUpDecorations: failed to load mesh %s"), *path);
	}
#if WITH_EDITOR
	// 编辑器里网格是异步编译的，第一次用到时才等它编完；打包后的网格是烘焙好的，加载完就能用。
	if (loaded.Num() > 0) FStaticMeshCompilingManager::Get().FinishCompilation(loaded);
#endif
	// 每种网格临时注册一个组件再销毁：物理体(模型自带的碰撞)等第一次注册才有的开销也摊到加载界面。
	// 放在地图中心很高的地方，同一帧销毁，不会被看到。
	for (UStaticMesh* mesh : loaded) {
		UStaticMeshComponent* comp = NewObject<UStaticMeshComponent>(frameworkActor, NAME_None, RF_Transient);
		comp->SetStaticMesh(mesh);
		comp->SetMobility(EComponentMobility::Static);
		comp->SetGenerateOverlapEvents(false);
		comp->SetWorldLocation(FVector(0.f, 0.f, 500000.f));
		comp->RegisterComponent();
		comp->DestroyComponent();
	}
	UE_LOG(LogTemp, Log, TEXT("UForeverBuildingFrameworkComponent: warmed %d building decoration meshes in %.2fs."),
		loaded.Num(), FPlatformTime::Seconds() - startSeconds);
}

bool UForeverBuildingFrameworkComponent::IsWorldGenerationDone() const {
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	return frameworkActor == nullptr || frameworkActor->IsWorldGenerated();
}

bool UForeverBuildingFrameworkComponent::IsGameStarted() const {
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	return frameworkActor == nullptr || frameworkActor->IsInitialGenerationDone();
}

void UForeverBuildingFrameworkComponent::RequestFreezeUntilLodSettled() {
	bFrozenForLod = true;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 0.f);
}

void UForeverBuildingFrameworkComponent::NotifyLodTransitionStarted() {
	pendingLodTransitionCount++;
}

void UForeverBuildingFrameworkComponent::NotifyLodTransitionFinished() {
	pendingLodTransitionCount = FMath::Max(0, pendingLodTransitionCount - 1);
}

int32 UForeverBuildingFrameworkComponent::ShellCellOf(float mapCoord) const {
	return shellCellSize > 0.f ? FMath::FloorToInt(mapCoord / shellCellSize) : 0;
}

void UForeverBuildingFrameworkComponent::ShellCellRange(int32 cx, int32 cy, FVector2D& outMin, FVector2D& outMax) const {
	if (shellCellSize <= 0.f) {
		outMin = FVector2D(-1e9, -1e9);
		outMax = FVector2D(1e9, 1e9);
		return;
	}
	outMin = FVector2D(cx * shellCellSize, cy * shellCellSize);
	outMax = outMin + FVector2D(shellCellSize, shellCellSize);
}

UInstancedStaticMeshComponent* UForeverBuildingFrameworkComponent::CreateShellISM(UStaticMesh* mesh) {
	AActor* owner = GetOwner();
	if (!owner || !mesh) return nullptr;
	UInstancedStaticMeshComponent* ism = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	ism->SetupAttachment(owner->GetRootComponent());
	// 常驻：开局提交一次实例，之后不再增删。
	ism->SetMobility(EComponentMobility::Static);
	ism->SetCollisionProfileName(TEXT("BlockAll"));
	ism->SetGenerateOverlapEvents(false);
	// 每实例自定义数据见FShellFrame，材质里用PerInstanceCustomData读。
	ism->NumCustomDataFloats = FShellFrame::kFloats;
	ism->SetCastShadow(false); // 提交后由UpdateShellShadows按距离开
	return ism;
}

void UForeverBuildingFrameworkComponent::QueueShellCube(const FVector2D& cellPos, const FTransform& transform,
	const FShellFrame& frame, UMaterialInterface* material) {
	FShellCubeKey key;
	key.cx = ShellCellOf(cellPos.X);
	key.cy = ShellCellOf(cellPos.Y);
	key.material = material;
	FShellPool& pool = shellCubePools.FindOrAdd(key);
	if (pool.pending.IsEmpty() && !pool.ism) ShellCellRange(key.cx, key.cy, pool.cellMin, pool.cellMax);
	pool.pending.Add(transform);
	frame.Append(pool.pendingCustomData);
}

void UForeverBuildingFrameworkComponent::QueueShellBox(const FVector2D& cellPos, const FTransform& transform,
	const FShellFrame& frame, const FBoxMaterialKey& source) {
	// 同样的六种材质、只是朝向不同的盒子(东墙和西墙)转90°的整数倍就是同一组：取四个转法里排最前的那个当组名，
	// 实例跟着转、长宽对调。贴图按世界坐标和建筑朝向铺，转网格不影响花纹。
	static constexpr int32 kTurned[4][4] = { { 0, 1, 2, 3 }, { 2, 3, 1, 0 }, { 1, 0, 3, 2 }, { 3, 2, 0, 1 } }; // [转了几个90°][槽位 西东北南] -> 朝向
	FBoxMaterialKey box = source;
	int32 turn = 0;
	for (int32 k = 1; k < 4; k++) {
		FBoxMaterialKey candidate = source;
		for (int32 slot = 0; slot < 4; slot++) candidate.slots[slot] = source.slots[kTurned[k][slot]];
		if (candidate < box) {
			box = candidate;
			turn = k;
		}
	}
	FTransform turned = transform;
	if (turn != 0) {
		turned.SetRotation(transform.GetRotation() * FQuat(FVector::UpVector, HALF_PI * turn));
		if (turn & 1) {
			const FVector scale = transform.GetScale3D();
			turned.SetScale3D(FVector(scale.Y, scale.X, scale.Z));
		}
	}
	FShellBoxKey key;
	key.cx = ShellCellOf(cellPos.X);
	key.cy = ShellCellOf(cellPos.Y);
	key.box = box;
	FShellPool& pool = shellBoxPools.FindOrAdd(key);
	if (pool.pending.IsEmpty() && !pool.ism) ShellCellRange(key.cx, key.cy, pool.cellMin, pool.cellMax);
	pool.pending.Add(turned);
	frame.Append(pool.pendingCustomData);
}

void UForeverBuildingFrameworkComponent::QueueShellProp(const FVector2D& cellPos, const FTransform& transform, const FString& meshPath) {
	FShellPropKey key;
	key.cx = ShellCellOf(cellPos.X);
	key.cy = ShellCellOf(cellPos.Y);
	key.meshPath = meshPath;
	FShellPool& pool = shellPropPools.FindOrAdd(key);
	if (pool.pending.IsEmpty() && !pool.ism) ShellCellRange(key.cx, key.cy, pool.cellMin, pool.cellMax);
	pool.pending.Add(transform);
	FShellFrame().Append(pool.pendingCustomData);
}

void UForeverBuildingFrameworkComponent::NotifyShellBuilt() {
	builtShellBuildings++;
	if (!bShellFlushed && builtShellBuildings >= expectedShellBuildings) FlushShellInstances();
}

void UForeverBuildingFrameworkComponent::FlushShellInstances() {
	bShellFlushed = true;
	AActor* owner = GetOwner();
	if (!owner) return;
	const double startTime = FPlatformTime::Seconds();
	int32 poolCount = 0;
	int64 instanceCount = 0;

	auto commit = [&](FShellPool& pool, UStaticMesh* mesh, auto&& applyMaterials) {
		if (pool.pending.IsEmpty()) return;
		UInstancedStaticMeshComponent* ism = CreateShellISM(mesh);
		if (!ism) { pool.pending.Empty(); pool.pendingCustomData.Empty(); return; }
		applyMaterials(ism);
		// 整组件距离剔除(引擎在渲染时判断，不重建代理)：视点离该单元包围球超过这个距离就不画，含阴影；碰撞不受影响。
		if (shellCullDistance > 0.f) ism->SetCullDistance(shellCullDistance * 1000.f);
		ism->RegisterComponent();
		owner->AddInstanceComponent(ism);
		ism->AddInstances(pool.pending, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		// 整批写自定义数据(逐实例SetCustomDataValue在几十万实例上太慢)；AddInstances已把数组扩成Num*2个0。
		if (ism->PerInstanceSMCustomData.Num() == pool.pendingCustomData.Num()) {
			ism->PerInstanceSMCustomData = MoveTemp(pool.pendingCustomData);
		}
		ism->MarkRenderStateDirty();
		pool.ism = ism;
		poolCount++;
		instanceCount += pool.pending.Num();
		pool.pending.Empty();
		pool.pendingCustomData.Empty();
	};

	for (auto& [key, pool] : shellCubePools) {
		commit(pool, cubeMesh, [&](UInstancedStaticMeshComponent* ism) { if (key.material) ism->SetMaterial(0, key.material); });
	}
	UStaticMesh* boxMesh = shellBoxPools.IsEmpty() ? nullptr : ResolveMesh("/Game/Asset/Building/Mesh/Box.Box", nullptr);
	for (auto& [key, pool] : shellBoxPools) {
		commit(pool, boxMesh, [&](UInstancedStaticMeshComponent* ism) {
			for (int32 i = 0; i < 6; i++) if (key.box.slots[i]) ism->SetMaterial(i, key.box.slots[i]);
			});
	}
	for (auto& [key, pool] : shellPropPools) {
		UStaticMesh* mesh = ResolveMesh(TCHAR_TO_UTF8(*key.meshPath), nullptr);
		if (!mesh) {
			UE_LOG(LogTemp, Warning, TEXT("Building shell: failed to load open-air furniture mesh %s"), *key.meshPath);
			pool.pending.Empty();
			pool.pendingCustomData.Empty();
			continue;
		}
		commit(pool, mesh, [&](UInstancedStaticMeshComponent* ism) { FurnitureCollision::Apply(ism); });
	}
	if (shellCullDistance > 0.f && cubeMesh && cubeMesh->GetRenderData() && cubeMesh->GetRenderData()->HasValidNaniteData()) {
		UE_LOG(LogTemp, Warning, TEXT("Building shell: Cube mesh still has Nanite enabled, shellCullDistance will not take effect."));
	}
	UE_LOG(LogTemp, Log, TEXT("Building shell merged (cell size %.0f): %d ISM components (%d cube pools, %d box pools, %d open-air furniture pools), %lld instances, %.0f ms"),
		shellCellSize, poolCount, shellCubePools.Num(), shellBoxPools.Num(), shellPropPools.Num(), instanceCount, (FPlatformTime::Seconds() - startTime) * 1000.0);
	UpdateShellShadows();
}

void UForeverBuildingFrameworkComponent::UpdateShellShadows() {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn) return;
	const FVector location = pawn->GetActorLocation() / 1000.f; // UE单位->地图单位
	const FVector2D player(location.X, location.Y);
	// 玩家到单元矩形的水平距离不超过shellShadowDistance就投射阴影。
	const float radius = shellShadowDistance;
	auto update = [&](FShellPool& pool) {
		if (!pool.ism) return;
		const float dx = FMath::Max(FMath::Max(pool.cellMin.X - player.X, 0.0), player.X - pool.cellMax.X);
		const float dy = FMath::Max(FMath::Max(pool.cellMin.Y - player.Y, 0.0), player.Y - pool.cellMax.Y);
		const float distSq = dx * dx + dy * dy;
		const bool want = shellCellSize <= 0.f || distSq <= radius * radius;
		if (want != pool.casting) {
			pool.casting = want;
			pool.ism->SetCastShadow(want);
		}

	};
	for (auto& [key, pool] : shellCubePools) update(pool);
	for (auto& [key, pool] : shellBoxPools) update(pool);
	for (auto& [key, pool] : shellPropPools) update(pool);
}
