#include "Framework/ForeverVegetationFrameworkComponent.h"
#include "map/geometry.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

#include "Framework/ForeverPropFrameworkComponent.h"
#include "Mod/ModAssetSubsystem.h"

#include "map/map.h"

#define VEGETATION_WORLD_SCALE MapGeometry::kMapUnitCm
#define VEGETATION_WIND_COLLECTION_PATH "/Game/Asset/Core/Vegetation/Material/MPC_Wind.MPC_Wind"

using namespace std;

UForeverVegetationFrameworkComponent::UForeverVegetationFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

void UForeverVegetationFrameworkComponent::GenerateVegetation(Map* inMap) {
	map = inMap;
	if (!map) return;

	const Vegetation& vegetation = map->GetVegetation();
	const auto& treeAssets = vegetation.GetTreeAssets();
	const auto& trees = vegetation.GetTrees();

	// 第一步：所有资产一次性加载(失败的打Warning，那种树全部跳过)。
	TArray<FModAsset> assets;
	for (const TreeAsset& asset : treeAssets) assets.Add(UModAssetSubsystem::Load(this, asset.assetPath, asset.animPath, TEXT("树")));

	// 第二步：按组件分组(树按格子)，每个组件只调一次AddInstances(批量添加比逐个AddInstance快得多，而且只触发一次渲染数据更新)。
	TMap<int32, TArray<FTransform>> transforms;
	TMap<int32, TArray<int32>> treeIds;
	for (const TreeInstance& tree : trees) {
		nextTreeId = FMath::Max(nextTreeId, tree.id + 1);
		if (!assets.IsValidIndex(tree.assetIndex) || !assets[tree.assetIndex].IsValid()) continue;
		const FTransform treeTransform = MakeTreeTransform(tree.x, tree.y, tree.yaw, tree.scale);
		if (!assets[tree.assetIndex].IsStaticMesh()) {
			AddPropTree(tree.id, assets[tree.assetIndex], treeTransform);
			continue;
		}
		const int32 componentIndex = GetOrCreateComponent(assets[tree.assetIndex].staticMesh, treeTransform.GetLocation());
		if (componentIndex == INDEX_NONE) continue;
		transforms.FindOrAdd(componentIndex).Add(treeTransform);
		treeIds.FindOrAdd(componentIndex).Add(tree.id);
	}

	int32 total = 0, treeComponents = 0;
	for (auto& [componentIndex, list] : transforms) {
		UInstancedStaticMeshComponent* ism = meshComponents[componentIndex];
		TArray<int32> indices = ism->AddInstances(list, true, true, false);
		const TArray<int32>& ids = treeIds[componentIndex];
		for (int32 k = 0; k < indices.Num() && k < ids.Num(); k++) {
			RegisterInstance(ids[k], componentIndex, indices[k]);
			ism->SetCustomDataValue(indices[k], 0, static_cast<float>(list[k].GetLocation().Z), false);
		}
		ism->MarkRenderStateDirty(); // 自定义数据逐个写入时没有各自刷新渲染状态，这里统一刷新一次
		total += indices.Num();
	}

	// 树资产自带阴影 LOD：LOD0 高模只负责画面，LOD1 中模(WPO)负责近处阴影，LOD2 粗模(无 WPO)负责远处阴影。
	{
		AActor* owner = GetOwner();
		TMap<UStaticMesh*, TArray<FTransform>> byMesh;
		TMap<UStaticMesh*, TArray<int32>> componentsByMesh;
		for (auto& [componentIndex, list] : transforms) {
			if (!componentInfos[componentIndex].bTree) continue;
			UStaticMesh* mesh = meshComponents[componentIndex]->GetStaticMesh();
			if (!mesh) continue;
			byMesh.FindOrAdd(mesh).Append(list);
			componentsByMesh.FindOrAdd(mesh).Add(componentIndex);
		}
		auto makeProxy = [&](UStaticMesh* proxyMesh, const TArray<FTransform>& list) {
			UInstancedStaticMeshComponent* proxy = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
			proxy->SetStaticMesh(proxyMesh);
			proxy->SetMobility(EComponentMobility::Static);
			proxy->SetForceDisableNanite(true);
			proxy->SetRemoveSwap();
			proxy->SetGenerateOverlapEvents(false);
			proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			proxy->SetCanEverAffectNavigation(false);
			proxy->bAffectDistanceFieldLighting = false;
			proxy->SetAffectDynamicIndirectLighting(false);
			proxy->NumCustomDataFloats = 1;
			proxy->SetWorldPositionOffsetDisableDistance(treeWpoDisableDistance);
			proxy->SetupAttachment(owner->GetRootComponent());
			proxy->RegisterComponent();
			owner->AddInstanceComponent(proxy);
			TArray<int32> indices = proxy->AddInstances(list, true, true, false);
			for (int32 k = 0; k < indices.Num() && k < list.Num(); k++) {
				proxy->SetCustomDataValue(indices[k], 0, static_cast<float>(list[k].GetLocation().Z), false);
			}
			proxy->SetRenderInMainPass(false);
			proxy->SetHiddenInGame(true);
			proxy->SetVisibility(false);
			proxy->SetCastHiddenShadow(true);
			proxy->SetCastShadow(false); // UpdateTreeShadows 第一次按相机位置决定哪一档投影
			proxy->MarkRenderStateDirty();
			return proxy;
		};
		int32 proxyMeshes = 0;
		for (auto& [mesh, list] : byMesh) {
			if (mesh->GetNumLODs() < 3) continue; // 没有 LOD1/LOD2 的树继续走原来的高模投影(兼容 mod 和老资产)
			proxyMeshes++;
			for (int32 ci : componentsByMesh[mesh]) {
				meshComponents[ci]->SetCastShadow(false);
				componentInfos[ci].bTree = false;
			}
			TMap<FIntPoint, TArray<FTransform>> byCell;
			const float cellSize = FMath::Max(1.f, treeShadowProxyCellSize);
			for (const FTransform& T : list) {
				byCell.FindOrAdd(FIntPoint(FMath::FloorToInt(T.GetLocation().X / cellSize), FMath::FloorToInt(T.GetLocation().Y / cellSize))).Add(T);
			}
			for (auto& [cell, cellList] : byCell) {
				shadowProxyComponents.Add(makeProxy(mesh, cellList));
				shadowProxyCells.Add(cell);
				shadowProxyState.Add(2);
			}
		}
		if (proxyMeshes > 0) {
			UE_LOG(LogTemp, Log, TEXT("UForeverVegetationFrameworkComponent: %d tree types with shadow proxies, %d shadow groups."),
				proxyMeshes, shadowProxyCells.Num());
		}
	}
	for (const FComponentInfo& info : componentInfos) if (info.bTree) treeComponents++;
	UE_LOG(LogTemp, Log, TEXT("UForeverVegetationFrameworkComponent: %d meshes, %d components (%d tree cells), %d trees."),
		assets.Num(), meshComponents.Num(), treeComponents, total);
}

int32 UForeverVegetationFrameworkComponent::AddTree(const FString& assetPath, const FString& animPath, float mapX, float mapY, float yaw, float scale) {
	const FModAsset asset = UModAssetSubsystem::Load(this, assetPath, animPath, TEXT("树"));
	if (!asset.IsValid()) return -1;
	const FTransform treeTransform = MakeTreeTransform(mapX, mapY, yaw, scale);
	if (!asset.IsStaticMesh()) {
		AddPropTree(nextTreeId, asset, treeTransform);
		return nextTreeId++;
	}
	const int32 componentIndex = GetOrCreateComponent(asset.staticMesh, treeTransform.GetLocation());
	if (componentIndex == INDEX_NONE) return -1;

	UInstancedStaticMeshComponent* ism = meshComponents[componentIndex];
	int32 instanceIndex = ism->AddInstance(treeTransform, true);
	if (instanceIndex == INDEX_NONE) return -1;
	ism->SetCustomDataValue(instanceIndex, 0, static_cast<float>(treeTransform.GetLocation().Z), true);
	int32 treeId = nextTreeId++;
	RegisterInstance(treeId, componentIndex, instanceIndex);
	return treeId;
}

void UForeverVegetationFrameworkComponent::AddPropTree(int32 treeId, const FModAsset& asset, const FTransform& transform) {
	AActor* owner = GetOwner();
	UForeverPropFrameworkComponent* props = owner ? owner->FindComponentByClass<UForeverPropFrameworkComponent>() : nullptr;
	if (props) propTrees.Add(treeId, props->AddProp(asset, transform, false));
}

bool UForeverVegetationFrameworkComponent::RemoveTree(int32 treeId) {
	int32 propId = 0;
	if (propTrees.RemoveAndCopyValue(treeId, propId)) {
		if (UForeverPropFrameworkComponent* props = GetOwner()->FindComponentByClass<UForeverPropFrameworkComponent>()) props->RemoveProp(propId);
		return true;
	}
	FTreeSlot slot;
	if (!treeSlots.RemoveAndCopyValue(treeId, slot)) return false;

	UInstancedStaticMeshComponent* ism = meshComponents[slot.meshIndex];
	TArray<int32>& ids = instanceTreeIds[slot.meshIndex];
	if (!ism->RemoveInstance(slot.instanceIndex)) return false;

	// SetRemoveSwap()之后删除是RemoveAtSwap：最后一个实例被挪到被删的位置，修正它的映射。
	int32 lastIndex = ids.Num() - 1;
	if (slot.instanceIndex != lastIndex) {
		int32 movedTreeId = ids[lastIndex];
		ids[slot.instanceIndex] = movedTreeId;
		if (FTreeSlot* moved = treeSlots.Find(movedTreeId)) moved->instanceIndex = slot.instanceIndex;
	}
	ids.RemoveAt(lastIndex);
	return true;
}

void UForeverVegetationFrameworkComponent::UpdateTreeShadows(float deltaTime) {
	treeShadowTimer -= deltaTime;
	if (treeShadowTimer > 0.f) return;
	treeShadowTimer = treeShadowUpdateInterval;

	UWorld* world = GetWorld();
	if (!world) return;
	// 用相机位置(坐飞机/火车时pawn可能是载具，相机才是真正看的地方)，取不到退回pawn。
	FVector view;
	if (APlayerCameraManager* camera = UGameplayStatics::GetPlayerCameraManager(world, 0)) view = camera->GetCameraLocation();
	else if (APawn* pawn = UGameplayStatics::GetPlayerPawn(world, 0)) view = pawn->GetActorLocation();
	else return;

	const float proxyCell = FMath::Max(1.f, treeShadowProxyCellSize);
	const double enterDistance = treeShadowProxyEnterDistance;
	const double exitDistance = FMath::Max(enterDistance, static_cast<double>(treeShadowProxyExitDistance));
	for (int32 i = 0; i < shadowProxyCells.Num(); i++) {
		UInstancedStaticMeshComponent* proxy = shadowProxyComponents[i];
		if (!proxy) continue;
		const double minX = shadowProxyCells[i].X * proxyCell, minY = shadowProxyCells[i].Y * proxyCell;
		const double dx = FMath::Max3(minX - view.X, 0.0, view.X - (minX + proxyCell));
		const double dy = FMath::Max3(minY - view.Y, 0.0, view.Y - (minY + proxyCell));
		const double dist = FMath::Sqrt(dx * dx + dy * dy);
		// 进 40m 用中模，已在用中模的保留到离开 60m，中间 20m 是回差带，不在边界来回切。
		const bool wantMedium = shadowProxyState[i] == 1 ? dist <= exitDistance : dist <= enterDistance;
		const uint8 state = wantMedium ? 1 : 0;
		if (shadowProxyState[i] != state) {
			shadowProxyState[i] = state;
			proxy->SetForcedLodModel(wantMedium ? 2 : 3);
			UMaterialInterface* plain = UMaterial::GetDefaultMaterial(MD_Surface);
			for (int32 m = 0; m < proxy->GetNumMaterials(); m++) {
				proxy->SetMaterial(m, wantMedium ? nullptr : plain);
			}
			proxy->SetCastShadow(true);
		}
	}

	const float cell = FMath::Max(1.f, treeCellSize);
	for (int32 i = 0; i < meshComponents.Num(); i++) {
		FComponentInfo& info = componentInfos[i];
		UInstancedStaticMeshComponent* ism = meshComponents[i];
		if (!info.bTree || !ism) continue;
		// 相机到格子矩形的水平距离。
		const double minX = info.cell.X * cell, minY = info.cell.Y * cell;
		const double dx = FMath::Max3(minX - view.X, 0.0, view.X - (minX + cell));
		const double dy = FMath::Max3(minY - view.Y, 0.0, view.Y - (minY + cell));
		const double dist = FMath::Sqrt(dx * dx + dy * dy);
		const bool want = info.bCasting ? dist <= treeShadowExitDistance : dist <= treeShadowDistance;
		if (want != info.bCasting) {
			info.bCasting = want;
			ism->SetCastShadow(want);
		}
	}
}

void UForeverVegetationFrameworkComponent::UpdateWind(float deltaTime) {
	if (windCollectionFailed) return;
	UWorld* world = GetWorld();
	if (!world) return;

	if (!windCollection) {
		windCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT(VEGETATION_WIND_COLLECTION_PATH));
		if (!windCollection) {
			UE_LOG(LogTemp, Warning, TEXT("UForeverVegetationFrameworkComponent: failed to load wind collection %s."), TEXT(VEGETATION_WIND_COLLECTION_PATH));
			windCollectionFailed = true; // 不重复尝试
			return;
		}
	}

	// 相位在这里累加而不是让材质用Time*速度：改风速时相位连续，树不会突然抽一下。
	// 折回周期是2000π而不是2π：材质里除了基频还叠了别的频率(M_Foliage的1.7倍、M_Tree的十来个)，在2π处折回时
	// 非整数倍的那些会跳一下(原来大约每4秒树抽一下)。倍数都只写到三位小数，乘1000是整数，在2000π处折回才连续。
	windPhase = FMath::Fmod(windPhase + deltaTime * windSpeed * windSpeedScale, 2000.f * PI);

	UMaterialParameterCollectionInstance* instance = world->GetParameterCollectionInstance(windCollection);
	if (!instance) return;
	FVector direction = windDirection;
	direction.Z = 0.0;
	direction = direction.GetSafeNormal();

	bool ok = instance->SetScalarParameterValue(TEXT("WindPhase"), windPhase);
	ok &= instance->SetScalarParameterValue(TEXT("WindStrength"), windStrength * windStrengthScale);
	ok &= instance->SetVectorParameterValue(TEXT("WindDirection"), FLinearColor(direction.X, direction.Y, 0.f, 0.f));
	if (!ok && !windParameterWarned) {
		windParameterWarned = true;
		UE_LOG(LogTemp, Warning, TEXT("UForeverVegetationFrameworkComponent: MPC_Wind lacks WindPhase/WindStrength/WindDirection."));
	}
}

int32 UForeverVegetationFrameworkComponent::GetOrCreateComponent(UStaticMesh* mesh, const FVector& location) {
	AActor* owner = GetOwner();
	if (!owner || !mesh) return INDEX_NONE;

	// 按网格本身的高度(包围盒，cm，不含实例缩放)分灌木和树(组件不认识具体mod，不看路径)。
	const float meshHeight = mesh->GetBounds().BoxExtent.Z * 2.f;
	const bool bTree = meshHeight >= shrubHeight;
	FIntPoint cell = FIntPoint::ZeroValue;
	const FString meshPath = mesh->GetPathName();
	FString key = meshPath;
	if (bTree) {
		const float size = FMath::Max(1.f, treeCellSize);
		cell = FIntPoint(FMath::FloorToInt(location.X / size), FMath::FloorToInt(location.Y / size));
		key += FString::Printf(TEXT("|%d,%d"), cell.X, cell.Y);
	}
	if (const int32* found = componentIndexByKey.Find(key)) return *found;

	UInstancedStaticMeshComponent* ism =
		NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	ism->SetMobility(EComponentMobility::Static);
	ism->SetRemoveSwap();
	// 静态场景不产生重叠事件(同Lamp/Green/Building的ISM)：否则载具/市民的触发盒扫过一个个实例时每帧都在开始/结束重叠。
	ism->SetGenerateOverlapEvents(false);
	ism->SetReceivesDecals(false); // 全部植被(树、灌木)都不接天气的积雪/湿贴花
	// 自定义数据0=树根的世界Z(cm)：材质里摇摆权重要用"顶点高度-树根高度"，Object Position在ISM上是整个组件包围盒的
	// 中心而不是每棵树的根，用它算会让高海拔处(比如贴合路面抬高的地形)的树根也跟着摇。
	ism->NumCustomDataFloats = 1;
	if (bTree) {
		// 树：远处一直看得到(不剔除，Nanite减面)，远处不晃；投影先关，由UpdateTreeShadows按格子距离开。
		ism->SetCullDistances(0, FMath::Max(0, treeCullDistance));
		ism->SetWorldPositionOffsetDisableDistance(treeWpoDisableDistance);
		ism->SetCastShadow(false);
	}
	else {
		// 灌木/小草：按网格高度缩短剔除距离、去掉碰撞和距离场，太矮的不投影(大片铺满时最省)。
		const int32 shrubCull = FMath::Min(cullDistanceEnd,
			FMath::Max(shrubCullDistanceMin, FMath::RoundToInt(meshHeight * shrubCullDistancePerHeight)));
		ism->SetCullDistances(cullDistanceStart, shrubCull);
		ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ism->SetCanEverAffectNavigation(false);
		ism->bAffectDistanceFieldLighting = false;
		ism->SetWorldPositionOffsetDisableDistance(shrubWpoDisableDistance);
		if (meshHeight < noShadowHeight) ism->SetCastShadow(false);
		UE_LOG(LogTemp, Log, TEXT("UForeverVegetationFrameworkComponent: small plant %s height %.0fcm, cull %d, shadow %d."),
			*meshPath, meshHeight, shrubCull, meshHeight < noShadowHeight ? 0 : 1);
	}
	ism->SetupAttachment(owner->GetRootComponent());
	ism->RegisterComponent();
	owner->AddInstanceComponent(ism);

	const int32 index = meshComponents.Add(ism);
	FComponentInfo info;
	info.bTree = bTree;
	info.cell = cell;
	info.bCasting = !bTree && meshHeight >= noShadowHeight;
	componentInfos.Add(info);
	instanceTreeIds.AddDefaulted();
	componentIndexByKey.Add(key, index);
	return index;
}

FTransform UForeverVegetationFrameworkComponent::MakeTreeTransform(float mapX, float mapY, float yaw, float scale) const {
	float z = map ? map->SampleHeight(mapX, mapY) : 0.f;
	FVector location(mapX * VEGETATION_WORLD_SCALE, mapY * VEGETATION_WORLD_SCALE, z * VEGETATION_WORLD_SCALE);
	return FTransform(FRotator(0.f, FMath::RadiansToDegrees(yaw), 0.f), location, FVector(scale));
}

void UForeverVegetationFrameworkComponent::AddSceneCaptureExclusions(USceneCaptureComponent2D* capture) const {
	if (!capture) return;
	for (UInstancedStaticMeshComponent* ism : meshComponents) {
		if (ism) capture->HiddenComponents.Add(ism);
	}
	for (UInstancedStaticMeshComponent* proxy : shadowProxyComponents) {
		if (proxy) capture->HiddenComponents.Add(proxy);
	}
	UForeverPropFrameworkComponent* props = GetOwner() ? GetOwner()->FindComponentByClass<UForeverPropFrameworkComponent>() : nullptr;
	if (!props) return;
	for (const auto& [treeId, propId] : propTrees) {
		const FModProp prop = props->GetProp(propId);
		if (prop.actor.IsValid()) capture->HiddenActors.Add(prop.actor.Get());
		else if (UPrimitiveComponent* primitive = Cast<UPrimitiveComponent>(prop.component.Get())) capture->HiddenComponents.Add(primitive);
	}
}

void UForeverVegetationFrameworkComponent::RegisterInstance(int32 treeId, int32 meshIndex, int32 instanceIndex) {
	TArray<int32>& ids = instanceTreeIds[meshIndex];
	if (ids.Num() <= instanceIndex) ids.SetNum(instanceIndex + 1);
	ids[instanceIndex] = treeId;
	treeSlots.Add(treeId, { meshIndex, instanceIndex });
}
