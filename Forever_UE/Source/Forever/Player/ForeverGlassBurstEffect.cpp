#include "Player/ForeverGlassBurstEffect.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

AForeverGlassBurstEffect::AForeverGlassBurstEffect() {
	PrimaryActorTick.bCanEverTick = true;
	shards = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Shards"));
	SetRootComponent(shards);
	shards->SetMobility(EComponentMobility::Movable);
	shards->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	shards->SetGenerateOverlapEvents(false);
	shards->SetCastShadow(false);
}

AForeverGlassBurstEffect* AForeverGlassBurstEffect::Spawn(UWorld* world, UStaticMesh* shardMesh, const FTransform& frame, const FVector2D& size, const FVector& outward,
	const FVector& direction, int32 count, float groundOutside, float groundInside, float shardScale) {
	if (!world || !shardMesh || count <= 0) return nullptr;
	FActorSpawnParameters params;
	params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AForeverGlassBurstEffect* effect = world->SpawnActor<AForeverGlassBurstEffect>(AForeverGlassBurstEffect::StaticClass(), FTransform::Identity, params);
	if (!effect) return nullptr;
	effect->shards->SetStaticMesh(shardMesh);

	// 冲击方向只取水平的垂直于窗面的那一份：子弹斜着打，碎片也主要往窗的另一侧飞。没有方向(零)就原地往下掉。
	const float push = FVector::DotProduct(direction.GetSafeNormal(), outward);
	const FVector along = frame.GetUnitAxis(EAxis::X);
	effect->pieces.Reserve(count);
	effect->transforms.Reserve(count);
	for (int32 i = 0; i < count; i++) {
		FShard piece;
		const FVector local((FMath::FRand() - 0.5f) * size.X, 0.f, FMath::FRand() * size.Y);
		piece.location = frame.TransformPosition(local);
		// 大部分顺着冲击方向飞到另一侧，少数溅回来。
		const float side = FMath::Abs(push) < 0.05f ? (FMath::RandBool() ? 1.f : -1.f) * 0.25f : (FMath::FRand() < 0.85f ? push : -push * 0.4f);
		piece.velocity = outward * side * FMath::FRandRange(150.f, 480.f) + along * FMath::FRandRange(-120.f, 120.f) + FVector(0.f, 0.f, FMath::FRandRange(-60.f, 160.f));
		piece.spinAxis = FMath::VRand();
		piece.spinSpeed = FMath::FRandRange(3.f, 14.f);
		piece.rotation = FQuat(FMath::VRand(), FMath::FRandRange(0.f, UE_TWO_PI));
		piece.scale = FMath::FRandRange(0.6f, 1.6f) * FMath::Max(shardScale, 0.1f);
		piece.ground = (FVector::DotProduct(piece.velocity, outward) >= 0.f ? groundOutside : groundInside) + 0.6f;
		effect->pieces.Add(piece);
		effect->transforms.Add(FTransform(piece.rotation, piece.location, FVector(piece.scale)));
	}
	effect->shards->AddInstances(effect->transforms, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	return effect;
}

void AForeverGlassBurstEffect::Tick(float DeltaTime) {
	Super::Tick(DeltaTime);
	age += DeltaTime;
	if (age >= duration) {
		Destroy();
		return;
	}
	const float gravity = GetWorld() ? GetWorld()->GetGravityZ() : -980.f;
	const float fade = FMath::Clamp((duration - age) / FMath::Max(fadeSeconds, 0.01f), 0.f, 1.f);
	for (int32 i = 0; i < pieces.Num(); i++) {
		FShard& piece = pieces[i];
		if (!piece.landed) {
			piece.velocity.Z += gravity * DeltaTime;
			piece.location += piece.velocity * DeltaTime;
			piece.rotation = (FQuat(piece.spinAxis, piece.spinSpeed * DeltaTime) * piece.rotation).GetNormalized();
			if (piece.location.Z <= piece.ground) {
				// 落地：平躺着停住。
				piece.location.Z = piece.ground;
				piece.landed = true;
				piece.rotation = FQuat(FVector::UpVector, FMath::FRandRange(0.f, UE_TWO_PI));
			}
		}
		transforms[i] = FTransform(piece.rotation, piece.location, FVector(piece.scale * fade));
	}
	shards->BatchUpdateInstancesTransforms(0, transforms, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true, /*bTeleport=*/true);
}
