#include "Element/CompoundCollisionComponent.h"

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

UCompoundCollisionComponent::UCompoundCollisionComponent() {
	PrimaryComponentTick.bCanEverTick = false;
	// 不画：不进渲染场景(没有渲染代理)，也不投影。
	SetVisibility(false);
	SetHiddenInGame(true);
	CastShadow = false;
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	Mobility = EComponentMobility::Static;
}

int32 UCompoundCollisionComponent::AddMeshCollision(const UStaticMesh* mesh, const FTransform& instanceWorld, const FTransform& componentWorld) {
	const UBodySetup* source = mesh ? mesh->GetBodySetup() : nullptr;
	if (!source) return 0;
	// 网格空间的形状先按实例缩放(GetFinalScaled：中心跟着缩、尺寸按缩放放大)，再按实例的旋转平移放到世界，最后换算到组件空间。
	const FVector scale = instanceWorld.GetScale3D();
	const FTransform placement(instanceWorld.GetRotation(), instanceWorld.GetTranslation());
	const FTransform toLocal = placement.GetRelativeTransform(componentWorld);
	int32 added = 0;
	for (const FKBoxElem& box : source->AggGeom.BoxElems) {
		FKBoxElem scaled = box.GetFinalScaled(scale, FTransform::Identity);
		scaled.SetTransform(scaled.GetTransform() * toLocal);
		geometry.BoxElems.Add(scaled);
		added++;
	}
	for (const FKSphereElem& sphere : source->AggGeom.SphereElems) {
		FKSphereElem scaled = sphere.GetFinalScaled(scale, FTransform::Identity);
		scaled.SetTransform(scaled.GetTransform() * toLocal);
		geometry.SphereElems.Add(scaled);
		added++;
	}
	for (const FKSphylElem& capsule : source->AggGeom.SphylElems) {
		FKSphylElem scaled = capsule.GetFinalScaled(scale, FTransform::Identity);
		scaled.SetTransform(scaled.GetTransform() * toLocal);
		geometry.SphylElems.Add(scaled);
		added++;
	}
	skippedShapes += source->AggGeom.ConvexElems.Num() + source->AggGeom.TaperedCapsuleElems.Num() + source->AggGeom.LevelSetElems.Num();
	return added;
}

void UCompoundCollisionComponent::OnRegister() {
	// 物理体在注册时(CreatePhysicsState)按GetBodySetup建，所以形状要在这之前拷进bodySetup。只有简单形状，不需要烘焙。
	if (!bodySetup) {
		bodySetup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
		bodySetup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		bodySetup->bGenerateMirroredCollision = false;
		bodySetup->bNeverNeedsCookedCollisionData = true;
	}
	bodySetup->AggGeom = geometry;
	bodySetup->CreatePhysicsMeshes();
	Super::OnRegister();
}

UBodySetup* UCompoundCollisionComponent::GetBodySetup() {
	return bodySetup;
}

FBoxSphereBounds UCompoundCollisionComponent::CalcBounds(const FTransform& LocalToWorld) const {
	if (geometry.GetElementCount() == 0) return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
	return FBoxSphereBounds(geometry.CalcAABB(LocalToWorld));
}

UCompoundCollisionComponent::ESupport UCompoundCollisionComponent::Classify(const UStaticMesh* mesh) {
	const UBodySetup* body = mesh ? mesh->GetBodySetup() : nullptr;
	if (!body) return ESupport::None;
	const FKAggregateGeom& geom = body->AggGeom;
	const int32 simple = geom.BoxElems.Num() + geom.SphereElems.Num() + geom.SphylElems.Num();
	// GetElementCount里除了盒子/球/胶囊以外的全部(凸包、锥形胶囊、各种水平集、蒙皮三角网)。
	const int32 other = geom.GetElementCount() - simple;
	if (other > 0) return ESupport::Fallback;
	if (body->GetCollisionTraceFlag() == CTF_UseComplexAsSimple) return simple > 0 ? ESupport::Fallback : ESupport::None;
	return simple > 0 ? ESupport::Supported : ESupport::None;
}

int32 UCompoundCollisionComponent::CountShapes(const UStaticMesh* mesh) {
	const UBodySetup* body = mesh ? mesh->GetBodySetup() : nullptr;
	return body ? body->AggGeom.BoxElems.Num() + body->AggGeom.SphereElems.Num() + body->AggGeom.SphylElems.Num() : 0;
}

namespace {
	// Z字形曲线(Morton码)：2米一格，相邻格子在排序里也大多相邻。
	uint64 CompoundMorton(const FVector& location) {
		auto spread = [](uint32 v) {
			uint64 x = v;
			x = (x | (x << 16)) & 0x0000FFFF0000FFFFull;
			x = (x | (x << 8)) & 0x00FF00FF00FF00FFull;
			x = (x | (x << 4)) & 0x0F0F0F0F0F0F0F0Full;
			x = (x | (x << 2)) & 0x3333333333333333ull;
			x = (x | (x << 1)) & 0x5555555555555555ull;
			return x;
		};
		const uint32 x = static_cast<uint32>(FMath::Max<int64>(0, FMath::FloorToInt64(location.X / 200.0) + (1 << 20)));
		const uint32 y = static_cast<uint32>(FMath::Max<int64>(0, FMath::FloorToInt64(location.Y / 200.0) + (1 << 20)));
		return spread(x) | (spread(y) << 1);
	}
}

TArray<UCompoundCollisionComponent*> UCompoundCollisionComponent::BuildPacked(AActor* owner, USceneComponent* attachParent,
	TArray<FCompoundCollisionItem>& items, TFunctionRef<void(UCompoundCollisionComponent*)> applyResponse, float maxExtent) {
	TArray<UCompoundCollisionComponent*> result;
	if (!owner) return result;
	const FTransform componentWorld = attachParent ? attachParent->GetComponentTransform() : FTransform::Identity;

	struct FEntry { int32 item; int32 shapes; int32 layer; uint64 morton; };
	TArray<FEntry> entries;
	entries.Reserve(items.Num());
	static TSet<const UStaticMesh*> loggedFallback;
	for (int32 i = 0; i < items.Num(); i++) {
		const ESupport support = Classify(items[i].mesh);
		if (support == ESupport::Fallback && !loggedFallback.Contains(items[i].mesh)) {
			loggedFallback.Add(items[i].mesh);
			UE_LOG(LogTemp, Log, TEXT("CompoundCollision: %s has convex/complex collision, its instances keep per-instance ISM collision"), *GetPathNameSafe(items[i].mesh));
		}
		if (support != ESupport::Supported) continue;
		const FVector location = items[i].transform.GetTranslation();
		entries.Add({ i, CountShapes(items[i].mesh), static_cast<int32>(FMath::FloorToInt(location.Z / kLayerHeight)), CompoundMorton(location) });
	}
	entries.Sort([](const FEntry& a, const FEntry& b) { return a.layer != b.layer ? a.layer < b.layer : a.morton < b.morton; });

	UCompoundCollisionComponent* body = nullptr;
	int32 bodyShapes = 0, bodyLayer = 0;
	FVector2D boundsMin(0.f, 0.f), boundsMax(0.f, 0.f);
	auto finish = [&]() {
		if (!body) return;
		if (body->GetShapeCount() == 0) body->MarkAsGarbage();
		else {
			if (attachParent) body->SetupAttachment(attachParent);
			applyResponse(body);
			body->RegisterComponent();
			owner->AddInstanceComponent(body);
			result.Add(body);
		}
		body = nullptr;
	};
	for (const FEntry& entry : entries) {
		const FCompoundCollisionItem& item = items[entry.item];
		const FVector2D center(item.transform.GetTranslation());
		if (body) {
			const FVector2D newMin(FMath::Min(boundsMin.X, center.X), FMath::Min(boundsMin.Y, center.Y));
			const FVector2D newMax(FMath::Max(boundsMax.X, center.X), FMath::Max(boundsMax.Y, center.Y));
			const bool bTooBig = newMax.X - newMin.X > maxExtent || newMax.Y - newMin.Y > maxExtent;
			if (entry.layer != bodyLayer || bodyShapes + entry.shapes > kMaxShapes || bTooBig) finish();
			else { boundsMin = newMin; boundsMax = newMax; }
		}
		if (!body) {
			body = NewObject<UCompoundCollisionComponent>(owner, NAME_None, RF_Transient);
			bodyShapes = 0;
			bodyLayer = entry.layer;
			boundsMin = boundsMax = center;
		}
		bodyShapes += body->AddMeshCollision(item.mesh, item.transform, componentWorld);
	}
	finish();
	return result;
}
