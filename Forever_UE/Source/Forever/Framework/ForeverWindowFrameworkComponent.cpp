#include "Framework/ForeverWindowFrameworkComponent.h"

#include "Element/CompoundCollisionComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverRoomLightFrameworkComponent.h"
#include "Player/ForeverGlassBurstEffect.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

#include "map/building.h"
#include "map/room.h"

namespace {
	// 主程序自带的默认资产(Tools/Internal/Props/fam_glass.py生成，声音是Tools/Internal/SoundGen)。
	const TCHAR* kGlowMesh = TEXT("/Game/Asset/Core/Window/Mesh/SM_Window_BrokenGlow.SM_Window_BrokenGlow"); // 1米×1米的竖直薄片，原点在底边中点
	const TCHAR* kDebrisMesh = TEXT("/Game/Asset/Core/Window/Mesh/SM_Glass_Debris.SM_Glass_Debris");         // 一摊碎玻璃，沿X宽2米
	const TCHAR* kShardMesh = TEXT("/Game/Asset/Core/Window/Mesh/SM_Glass_Shard.SM_Glass_Shard");            // 一片碎片
	const TCHAR* kBreakSound = TEXT("/Game/Asset/Core/Sound/glass_break.glass_break");
	constexpr float kCellSize = 800.f;
	constexpr float kDebrisNominalWidth = 200.f;
	constexpr float kDebrisOffset = 45.f;   // 碎玻璃离墙面多远(cm)
	constexpr int32 kGlowFloats = 7;        // 和外壳窗一样：5=房间亮度，6=房间的随机数(M_WindowGlass读)
}

UForeverWindowFrameworkComponent::UForeverWindowFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

FIntVector UForeverWindowFrameworkComponent::CellOf(const FVector& point) const {
	return FIntVector(FMath::FloorToInt32(point.X / kCellSize), FMath::FloorToInt32(point.Y / kCellSize), FMath::FloorToInt32(point.Z / kCellSize));
}

FVector UForeverWindowFrameworkComponent::Center(const FWindow& window) const {
	return window.transform.TransformPosition(window.localBox.GetCenter());
}

FVector UForeverWindowFrameworkComponent::Outward(const FWindow& window) const {
	// 窗网格的-Y朝室外(Core/map/building.md"建筑窗")。
	return -window.transform.GetUnitAxis(EAxis::Y);
}

void UForeverWindowFrameworkComponent::RegisterWindow(AActor* owner, Building* building, int32 index, UInstancedStaticMeshComponent* ism, int32 instance,
	UStaticMesh* mesh, const FTransform& transform, const Room* room, UCompoundCollisionComponent* body) {
	if (!building || index < 0 || !ism || !mesh) return;
	FWindow window;
	window.owner = owner;
	window.building = building;
	window.index = index;
	window.ism = ism;
	window.instance = instance;
	window.transform = transform;
	window.localBox = mesh->GetBoundingBox();
	window.room = room;
	window.body = body;
	const int32 id = windows.Add(window);
	const FBox world = window.localBox.TransformBy(transform);
	const FIntVector lo = CellOf(world.Min), hi = CellOf(world.Max);
	for (int32 x = lo.X; x <= hi.X; x++) for (int32 y = lo.Y; y <= hi.Y; y++) for (int32 z = lo.Z; z <= hi.Z; z++) {
		grid.FindOrAdd(FIntVector(x, y, z)).Add(id);
	}
}

void UForeverWindowFrameworkComponent::Warmup() {
	UWorld* world = GetWorld();
	if (!world) return;
	shardMesh = LoadObject<UStaticMesh>(nullptr, kShardMesh);
	UStaticMesh* glowMesh = LoadObject<UStaticMesh>(nullptr, kGlowMesh);
	UStaticMesh* debrisMesh = LoadObject<UStaticMesh>(nullptr, kDebrisMesh);
#if WITH_EDITOR
	// 编辑器版本里网格是后台编译的，没编完时画出来是引擎的默认方块：这里等它编完。
	TArray<UStaticMesh*> loaded;
	for (UStaticMesh* mesh : { shardMesh.Get(), glowMesh, debrisMesh }) if (mesh) loaded.Add(mesh);
	if (loaded.Num() > 0) FStaticMeshCompilingManager::Get().FinishCompilation(loaded);
#endif
	LoadSound();
	// 两个实例池现在就建好，各放一个实例在地底下(看不见)：渲染代理和材质着色器在开局就准备好。
	const FTransform hidden(FQuat::Identity, FVector(0.f, 0.f, -200000.f), FVector(0.01f));
	if (UInstancedStaticMeshComponent* glow = GetPool(glowPool, kGlowMesh, kGlowFloats, 0.f)) glow->AddInstance(hidden, /*bWorldSpace=*/true);
	if (UInstancedStaticMeshComponent* debris = GetPool(debrisPool, kDebrisMesh, 0, debrisCullDistance)) debris->AddInstance(hidden, true);
	// 碎片特效也在地底下放一次。
	AForeverGlassBurstEffect::Spawn(world, shardMesh, hidden, FVector2D(100.f, 100.f), FVector::ForwardVector, FVector::ZeroVector, 1, -300000.f, -300000.f, 0.01f);
}

void UForeverWindowFrameworkComponent::LoadSound() {
	if (bSoundLoaded) return;
	bSoundLoaded = true;
	breakSound = LoadObject<USoundBase>(nullptr, kBreakSound);
	if (!breakSound) UE_LOG(LogTemp, Warning, TEXT("Windows: default sound %s is missing"), kBreakSound);
	breakAttenuation = NewObject<USoundAttenuation>(this, NAME_None, RF_Transient);
	breakAttenuation->Attenuation.bAttenuate = true;
	breakAttenuation->Attenuation.bSpatialize = true;
	breakAttenuation->Attenuation.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
	breakAttenuation->Attenuation.FalloffDistance = FMath::Max(soundDistance - 300.f, 100.f);
}

void UForeverWindowFrameworkComponent::FinishRegistering() {
	if (windows.Num() > 0) Warmup();
	int32 restored = 0;
	for (int32 id = 0; id < windows.Num(); id++) {
		const FWindow& window = windows[id];
		if (!window.broken && window.building->IsWindowBroken(window.index)) {
			Break(id, FVector::ZeroVector, false);
			restored++;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Windows: %d registered, %d already broken"), windows.Num(), restored);
}

bool UForeverWindowFrameworkComponent::BreakWindowAt(const UPrimitiveComponent* component, const FVector& point, const FVector& direction) {
	if (!component) return false;
	const TArray<int32>* cell = grid.Find(CellOf(point));
	if (!cell) return false;
	for (int32 id : *cell) {
		const FWindow& window = windows[id];
		if (window.broken) continue;
		if (window.body.Get() != component && window.ism.Get() != component) continue;
		// 组合体里装着好几扇窗，外壳ISM里更多：看碰到的点落在哪扇窗的包围盒里(放宽5cm)。
		if (!window.localBox.ExpandBy(5.f).IsInsideOrOn(window.transform.InverseTransformPosition(point))) continue;
		Break(id, direction, true);
		return true;
	}
	return false;
}

int32 UForeverWindowFrameworkComponent::BreakWindowsInRadius(const FVector& center, float radius, bool bOcclusion) {
	if (radius <= 0.f) return 0;
	UWorld* world = GetWorld();
	// 先全部挑出来再打碎：前面的窗碎了会让后面的遮挡判断变样。
	TArray<int32> hits;
	const FIntVector lo = CellOf(center - FVector(radius)), hi = CellOf(center + FVector(radius));
	for (int32 x = lo.X; x <= hi.X; x++) for (int32 y = lo.Y; y <= hi.Y; y++) for (int32 z = lo.Z; z <= hi.Z; z++) {
		const TArray<int32>* cell = grid.Find(FIntVector(x, y, z));
		if (!cell) continue;
		for (int32 id : *cell) {
			const FWindow& window = windows[id];
			if (window.broken || hits.Contains(id)) continue;
			// 爆心到窗(包围盒上最近的点)的距离。
			const FVector local = window.transform.InverseTransformPosition(center);
			const FVector nearest = window.transform.TransformPosition(window.localBox.GetClosestPointTo(local));
			if (FVector::DistSquared(nearest, center) > radius * radius) continue;
			if (bOcclusion && world) {
				// 同FForeverDamage::DamageArea：从爆心抬高30cm往窗中心打一条Visibility线，先碰到的不是这扇窗自己就算被挡住。
				FHitResult hit;
				const FVector target = Center(window);
				if (world->LineTraceSingleByChannel(hit, center + FVector(0.f, 0.f, 30.f), target, ECC_Visibility)
					&& !window.localBox.ExpandBy(10.f).IsInsideOrOn(window.transform.InverseTransformPosition(hit.ImpactPoint))) continue;
			}
			hits.Add(id);
		}
	}
	for (int32 id : hits) Break(id, Center(windows[id]) - center, true);
	return hits.Num();
}

bool UForeverWindowFrameworkComponent::FindNearestIntactWindow(const FVector& point, float maxDistance, FVector& outCenter, FVector& outOutward) const {
	double best = static_cast<double>(maxDistance) * maxDistance;
	bool found = false;
	for (const FWindow& window : windows) {
		if (window.broken) continue;
		const FVector center = Center(window);
		const double dist = FVector::DistSquared(center, point);
		if (dist >= best) continue;
		best = dist;
		outCenter = center;
		outOutward = Outward(window);
		found = true;
	}
	return found;
}

UInstancedStaticMeshComponent* UForeverWindowFrameworkComponent::GetPool(TObjectPtr<UInstancedStaticMeshComponent>& pool, const TCHAR* meshPath, int32 customFloats, float cullDistance) {
	if (pool) return pool;
	AActor* owner = GetOwner();
	UStaticMesh* mesh = LoadObject<UStaticMesh>(nullptr, meshPath);
	if (!owner || !mesh) {
		UE_LOG(LogTemp, Warning, TEXT("Windows: default mesh %s is missing"), meshPath);
		return nullptr;
	}
	UInstancedStaticMeshComponent* ism = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	ism->SetupAttachment(owner->GetRootComponent());
	ism->SetMobility(EComponentMobility::Movable);
	ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ism->SetGenerateOverlapEvents(false);
	ism->SetCastShadow(false);
	ism->NumCustomDataFloats = customFloats;
	if (cullDistance > 0.f) ism->SetCullDistances(0, FMath::RoundToInt32(cullDistance));
	ism->RegisterComponent();
	owner->AddInstanceComponent(ism);
	pool = ism;
	return ism;
}

bool UForeverWindowFrameworkComponent::TraceGround(const FVector& from, float depth, FVector& outPoint) const {
	UWorld* world = GetWorld();
	FHitResult hit;
	// 只找不会动的东西(地形、楼板、露台)：车和人不算地面。
	if (!world || !world->LineTraceSingleByObjectType(hit, from, from - FVector(0.f, 0.f, depth), FCollisionObjectQueryParams(ECC_WorldStatic))) return false;
	outPoint = hit.ImpactPoint;
	return true;
}

void UForeverWindowFrameworkComponent::Break(int32 id, const FVector& direction, bool bEffects) {
	if (!windows.IsValidIndex(id) || windows[id].broken) return;
	FWindow& window = windows[id];
	window.broken = true;
	brokenCount++;
	window.building->SetWindowBroken(window.index, true);

	// 1. 窗模型藏起来：缩到看不见。不删实例，同一个ISM里别的窗的下标不变。碰撞在ISM自己身上的窗(凸包碰撞)这样也就没有碰撞了。
	if (UInstancedStaticMeshComponent* ism = window.ism.Get()) {
		FTransform hidden = window.transform;
		hidden.SetScale3D(FVector(0.0001));
		ism->UpdateInstanceTransform(window.instance, hidden, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true, /*bTeleport=*/true);
	}
	// 2. 碰撞去掉：人、子弹、扔的东西都能穿过窗洞。
	if (UCompoundCollisionComponent* body = window.body.Get()) body->RemoveTag(window.index);

	const FVector scale = window.transform.GetScale3D();
	const FVector size = window.localBox.GetSize() * scale; // X=洞宽，Z=洞高(cm)
	const FVector center = window.localBox.GetCenter();
	const FVector bottom = window.transform.TransformPosition(FVector(center.X, center.Y, window.localBox.Min.Z));
	const FVector outward = Outward(window);
	const FQuat rotation = window.transform.GetRotation();

	// 3. 发光假窗：夜里房间亮着灯时，远处看还是一扇亮着的窗(远处没有室内)；走近了渐渐消失，看到的是窗洞。走廊的窗本来就不亮，不放。
	if (window.room) {
		if (UInstancedStaticMeshComponent* glow = GetPool(glowPool, kGlowMesh, kGlowFloats, 0.f)) {
			const int32 instance = glow->AddInstance(FTransform(rotation, bottom, FVector(size.X / 100.f, 1.f, size.Z / 100.f)), /*bWorldSpace=*/true);
			glow->SetCustomDataValue(instance, kGlowFloats - 1, UForeverRoomLightFrameworkComponent::WindowSeed(window.room));
			const AForeverFrameworkActor* actor = Cast<AForeverFrameworkActor>(GetOwner());
			if (UForeverRoomLightFrameworkComponent* lights = actor ? actor->GetRoomLightFramework() : nullptr) {
				lights->AddWindow(window.room, glow, instance, kGlowFloats - 2, /*bPushNow=*/true);
			}
		}
	}

	// 4. 地上的碎玻璃：窗外一摊(落到下面的地面/露台上)，窗里的地板上一摊。一直留着。
	FVector outside, inside;
	const bool bOutside = TraceGround(bottom + outward * kDebrisOffset + FVector(0.f, 0.f, 20.f), 20000.f, outside);
	const bool bInside = TraceGround(bottom - outward * kDebrisOffset + FVector(0.f, 0.f, 20.f), 800.f, inside);
	if (bOutside || bInside) {
		if (UInstancedStaticMeshComponent* debris = GetPool(debrisPool, kDebrisMesh, 0, debrisCullDistance)) {
			// 不跟窗缩放(用户定：窗被横向拉长时碎片不能跟着变成长条)：一摊宽2米、原样大小，窗宽就沿墙多摆几摊，交替转180度免得一模一样。
			const int32 piles = FMath::Max(1, FMath::RoundToInt32(size.X / kDebrisNominalWidth));
			const FVector along = window.transform.GetUnitAxis(EAxis::X);
			const FQuat yaw(FRotator(0.f, rotation.Rotator().Yaw, 0.f));
			const FQuat flipped = yaw * FQuat(FVector::UpVector, UE_PI);
			for (int32 pile = 0; pile < piles; pile++) {
				const FVector offset = along * (((pile + 0.5f) / piles - 0.5f) * size.X) + FVector(0.f, 0.f, 0.5f);
				if (bOutside) debris->AddInstance(FTransform(pile % 2 ? flipped : yaw, outside + offset), true);
				if (bInside) debris->AddInstance(FTransform(pile % 2 ? yaw : flipped, inside + offset), true);
			}
		}
	}

	if (!bEffects) return;
	UWorld* world = GetWorld();
	const APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	const FVector windowCenter = Center(window);
	if (!camera) return;
	const double distance = FVector::Dist(camera->GetCameraLocation(), windowCenter);

	// 5. 飞溅的碎片：从整个窗面撒出来，顺着冲击方向飞，落到刚才找到的地面上，一会儿消失。
	if (distance <= effectDistance) {
		const int32 count = FMath::Clamp(FMath::RoundToInt32(size.X * size.Z / 10000.f * shardsPerSquareMeter), 6, FMath::Max(maxShards, 6));
		if (!shardMesh) shardMesh = LoadObject<UStaticMesh>(nullptr, kShardMesh);
		AForeverGlassBurstEffect::Spawn(world, shardMesh, FTransform(rotation, bottom), FVector2D(size.X, size.Z), outward, direction, count,
			bOutside ? outside.Z : bottom.Z - 100000.f, bInside ? inside.Z : bottom.Z - 100000.f, shardScale);
	}
	// 6. 声音。
	if (distance <= soundDistance) {
		LoadSound();
		if (breakSound) UGameplayStatics::PlaySoundAtLocation(world, breakSound, windowCenter, 1.f, FMath::FRandRange(0.92f, 1.08f), 0.f, breakAttenuation);
	}
}
