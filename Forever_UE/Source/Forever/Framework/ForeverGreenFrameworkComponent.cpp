#include "Framework/ForeverGreenFrameworkComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

#include "Framework/ForeverPropFrameworkComponent.h"
#include "Mod/ModAssetSubsystem.h"

#include "map/map.h"
#include "map/green.h"

// 地图单位(10m) -> UE单位(cm)，和Zone/Building一致。
#define GREEN_WORLD_SCALE 1000.f

UForeverGreenFrameworkComponent::UForeverGreenFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

UInstancedStaticMeshComponent* UForeverGreenFrameworkComponent::GetOrCreateISM(UStaticMesh* mesh) {
	if (TObjectPtr<UInstancedStaticMeshComponent>* found = meshInstances.Find(mesh)) return *found;
	AActor* owner = GetOwner();
	if (!owner) return nullptr;
	UInstancedStaticMeshComponent* ism = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	ism->SetupAttachment(owner->GetRootComponent());
	ism->SetMobility(EComponentMobility::Static); // Mobility要在RegisterComponent前设好，同Zone/Building
	ism->SetGenerateOverlapEvents(false);
	ism->RegisterComponent();
	owner->AddInstanceComponent(ism);
	meshInstances.Add(mesh, ism);
	return ism;
}

void UForeverGreenFrameworkComponent::GenerateGreens(Map* inMap) {
	if (!inMap) return;
	for (const Green* green : inMap->GetGreens()) {
		if (!green) continue;
		for (const DecorationInstance& decoration : green->GetDecorations()) {
			const FModAsset asset = UModAssetSubsystem::Load(this, decoration.assetPath, decoration.animPath, TEXT("绿化区装饰"));
			if (!asset.IsValid()) continue;
			// Core给的z是离地高度(地图单位)，UE层加上该处地形高度；缩放是资产原尺寸的倍数。
			const float ground = inMap->SampleHeight(decoration.x, decoration.y);
			FTransform transform(FRotator(decoration.pitch, FMath::RadiansToDegrees(decoration.yaw), decoration.roll),
				FVector(decoration.x * GREEN_WORLD_SCALE, decoration.y * GREEN_WORLD_SCALE, (ground + decoration.z) * GREEN_WORLD_SCALE),
				FVector(decoration.scaleX, decoration.scaleY, decoration.scaleZ));
			// 静态网格合并成ISM常驻；骨骼网格和Actor按相机距离生成/销毁，见ForeverPropFrameworkComponent.md。
			if (!asset.IsStaticMesh()) {
				if (UForeverPropFrameworkComponent* props = GetOwner()->FindComponentByClass<UForeverPropFrameworkComponent>()) props->AddProp(asset, transform);
			}
			else if (UInstancedStaticMeshComponent* ism = GetOrCreateISM(asset.staticMesh)) ism->AddInstance(transform);
		}
	}
}
