#include "Element/ParkedVehicleProxy.h"

#include "Element/VehicleElement.h"
#include "Element/StreamFadeComponent.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

AParkedVehicleProxy::AParkedVehicleProxy()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	streamFade = CreateDefaultSubobject<UStreamFadeComponent>(TEXT("StreamFade"));

	// 车身碰撞：一个和真车同预设(Vehicle 通道)的盒子，不模拟物理。AI 车障碍扫描和生成车辆占位检测照样认它；
	// Vehicle 预设对 Pawn 是 Ignore，所以它不挡人(真车靠 PushNearbyCharacters 推人，替身没有这一步)。
	box = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	box->SetupAttachment(RootComponent);
	box->SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	box->SetSimulatePhysics(false);
	box->SetGenerateOverlapEvents(false);
	box->SetCanEverAffectNavigation(false);
	box->SetNotifyRigidBodyCollision(true); // 被物理车撞到时发 Hit，交通组件据此换成真车
}

void AParkedVehicleProxy::CaptureLook(const AVehicleElement* vehicle, FParkedVehicleLook& out)
{
	out = FParkedVehicleLook();
	if (!vehicle) return;
	const FTransform actorTransform = vehicle->GetActorTransform();
	TInlineComponentArray<UMeshComponent*> meshes(vehicle);
	for (const UMeshComponent* mesh : meshes) {
		if (!mesh || !mesh->IsVisible() || mesh->bHiddenInGame) continue;
		FParkedVehicleMeshPart part;
		if (const USkeletalMeshComponent* skeletal = Cast<USkeletalMeshComponent>(mesh)) {
			part.skeletalMesh = skeletal->GetSkeletalMeshAsset();
			if (!part.skeletalMesh) continue;
		}
		else if (const UStaticMeshComponent* staticMesh = Cast<UStaticMeshComponent>(mesh)) {
			part.staticMesh = staticMesh->GetStaticMesh();
			if (!part.staticMesh) continue;
			part.customData = staticMesh->GetCustomPrimitiveData().Data;
		}
		else {
			continue;
		}
		for (int32 i = 0; i < mesh->GetNumMaterials(); i++) {
			UMaterialInterface* material = mesh->GetMaterial(i);
			// 实例上可能是运行时建的动态材质实例(属于那个临时 Actor)：取它的父材质。
			if (const UMaterialInstanceDynamic* dynamic = Cast<UMaterialInstanceDynamic>(material)) material = dynamic->Parent;
			part.materials.Add(material);
		}
		part.relative = mesh->GetComponentTransform().GetRelativeTransform(actorTransform);
		part.bCastShadow = mesh->CastShadow;
		out.parts.Add(part);
	}
	if (const USkeletalMeshComponent* carMesh = vehicle->GetCarMesh()) {
		const FBoxSphereBounds bounds = carMesh->CalcBounds(FTransform::Identity);
		out.boxCenter = bounds.Origin;
		out.boxExtent = bounds.BoxExtent;
	}
}

void AParkedVehicleProxy::Setup(const FParkedVehicleLook& look, const FString& inVehicleName)
{
	vehicleName = inVehicleName;
	box->SetRelativeLocation(look.boxCenter);
	box->SetBoxExtent(look.boxExtent);
	box->OnComponentHit.AddUniqueDynamic(this, &AParkedVehicleProxy::OnBoxHit);

	for (const FParkedVehicleMeshPart& part : look.parts) {
		UMeshComponent* mesh = nullptr;
		if (part.skeletalMesh) {
			USkeletalMeshComponent* skeletal = NewObject<USkeletalMeshComponent>(this);
			skeletal->SetSkeletalMeshAsset(part.skeletalMesh);
			// 按参考姿势当静态网格画：不蒙皮、不跑动画、不 Tick。停着的车轮子在参考姿势上，看不出差别。
			skeletal->bRenderStatic = true;
			skeletal->SetAnimationMode(EAnimationMode::AnimationCustomMode);
			skeletal->SetComponentTickEnabled(false);
			mesh = skeletal;
		}
		else if (part.staticMesh) {
			UStaticMeshComponent* staticMesh = NewObject<UStaticMeshComponent>(this);
			staticMesh->SetStaticMesh(part.staticMesh);
			for (int32 i = 0; i < part.customData.Num(); i++) staticMesh->SetCustomPrimitiveDataFloat(i, part.customData[i]);
			mesh = staticMesh;
		}
		if (!mesh) continue;
		mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		mesh->SetGenerateOverlapEvents(false);
		mesh->SetCanEverAffectNavigation(false);
		mesh->SetReceivesDecals(false); // 停着的车也不接天气地面贴花
		mesh->SetCastShadow(part.bCastShadow);
		for (int32 i = 0; i < part.materials.Num(); i++) mesh->SetMaterial(i, part.materials[i]);
		mesh->SetupAttachment(RootComponent);
		mesh->SetRelativeTransform(part.relative);
		mesh->RegisterComponent();
		AddInstanceComponent(mesh);
	}
}

bool AParkedVehicleProxy::ConsumeHit()
{
	const bool bWasHit = bHit;
	bHit = false;
	return bWasHit;
}

void AParkedVehicleProxy::OnBoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// 只认被车撞(会推动停着的车的情况)；人走过来碰到不算(玩家走近本来就会换成真车)。
	if (Cast<AVehicleElement>(OtherActor)) bHit = true;
}
