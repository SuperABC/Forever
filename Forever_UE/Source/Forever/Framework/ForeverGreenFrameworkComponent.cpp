#include "Framework/ForeverGreenFrameworkComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

#include "Framework/ForeverPropFrameworkComponent.h"
#include "Mod/ModAssetSubsystem.h"

#include "map/map.h"
#include "map/green.h"

// 地图单位(10m) -> UE单位(cm)，和Zone/Building一致。
#define GREEN_WORLD_SCALE 1000.f
// 绿化区地面比可建设地面高这么多(cm)：和建筑楼体空隙地面、园区地面一样(20cm，和人行道齐平)，挨着的地方接得上。
#define GREEN_GROUND_HEIGHT 20.f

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
	BuildGrounds(inMap);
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

void UForeverGreenFrameworkComponent::BuildGrounds(Map* inMap) {
	AActor* owner = GetOwner();
	if (!owner) return;
	if (groundMesh) {
		groundMesh->DestroyComponent();
		groundMesh = nullptr;
	}

	int32 section = 0;
	for (const Green* green : inMap->GetGreens()) {
		if (!green) continue;
		const std::string& materialPath = green->GetGroundMaterialPath();
		if (materialPath.empty()) continue;
		std::vector<float> xyz;
		std::vector<int> tris;
		inMap->BuildGreenGround(green, xyz, tris);
		if (tris.empty()) continue;

		UMaterialInterface* material = LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(materialPath.c_str()));
		if (!material) {
			UE_LOG(LogTemp, Warning, TEXT("UForeverGreenFrameworkComponent::BuildGrounds: failed to load material %s"), UTF8_TO_TCHAR(materialPath.c_str()));
			continue;
		}
		// 铺地纹理顺着相邻那栋楼/园区的朝向(和它的楼体空隙地面接得上)：程序网格没有每实例数据，用材质参数Frame(cos, sin)给。
		if (UMaterialInstanceDynamic* aligned = UMaterialInstanceDynamic::Create(material, owner)) {
			const float rotation = green->GetGroundRotation();
			aligned->SetVectorParameterValue(TEXT("Frame"), FLinearColor(FMath::Cos(rotation), FMath::Sin(rotation), 0.f, 0.f));
			material = aligned;
		}

		if (!groundMesh) {
			groundMesh = NewObject<UProceduralMeshComponent>(owner, NAME_None, RF_Transient);
			groundMesh->SetupAttachment(owner->GetRootComponent());
			groundMesh->SetMobility(EComponentMobility::Static);
			// 不投影：贴地的薄片投出来的影子看不见，而程序网格不是Nanite，投影会走虚拟阴影的非Nanite路径(编辑器会报警告、多一份开销)。
			groundMesh->SetCastShadow(false);
			groundMesh->bUseAsyncCooking = false;
			groundMesh->SetCollisionProfileName(TEXT("BlockAll"));
			groundMesh->SetGenerateOverlapEvents(false);
			groundMesh->RegisterComponent();
			owner->AddInstanceComponent(groundMesh);
		}

		const int32 count = static_cast<int32>(xyz.size() / 3);
		TArray<FVector> vertices;
		TArray<FVector2D> uvs;
		vertices.Reserve(count);
		uvs.Reserve(count);
		for (int32 i = 0; i < count; i++) {
			const float x = xyz[3 * i], y = xyz[3 * i + 1], z = xyz[3 * i + 2];
			vertices.Add(FVector(x * GREEN_WORLD_SCALE, y * GREEN_WORLD_SCALE, z * GREEN_WORLD_SCALE + GREEN_GROUND_HEIGHT));
			uvs.Add(FVector2D(x, y)); // 材质按世界坐标平铺，UV只是占位
		}
		// Core的三角形有符号面积>0(数学上的逆时针)，UE要反过来传(a,c,b)才是正面朝上，同路口网格。
		TArray<int32> triangles;
		triangles.Reserve(static_cast<int32>(tris.size()));
		for (size_t i = 0; i + 2 < tris.size(); i += 3) {
			triangles.Add(tris[i]);
			triangles.Add(tris[i + 2]);
			triangles.Add(tris[i + 1]);
		}
		// 法线全部朝上：材质靠VertexNormalWS判断水平面。
		TArray<FVector> normals;
		normals.Init(FVector::UpVector, count);
		groundMesh->CreateMeshSection(section, vertices, triangles, normals, uvs, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		groundMesh->SetMaterial(section, material);
		section++;
	}
}
