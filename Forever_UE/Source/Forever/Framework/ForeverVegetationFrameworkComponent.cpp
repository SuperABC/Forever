#include "Framework/ForeverVegetationFrameworkComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

#include "map/map.h"

#define VEGETATION_WORLD_SCALE 1000.f
#define VEGETATION_WIND_COLLECTION_PATH "/Game/3rdParty/Mossy_Tree/Materials/MPC_Wind.MPC_Wind"

using namespace std;

UForeverVegetationFrameworkComponent::UForeverVegetationFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

void UForeverVegetationFrameworkComponent::GenerateVegetation(Map* inMap) {
	map = inMap;
	if (!map) return;

	const Vegetation& vegetation = map->GetVegetation();
	const auto& meshPaths = vegetation.GetMeshPaths();
	const auto& trees = vegetation.GetTrees();

	// 第一步：所有mesh一次性加载、每个mesh建好一个ISM。Core的meshIndex -> 这里的下标。
	TArray<int32> localMeshIndex;
	localMeshIndex.SetNum(static_cast<int32>(meshPaths.size()));
	for (int32 i = 0; i < localMeshIndex.Num(); i++) {
		localMeshIndex[i] = GetOrCreateMesh(UTF8_TO_TCHAR(meshPaths[i].c_str()));
	}

	// 第二步：按mesh分组，每个ISM只调一次AddInstances(批量添加比逐个AddInstance快得多，
	// 而且只触发一次树重建)。
	TArray<TArray<FTransform>> transforms;
	TArray<TArray<int32>> treeIds;
	transforms.SetNum(meshComponents.Num());
	treeIds.SetNum(meshComponents.Num());
	for (const TreeInstance& tree : trees) {
		nextTreeId = FMath::Max(nextTreeId, tree.id + 1);
		if (tree.meshIndex < 0 || tree.meshIndex >= localMeshIndex.Num()) continue;
		int32 meshIndex = localMeshIndex[tree.meshIndex];
		if (meshIndex == INDEX_NONE) continue;
		transforms[meshIndex].Add(MakeTreeTransform(tree.x, tree.y, tree.yaw, tree.scale));
		treeIds[meshIndex].Add(tree.id);
	}

	int32 total = 0;
	for (int32 meshIndex = 0; meshIndex < meshComponents.Num(); meshIndex++) {
		if (transforms[meshIndex].Num() == 0) continue;
		TArray<int32> indices = meshComponents[meshIndex]->AddInstances(transforms[meshIndex], true, true, false);
		for (int32 k = 0; k < indices.Num() && k < treeIds[meshIndex].Num(); k++) {
			RegisterInstance(treeIds[meshIndex][k], meshIndex, indices[k]);
			meshComponents[meshIndex]->SetCustomDataValue(indices[k], 0, static_cast<float>(transforms[meshIndex][k].GetLocation().Z), false);
		}
		meshComponents[meshIndex]->MarkRenderStateDirty(); // 自定义数据逐个写入时没有各自刷新渲染状态，这里统一刷新一次
		total += indices.Num();
	}
	UE_LOG(LogTemp, Log, TEXT("UForeverVegetationFrameworkComponent: %d meshes, %d trees."), meshComponents.Num(), total);
}

int32 UForeverVegetationFrameworkComponent::AddTree(const FString& meshPath, float mapX, float mapY, float yaw, float scale) {
	int32 meshIndex;
	if (const int32* found = meshIndexByPath.Find(meshPath)) {
		meshIndex = *found;
	}
	else {
		UE_LOG(LogTemp, Warning, TEXT("UForeverVegetationFrameworkComponent: mesh %s was not preloaded, loading at runtime."), *meshPath);
		meshIndex = GetOrCreateMesh(meshPath);
	}
	if (meshIndex == INDEX_NONE) return -1;

	const FTransform treeTransform = MakeTreeTransform(mapX, mapY, yaw, scale);
	int32 instanceIndex = meshComponents[meshIndex]->AddInstance(treeTransform, true);
	if (instanceIndex == INDEX_NONE) return -1;
	meshComponents[meshIndex]->SetCustomDataValue(instanceIndex, 0, static_cast<float>(treeTransform.GetLocation().Z), true);
	int32 treeId = nextTreeId++;
	RegisterInstance(treeId, meshIndex, instanceIndex);
	return treeId;
}

bool UForeverVegetationFrameworkComponent::RemoveTree(int32 treeId) {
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
	windPhase = FMath::Fmod(windPhase + deltaTime * windSpeed * windSpeedScale, 2.f * PI);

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

int32 UForeverVegetationFrameworkComponent::GetOrCreateMesh(const FString& meshPath) {
	if (const int32* found = meshIndexByPath.Find(meshPath)) return *found;

	AActor* owner = GetOwner();
	UStaticMesh* mesh = LoadObject<UStaticMesh>(nullptr, *meshPath);
	if (!owner || !mesh) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverVegetationFrameworkComponent: failed to load tree mesh %s."), *meshPath);
		meshIndexByPath.Add(meshPath, INDEX_NONE); // 记下失败，不重复尝试
		return INDEX_NONE;
	}

	UInstancedStaticMeshComponent* ism =
		NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	ism->SetMobility(EComponentMobility::Static);
	ism->SetRemoveSwap();
	// 静态场景不产生重叠事件(同Lamp/Green/Building的ISM)：否则载具/市民的触发盒扫过一个个实例时每帧都在开始/结束重叠。
	ism->SetGenerateOverlapEvents(false);
	// 自定义数据0=树根的世界Z(cm)：材质里摇摆权重要用"顶点高度-树根高度"，Object Position在ISM上是整个组件包围盒的
	// 中心而不是每棵树的根，用它算会让高海拔处(比如贴合路面抬高的地形)的树根也跟着摇。
	ism->NumCustomDataFloats = 1;
	ism->SetCullDistances(cullDistanceStart, cullDistanceEnd);
	// 灌木/小草：按网格高度缩短剔除距离、去掉碰撞和距离场，太矮的不投影(大片铺满时最省)。树保持原样。
	const float meshHeight = mesh->GetBounds().BoxExtent.Z * 2.f;
	if (meshHeight < shrubHeight) {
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

	int32 meshIndex = meshComponents.Add(ism);
	instanceTreeIds.AddDefaulted();
	meshIndexByPath.Add(meshPath, meshIndex);
	return meshIndex;
}

FTransform UForeverVegetationFrameworkComponent::MakeTreeTransform(float mapX, float mapY, float yaw, float scale) const {
	float z = map ? map->SampleHeight(mapX, mapY) : 0.f;
	FVector location(mapX * VEGETATION_WORLD_SCALE, mapY * VEGETATION_WORLD_SCALE, z * VEGETATION_WORLD_SCALE);
	return FTransform(FRotator(0.f, FMath::RadiansToDegrees(yaw), 0.f), location, FVector(scale));
}

void UForeverVegetationFrameworkComponent::RegisterInstance(int32 treeId, int32 meshIndex, int32 instanceIndex) {
	TArray<int32>& ids = instanceTreeIds[meshIndex];
	if (ids.Num() <= instanceIndex) ids.SetNum(instanceIndex + 1);
	ids[instanceIndex] = treeId;
	treeSlots.Add(treeId, { meshIndex, instanceIndex });
}
