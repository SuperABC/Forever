#include "Player/ForeverPlacementComponent.h"
#include "map/geometry.h"

#include "Element/AssetElement.h"
#include "Element/ModProp.h"
#include "Framework/CoreGuard.h"
#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverUISubsystem.h"
#include "Player/ForeverCharacter.h"
#include "UI/InventoryTransfer.h"

#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "map/room.h"
#include "player/asset.h"
#include "player/player.h"

namespace {
	// 预览/拾取高亮用游戏自己的不透明材质。不能用 /Engine 下的调试材质：运行时按字符串
	// LoadObject 不会把引擎内容带进打包版，之后给材质设 Color 也上不了灰色。
	// PureColor 已是 /Game/Asset/Core 的常驻内容，颜色由 Color 向量参数控制。
	const TCHAR* const kPreviewMaterialPath = TEXT("/Game/Asset/Core/Common/Material/PureColor.PureColor");
	const FLinearColor kPreviewGrey(0.36f, 0.36f, 0.36f, 1.f);

	void SetPreviewMaterialParameters(UMaterialInstanceDynamic* Material, bool /*bValid*/) {
		if (!Material) return;
		Material->SetVectorParameterValue(TEXT("Color"), kPreviewGrey);
	}

	AActor* GetFrameworkActor(UWorld* World) {
		return World ? UGameplayStatics::GetActorOfClass(World, AForeverFrameworkActor::StaticClass()) : nullptr;
	}
}

UForeverPlacementComponent::UForeverPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UForeverPlacementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelAll();
	Super::EndPlay(EndPlayReason);
}

AForeverCharacter* UForeverPlacementComponent::GetCharacter() const
{
	return Cast<AForeverCharacter>(GetOwner());
}

Player* UForeverPlacementComponent::GetPlayer() const
{
	AForeverFrameworkActor* Framework = Cast<AForeverFrameworkActor>(GetFrameworkActor(GetWorld()));
	return Framework ? Framework->GetPlayer() : nullptr;
}

UForeverAssetFrameworkComponent* UForeverPlacementComponent::GetAssetFramework() const
{
	AForeverFrameworkActor* Framework = Cast<AForeverFrameworkActor>(GetFrameworkActor(GetWorld()));
	return Framework ? Framework->GetAssetFramework() : nullptr;
}

UCameraComponent* UForeverPlacementComponent::GetAimCamera() const
{
	AForeverCharacter* Character = GetCharacter();
	if (!Character) return nullptr;
	return Character->IsFirstPerson() ? Character->GetFirstPersonCamera() : Character->GetFollowCamera();
}

bool UForeverPlacementComponent::TraceCenter(FHitResult& OutHit) const
{
	UCameraComponent* Camera = GetAimCamera();
	AForeverCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	if (!Camera || !Character || !World) return false;
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * interactionRangeCm;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlacementCenterTrace), false, Character);
	Params.AddIgnoredActor(Character);
	if (AActor* Preview = PreviewActor) Params.AddIgnoredActor(Preview);
	return World->LineTraceSingleByChannel(OutHit, Start, End, ECC_Pawn, Params);
}

bool UForeverPlacementComponent::FindSupport(const FHitResult& AimHit, FVector& OutSupport, FVector& OutNormal) const
{
	UCameraComponent* Camera = GetAimCamera();
	AForeverCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	if (!Camera || !Character || !World) return false;
	// 瞄到墙时不是贴在墙面高度上：先把交点沿视线往镜头方向退eps，再从那里竖直向下最多2m找地面/物体。
	const FVector Backed = AimHit.ImpactPoint - Camera->GetForwardVector() * hitBackoffCm;
	FHitResult DownHit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlacementSupportTrace), false, Character);
	Params.AddIgnoredActor(Character);
	if (AActor* Preview = PreviewActor) Params.AddIgnoredActor(Preview);
	if (!World->LineTraceSingleByChannel(DownHit, Backed, Backed - FVector(0.f, 0.f, supportProbeCm), ECC_Pawn, Params)) return false;
	if (DownHit.bStartPenetrating || !DownHit.bBlockingHit) return false;
	OutSupport = DownHit.ImpactPoint;
	OutNormal = DownHit.ImpactNormal.GetSafeNormal();
	return true;
}

bool UForeverPlacementComponent::IsBlocked(const FTransform& ModelTransform) const
{
	AForeverCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	if (!Character || !World || !PreviewLocalBounds.IsValid) return true;
	// 用有朝向的盒查询(斜面/贴墙时世界轴对齐的AABB会把接触误判成重叠)。
	// 每条轴缩进0.5cm当接触余量：物体底面/侧面正好贴住表面时，表面本身不算阻挡。
	FBox Query = PreviewLocalBounds;
	const FVector SafeScale(FMath::Max(PreviewModelScale.X, 0.01), FMath::Max(PreviewModelScale.Y, 0.01), FMath::Max(PreviewModelScale.Z, 0.01));
	const FVector InsetWorld(0.5f, 0.5f, 0.5f);
	const FVector InsetLocal = InsetWorld / SafeScale;
	Query.Min += InsetLocal;
	Query.Max -= InsetLocal;
	if (!Query.IsValid) return false;
	// 不忽略玩家自己：候选位置和玩家胶囊重叠时不能放置，否则摆下的大件会把自己卡住。
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlacementOverlap), false);
	if (AActor* Preview = PreviewActor) Params.AddIgnoredActor(Preview);
	const FVector Center = ModelTransform.TransformPosition(Query.GetCenter());
	return World->OverlapBlockingTestByChannel(Center, ModelTransform.GetRotation(), ECC_Pawn,
		FCollisionShape::MakeBox(Query.GetExtent() * SafeScale), Params);
}

bool UForeverPlacementComponent::EnsurePreviewMaterial()
{
	if (PreviewMaterial) return true;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, kPreviewMaterialPath);
	if (!Base) return false;
	PreviewMaterial = UMaterialInstanceDynamic::Create(Base, this);
	if (!PreviewMaterial) return false;
	SetPreviewMaterialParameters(PreviewMaterial, true);
	return true;
}

void UForeverPlacementComponent::SetPreviewMaterialColor(bool bValid) const
{
	SetPreviewMaterialParameters(PreviewMaterial, bValid);
}

void UForeverPlacementComponent::ApplyPreviewMaterialToActor(AActor* Actor) const
{
	if (!Actor || !PreviewMaterial) return;
	Actor->ForEachComponent<UPrimitiveComponent>(true, [this](UPrimitiveComponent* Component) {
		if (!Component) return;
		const int32 Num = Component->GetNumMaterials();
		for (int32 i = 0; i < Num; i++) Component->SetMaterial(i, PreviewMaterial);
		Component->SetCastShadow(false);
	});
}

bool UForeverPlacementComponent::SpawnPreviewActor(Asset* Asset)
{
	AForeverCharacter* Character = GetCharacter();
	UWorld* World = GetWorld();
	if (!World || !Character || !Asset) return false;
	if (AActor* Old = PreviewActor) Old->Destroy();
	PreviewActor = nullptr;
	FActorSpawnParameters Params;
	Params.Owner = Character;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PreviewActor = ModProp::SpawnActor(World, PreviewModel, FTransform(PreviewRotation, PreviewModelLocation, PreviewModelScale), Params);
	if (!PreviewActor) return false;
	ModProp::MakeVisualOnly(PreviewActor);
	PreviewActor->SetActorTickEnabled(false);
	PreviewActor->ForEachComponent<UActorComponent>(true, [](UActorComponent* Component) {
		if (Component) Component->SetComponentTickEnabled(false);
	});
	ApplyPreviewMaterialToActor(PreviewActor);
	PreviewActor->SetActorHiddenInGame(true);
	return true;
}

bool UForeverPlacementComponent::BeginPlacement(Asset* Asset)
{
	AForeverCharacter* Character = GetCharacter();
	Player* PlayerState = GetPlayer();
	if (!Character || !PlayerState || !Asset || !Asset->IsValid() || Asset->GetCount() != 1) return false;
	const AssetMobility Mobility = Asset->GetMobility();
	if (Mobility != AssetMobility::Object && Mobility != AssetMobility::Fixture) return false;
	if (PlayerState->GetLeftHand() != Asset && PlayerState->GetRightHand() != Asset) return false;
	if (bPlacing && PlacementAsset == Asset) return true;

	CancelAll();
	PlacementAsset = Asset;
	bPlacing = true;
	bAlignToWall = true;
	ManualQuarterTurns = 0;
	bPreviewValid = false;
	bPreviewBlocked = true;
	PreviewModel = AAssetElement::LoadModel(this, Asset->GetAssetPath(), Asset->GetAnimPath());
	PreviewLocalBounds = UModAssetSubsystem::GetLocalBounds(this, PreviewModel);
	if (!PreviewLocalBounds.IsValid || PreviewLocalBounds.GetSize().GetMax() < 0.01f) {
		PreviewLocalBounds = FBox(FVector(-25.f, -25.f, 0.f), FVector(25.f, 25.f, 50.f));
	}
	float SX = 1.f, SY = 1.f, SZ = 1.f;
	Asset->GetMeshScale3(SX, SY, SZ);
	PreviewModelScale = FVector(SX, SY, SZ);
	if (!EnsurePreviewMaterial()) UE_LOG(LogTemp, Warning, TEXT("Placement: failed to load the opaque gray preview material"));
	Character->SetObjectAimCameraActive(true);
	HudText = FString();
	if (!SpawnPreviewActor(Asset)) {
		CancelPlacement();
		return false;
	}
	UpdatePlacementPreview();
	return bPlacing;
}

void UForeverPlacementComponent::CancelPlacement()
{
	if (AActor* Old = PreviewActor) Old->Destroy();
	PreviewActor = nullptr;
	PlacementAsset = nullptr;
	bPlacing = false;
	bPreviewValid = false;
	PreviewModelKey.Empty();
	if (!bPickupHeld) {
		if (AForeverCharacter* Character = GetCharacter()) Character->SetObjectAimCameraActive(false);
		HudText = FString();
	}
}

void UForeverPlacementComponent::HidePreviewActor()
{
	if (AActor* Old = PreviewActor) Old->SetActorHiddenInGame(true);
}

void UForeverPlacementComponent::UpdatePlacementPreview()
{
	AForeverCharacter* Character = GetCharacter();
	Player* PlayerState = GetPlayer();
	Asset* Asset = PlacementAsset;
	if (!Character || !PlayerState || !Asset) { CancelPlacement(); return; }
	if (PlayerState->GetLeftHand() != Asset && PlayerState->GetRightHand() != Asset) { CancelPlacement(); return; }

	FHitResult AimHit;
	if (!TraceCenter(AimHit) || !AimHit.bBlockingHit) {
		bPreviewValid = false;
		bPreviewBlocked = true;
		HidePreviewActor();
		HudText = TEXT("屏幕中心10m内没有命中场景");
		return;
	}

	const FVector HitPoint = AimHit.ImpactPoint;
	const FVector HitNormal = AimHit.ImpactNormal.GetSafeNormal();
	const float BaseYaw = Character->GetControlRotation().Yaw + ManualQuarterTurns * 90.f;
	const FVector BoundsCenter = PreviewLocalBounds.GetCenter();
	FQuat RotationQuat = FQuat::Identity;
	FVector ContactLocal = FVector::ZeroVector;
	bool bHasValidContact = true;

	if (HitNormal.Z > 0.5f) {
		// 地面/台面：底面法线(-Z)与命中法线反向，即物体局部Up对齐命中法线。
		// 先绕自身Up转yaw，再把Up转到交点法线；底面中心正好放在交点上。
		const FQuat YawQuat(FVector::UpVector, FMath::DegreesToRadians(BaseYaw));
		const FQuat AlignQuat = FQuat::FindBetweenNormals(FVector::UpVector, HitNormal);
		RotationQuat = AlignQuat * YawQuat;
		ContactLocal = FVector(BoundsCenter.X, BoundsCenter.Y, PreviewLocalBounds.Min.Z) * PreviewModelScale;
		PreviewModelLocation = HitPoint - RotationQuat.RotateVector(ContactLocal);
		PreviewRotation = RotationQuat.Rotator();
	}
	else {
		const FVector Normal2D = FVector(HitNormal.X, HitNormal.Y, 0.f).GetSafeNormal();
		if (Normal2D.IsNearlyZero()) {
			bHasValidContact = false;
			HudText = TEXT("此表面法向无法判断墙面朝向");
		}
		else if (Asset->IsFixture() && Asset->IsHangable()) {
			// 可悬挂Fixture：不向下找地面，直接按墙面交点悬挂。
			// 选四个侧面中外法线朝墙(-命中法线)、相对当前视角(含R)转角最小的朝向，
			// 然后把该侧面的中心放到墙面交点上。
			const float TowardWallYaw = FMath::RadiansToDegrees(FMath::Atan2(-Normal2D.Y, -Normal2D.X));
			const float SideAngles[4] = { 0.f, 180.f, 90.f, -90.f };
			const FVector SideCenters[4] = {
				FVector(PreviewLocalBounds.Max.X, BoundsCenter.Y, BoundsCenter.Z),
				FVector(PreviewLocalBounds.Min.X, BoundsCenter.Y, BoundsCenter.Z),
				FVector(BoundsCenter.X, PreviewLocalBounds.Max.Y, BoundsCenter.Z),
				FVector(BoundsCenter.X, PreviewLocalBounds.Min.Y, BoundsCenter.Z),
			};
			float ChosenYaw = BaseYaw;
			float BestAbsDiff = TNumericLimits<float>::Max();
			int32 ChosenSide = 0;
			for (int32 i = 0; i < 4; i++) {
				const float CandidateYaw = TowardWallYaw - SideAngles[i];
				const float Diff = FMath::Abs(FRotator::NormalizeAxis(CandidateYaw - BaseYaw));
				if (Diff < BestAbsDiff) { BestAbsDiff = Diff; ChosenYaw = CandidateYaw; ChosenSide = i; }
			}
			PreviewRotation = FRotator(0.f, ChosenYaw, 0.f);
			RotationQuat = PreviewRotation.Quaternion();
			ContactLocal = SideCenters[ChosenSide] * PreviewModelScale;
			PreviewModelLocation = HitPoint - RotationQuat.RotateVector(ContactLocal);
		}
		else {
			// 瞄到的是墙面：物体会落到墙前的地面上，不是在墙面高度上。
			// 从交点外退eps后竖直向下最多2m找地面/物体；找不到就不显示预览。
			FVector Support = FVector::ZeroVector;
			FVector SupportNormal = FVector::UpVector;
			if (!FindSupport(AimHit, Support, SupportNormal)) {
				bHasValidContact = false;
				HudText = TEXT("瞄准墙面时，交点向下2m内没有找到地面或其它物品");
			}
			else {
				float ChosenYaw = BaseYaw;
				if (bAlignToWall) {
					// 四个侧面里选外法线朝墙(-命中法线)、且相对当前视角(含R)转角最小的朝向。
					const float TowardWallYaw = FMath::RadiansToDegrees(FMath::Atan2(-Normal2D.Y, -Normal2D.X));
					const float SideAngles[4] = { 0.f, 180.f, 90.f, -90.f };
					float BestAbsDiff = TNumericLimits<float>::Max();
					for (int32 i = 0; i < 4; i++) {
						const float CandidateYaw = TowardWallYaw - SideAngles[i];
						const float Diff = FMath::Abs(FRotator::NormalizeAxis(CandidateYaw - BaseYaw));
						if (Diff < BestAbsDiff) { BestAbsDiff = Diff; ChosenYaw = CandidateYaw; }
					}
				}
				// 墙面摆放只绕Z轴：这样贴墙的侧面是竖直、真正和墙面平行的。
				const FQuat YawQuat(FVector::UpVector, FMath::DegreesToRadians(ChosenYaw));
				RotationQuat = YawQuat;
				ContactLocal = FVector(BoundsCenter.X, BoundsCenter.Y, PreviewLocalBounds.Min.Z) * PreviewModelScale;
				PreviewModelLocation = Support - RotationQuat.RotateVector(ContactLocal);
				PreviewRotation = RotationQuat.Rotator();

				// 贴墙：沿墙面法线把物体推到墙外侧。这里必须用旋转后的OBB在法线上的精确投影；
				// 用世界轴对齐AABB的Min/Max会在墙不平行坐标轴时多算一截(斜着的墙会凭空留出几十厘米)。
				const FVector EdgeExtent = PreviewLocalBounds.GetExtent() * PreviewModelScale;
				const float ProjectedExtent =
					FMath::Abs(FVector::DotProduct(RotationQuat.GetAxisX(), Normal2D)) * EdgeExtent.X
					+ FMath::Abs(FVector::DotProduct(RotationQuat.GetAxisY(), Normal2D)) * EdgeExtent.Y
					+ FMath::Abs(FVector::DotProduct(RotationQuat.GetAxisZ(), Normal2D)) * EdgeExtent.Z;
				const FVector WorldCenter = PreviewModelLocation
					+ RotationQuat.RotateVector(PreviewLocalBounds.GetCenter() * PreviewModelScale);
				const float WallPlane = HitPoint.X * Normal2D.X + HitPoint.Y * Normal2D.Y;
				const float WorldMinAlongNormal = FVector::DotProduct(WorldCenter, Normal2D) - ProjectedExtent;
				PreviewModelLocation += Normal2D * (WallPlane - WorldMinAlongNormal);
			}
		}
	}

	if (!bHasValidContact) {
		bPreviewValid = false;
		bPreviewBlocked = true;
		HidePreviewActor();
		return;
	}

	const FTransform ModelTransform(RotationQuat, PreviewModelLocation, PreviewModelScale);
	bPreviewBlocked = IsBlocked(ModelTransform);
	bPreviewValid = !bPreviewBlocked;

	if (AActor* Preview = PreviewActor) {
		Preview->SetActorTransform(ModelTransform, false, nullptr, ETeleportType::TeleportPhysics);
		Preview->SetActorHiddenInGame(false);
	}
	SetPreviewMaterialColor(bPreviewValid);

	if (bPreviewBlocked) HudText = TEXT("此处有阻挡，不能放置");
	else HudText = bAlignToWall
		? TEXT("左键 放置    R 旋转90°    X 对齐墙壁：开    Esc 取消")
		: TEXT("左键 放置    R 旋转90°    X 对齐墙壁：关    Esc 取消");
}

FString UForeverPlacementComponent::SidePathForAsset(const Asset* Asset) const
{
	const Player* PlayerState = GetPlayer();
	if (!PlayerState || !Asset) return FString();
	if (PlayerState->GetLeftHand() == Asset) return TEXT("left");
	if (PlayerState->GetRightHand() == Asset) return TEXT("right");
	return FString();
}

void UForeverPlacementComponent::RemoveWorldOwnership(Asset* Asset) const
{
	Player* PlayerState = GetPlayer();
	if (!PlayerState || !Asset) return;
	if (Room* RoomNow = PlayerState->GetCurrentRoom()) {
		auto It = RoomNow->GetAssets().find(Asset->GetName());
		if (It != RoomNow->GetAssets().end() && It->second == Asset) RoomNow->RemoveAsset(Asset->GetName());
	}
	auto It = PlayerState->GetWorldAssets().find(Asset->GetName());
	if (It != PlayerState->GetWorldAssets().end() && It->second.asset == Asset) PlayerState->RemoveWorldAsset(Asset->GetName());
}

void UForeverPlacementComponent::NotifyLoseAsset(Asset* Asset) const
{
	UForeverAssetFrameworkComponent* Framework = GetAssetFramework();
	AForeverFrameworkActor* Actor = Framework ? Cast<AForeverFrameworkActor>(Framework->GetOwner()) : nullptr;
	if (Actor && Actor->GetStoryFramework() && Asset) Actor->GetStoryFramework()->NotifyAssetEvent(Asset, false, "success", nullptr);
}

void UForeverPlacementComponent::ConfirmPlacement()
{
	CORE_BOUNDARY_GUARD_BEGIN("UForeverPlacementComponent::ConfirmPlacement")
	AForeverCharacter* Character = GetCharacter();
	Player* PlayerState = GetPlayer();
	Asset* Asset = PlacementAsset;
	UForeverAssetFrameworkComponent* Framework = GetAssetFramework();
	if (!bPlacing || !Character || !PlayerState || !Asset || !Framework) { CancelPlacement(); return; }
	if (!bPreviewValid) return;
	if (PlayerState->GetLeftHand() != Asset && PlayerState->GetRightHand() != Asset) { CancelPlacement(); return; }

	const FString SidePath = SidePathForAsset(Asset);
	if (SidePath.IsEmpty()) { CancelPlacement(); return; }
	const AssetGround OldGround = Asset->GetGround();
	const FVector ModelLocation = PreviewModelLocation;
	const FRotator Rotation = PreviewRotation;
	AssetGround Ground;
	Ground.x = ModelLocation.X / MapGeometry::kMapUnitCm;
	Ground.y = ModelLocation.Y / MapGeometry::kMapUnitCm;
	Ground.z = ModelLocation.Z / MapGeometry::kMapUnitCm;
	Ground.pitch = Rotation.Pitch;
	Ground.yaw = Rotation.Yaw;
	Ground.roll = Rotation.Roll;
	Ground.restOnBottom = false;

	if (PlayerState->RemoveByPath(TCHAR_TO_UTF8(*SidePath)) != Asset) return;
	Room* RoomNow = PlayerState->GetCurrentRoom();
	bool bOwned = false;
	if (RoomNow) {
		Asset->SetGround(Ground);
		bOwned = RoomNow->AddAsset(Asset);
	} else {
		bOwned = PlayerState->AddWorldAsset(Asset, Ground);
	}
	if (!bOwned) {
		Asset->SetGround(OldGround);
		PlayerState->AddByPath(TCHAR_TO_UTF8(*SidePath), Asset);
		return;
	}

	AAssetElement* Spawned = Framework->SpawnWorldAsset(Asset, ModelLocation, Rotation);
	if (!Spawned) {
		Framework->DestroyWorldAsset(Asset);
		RemoveWorldOwnership(Asset);
		Asset->SetGround(OldGround);
		PlayerState->AddByPath(TCHAR_TO_UTF8(*SidePath), Asset);
		return;
	}
	NotifyLoseAsset(Asset);
	CancelPlacement();
	CORE_BOUNDARY_GUARD_END
}

void UForeverPlacementComponent::RotatePlacement()
{
	CORE_BOUNDARY_GUARD_BEGIN("UForeverPlacementComponent::RotatePlacement")
	if (!bPlacing) return;
	ManualQuarterTurns = (ManualQuarterTurns + 1) % 4;
	UpdatePlacementPreview();
	CORE_BOUNDARY_GUARD_END
}

void UForeverPlacementComponent::ToggleWallAlignment()
{
	CORE_BOUNDARY_GUARD_BEGIN("UForeverPlacementComponent::ToggleWallAlignment")
	if (!bPlacing) return;
	bAlignToWall = !bAlignToWall;
	UpdatePlacementPreview();
	CORE_BOUNDARY_GUARD_END
}

AAssetElement* UForeverPlacementComponent::FindPickupTarget(FHitResult& OutHit) const
{
	Player* PlayerState = GetPlayer();
	if (!PlayerState) return nullptr;
	if (!TraceCenter(OutHit)) return nullptr;
	AAssetElement* Element = Cast<AAssetElement>(OutHit.GetActor());
	// Actor/骨骼网格Fixture的阻挡碰撞在视觉子Actor上，被射线打中的Actor不等于外层AAssetElement。
	// 沿AttachParent往上找到拥有Asset的AAssetElement。
	for (AActor* HitOwner = OutHit.GetActor(); !Element && HitOwner; HitOwner = HitOwner->GetAttachParentActor()) {
		Element = Cast<AAssetElement>(HitOwner->GetAttachParentActor());
	}
	Asset* Asset = Element ? Element->GetAsset() : nullptr;
	if (!Asset || Asset->GetCount() <= 0) return nullptr;
	const AssetMobility Mobility = Asset->GetMobility();
	if (Mobility != AssetMobility::Object && Mobility != AssetMobility::Fixture) return nullptr;
	// E只能从当前房间根或worldAssets根拿；子容器里的没有独立场景实体。
	bool bFound = false;
	if (Room* RoomNow = PlayerState->GetCurrentRoom()) {
		auto It = RoomNow->GetAssets().find(Asset->GetName());
		bFound = It != RoomNow->GetAssets().end() && It->second == Asset;
	}
	if (!bFound) {
		auto It = PlayerState->GetWorldAssets().find(Asset->GetName());
		bFound = It != PlayerState->GetWorldAssets().end() && It->second.asset == Asset;
	}
	return bFound ? Element : nullptr;
}

void UForeverPlacementComponent::ApplyHighlight(AActor* Actor)
{
	if (!Actor || !PreviewMaterial) return;
	RestoreHighlightedMaterials();
	Actor->ForEachComponent<UPrimitiveComponent>(true, [this](UPrimitiveComponent* Component) {
		if (!Component) return;
		HighlightComponents.Add(Component);
		const int32 Num = Component->GetNumMaterials();
		HighlightMaterialCounts.Add(Num);
		for (int32 i = 0; i < Num; i++) {
			HighlightOriginalMaterials.Add(Component->GetMaterial(i));
			Component->SetMaterial(i, PreviewMaterial);
		}
	});
}

void UForeverPlacementComponent::RestoreHighlightedMaterials()
{
	int32 MaterialIndex = 0;
	for (int32 ComponentIndex = 0; ComponentIndex < HighlightComponents.Num(); ComponentIndex++) {
		UPrimitiveComponent* Component = HighlightComponents[ComponentIndex];
		const int32 Count = HighlightMaterialCounts.IsValidIndex(ComponentIndex) ? HighlightMaterialCounts[ComponentIndex] : 0;
		if (IsValid(Component)) {
			for (int32 i = 0; i < Count && HighlightOriginalMaterials.IsValidIndex(MaterialIndex + i); i++) {
				Component->SetMaterial(i, HighlightOriginalMaterials[MaterialIndex + i]);
			}
		}
		MaterialIndex += Count;
	}
	HighlightComponents.Reset();
	HighlightOriginalMaterials.Reset();
	HighlightMaterialCounts.Reset();
}

void UForeverPlacementComponent::ClearPickupHighlight()
{
	RestoreHighlightedMaterials();
	HighlightActor = nullptr;
	PickupAsset = nullptr;
}

void UForeverPlacementComponent::UpdatePickupHighlight()
{
	FHitResult Hit;
	AAssetElement* Element = FindPickupTarget(Hit);
	Asset* Asset = Element ? Element->GetAsset() : nullptr;
	if (!Asset) {
		ClearPickupHighlight();
		HudText = TEXT("按住 E 对准10m内的普通物品或固定物品，松开拿起");
		return;
	}
	if (PickupAsset != Asset || HighlightActor != Element) {
		ClearPickupHighlight();
		PickupAsset = Asset;
		HighlightActor = Element;
		if (EnsurePreviewMaterial()) {
			SetPreviewMaterialColor(true);
			ApplyHighlight(Element);
		}
	}
	HudText = FString::Printf(TEXT("松开 E 拿起：%s"), UTF8_TO_TCHAR(Asset->GetDisplayName().c_str()));
}

void UForeverPlacementComponent::PickupPressed()
{
	CORE_BOUNDARY_GUARD_BEGIN("UForeverPlacementComponent::PickupPressed")
	if (bPlacing || bPickupHeld) return;
	AForeverCharacter* Character = GetCharacter();
	Player* PlayerState = GetPlayer();
	if (!Character || !PlayerState || Character->IsInDeathPresentation()) return;
	bPickupHeld = true;
	EnsurePreviewMaterial();
	SetPreviewMaterialColor(true);
	Character->SetObjectAimCameraActive(true);
	HudText.Reset();
	UpdatePickupHighlight();
	CORE_BOUNDARY_GUARD_END
}

void UForeverPlacementComponent::EndPickupAim()
{
	ClearPickupHighlight();
	bPickupHeld = false;
	if (!bPlacing) {
		if (AForeverCharacter* Character = GetCharacter()) Character->SetObjectAimCameraActive(false);
		HudText = FString();
	}
}

bool UForeverPlacementComponent::TryTakeCurrentTarget()
{
	AForeverCharacter* Character = GetCharacter();
	Player* PlayerState = GetPlayer();
	UForeverAssetFrameworkComponent* Framework = GetAssetFramework();
	if (!Character || !PlayerState || !Framework) return false;
	FHitResult Hit;
	AAssetElement* Element = FindPickupTarget(Hit);
	Asset* Asset = Element ? Element->GetAsset() : nullptr;
	if (!Asset) return false;

	EInvZone DestZone = EInvZone::RightHand;
	if (Asset->IsTwoHanded()) {
		if (PlayerState->GetLeftHand() || PlayerState->GetRightHand()) {
			HudText = TEXT("这件东西要两只手都空着才能拿");
			return false;
		}
	} else if (!PlayerState->GetRightHand()) {
		DestZone = EInvZone::RightHand;
	} else if (!PlayerState->GetLeftHand()) {
		DestZone = EInvZone::LeftHand;
	} else {
		HudText = TEXT("两只手都没空，拿不起来");
		return false;
	}

	FInvSource Source;
	Source.assetName = UTF8_TO_TCHAR(Asset->GetName().c_str());
	if (!PlayerState->GetWorldAssets().count(Asset->GetName())) Source.zone = EInvZone::Room;
	else Source.zone = EInvZone::Nearby;
	FInvDest Dest;
	Dest.zone = DestZone;
	FString Error;
	const bool bTaken = InventoryTransfer::Transfer(PlayerState, Framework, Element->GetActorLocation(), Source, Dest, false, Error);
	if (!bTaken && !Error.IsEmpty()) HudText = Error;
	return bTaken;
}

void UForeverPlacementComponent::PickupReleased()
{
	CORE_BOUNDARY_GUARD_BEGIN("UForeverPlacementComponent::PickupReleased")
	if (!bPickupHeld) return;
	// 先把临时换上的材质还原再结算；成功拾取会当场销毁原来的场景物体。
	ClearPickupHighlight();
	TryTakeCurrentTarget();
	EndPickupAim();
	CORE_BOUNDARY_GUARD_END
}

void UForeverPlacementComponent::CancelAll()
{
	if (bPlacing) CancelPlacement();
	if (bPickupHeld) EndPickupAim();
	if (AActor* Old = PreviewActor) { Old->Destroy(); PreviewActor = nullptr; }
	RestoreHighlightedMaterials();
	HighlightActor = nullptr;
	PickupAsset = nullptr;
	if (AForeverCharacter* Character = GetCharacter()) Character->SetObjectAimCameraActive(false);
}

void UForeverPlacementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CoreGuard::RunBoundary(TEXT("UForeverPlacementComponent::TickComponent"), [this]() {
		if (!bPlacing && !bPickupHeld) {
			HudText.Reset();
			return;
		}
		AForeverCharacter* Character = GetCharacter();
		Player* PlayerState = GetPlayer();
		if (!Character || !PlayerState || Character->IsInDeathPresentation() || !Cast<APlayerController>(Character->GetController())) {
			CancelAll();
			return;
		}
		if (UForeverUISubsystem* UI = UForeverUISubsystem::Get(this)) {
			if (UI->HasPanels()) { CancelAll(); return; }
		}
		if (bPlacing) UpdatePlacementPreview();
		else UpdatePickupHighlight();
	});
}
