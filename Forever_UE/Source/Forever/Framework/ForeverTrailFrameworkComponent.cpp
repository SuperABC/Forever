#include "Framework/ForeverTrailFrameworkComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/App.h"

#include "Element/CitizenElement.h"
#include "Element/VehicleElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"

// 印章贴图由Tools/Internal/Weather/make_weather_textures.py生成、build_weather_assets.py导入。
#define TRAIL_FOOT_TEXTURE_PATH "/Game/Asset/Core/Effects/Weather/Texture/T_TrailFoot.T_TrailFoot"
#define TRAIL_TYRE_TEXTURE_PATH "/Game/Asset/Core/Effects/Weather/Texture/T_TrailTyre.T_TrailTyre"
#define TRAIL_WHITE_TEXTURE_PATH "/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"

namespace ForeverTrailDetail {
	constexpr float kTrailFadeInterval = 1.f;     // 每隔这么久(秒)整张图淡一次
	constexpr float kTrailJump = 300.f;           // 一帧里挪了超过这么远(cm)算瞬移，不连成痕迹
	constexpr int32 kTrailMaxStepsPerFrame = 6;   // 一个人一帧最多盖几个脚印(调试用的飞奔速度下不至于刷爆)
}

UForeverTrailFrameworkComponent::UForeverTrailFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	// 人和车这一帧的位置定下来之后再记。
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UForeverTrailFrameworkComponent::EnsureTargets() {
	if (bGenerated) return;
	bGenerated = true;
	// 无画面运行(-nullrhi，自动化测试)不建。
	if (!FApp::CanEverRender()) return;
	footTexture = LoadObject<UTexture2D>(nullptr, TEXT(TRAIL_FOOT_TEXTURE_PATH));
	tyreTexture = LoadObject<UTexture2D>(nullptr, TEXT(TRAIL_TYRE_TEXTURE_PATH));
	whiteTexture = LoadObject<UTexture2D>(nullptr, TEXT(TRAIL_WHITE_TEXTURE_PATH));
	if (!footTexture || !tyreTexture || !whiteTexture) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverTrailFrameworkComponent: stamp textures under /Game/Asset/Core/Effects/Weather/Texture are missing (run Tools/Internal/Weather/build_weather_assets.py), footprints and tyre tracks are skipped."));
		return;
	}
	const int32 resolution = FMath::Clamp(trailResolution, 256, 4096);
	const int32 count = FMath::Clamp(trailLevels, 1, kMaxLevels);
	for (int32 level = 0; level < count; level++) {
		UTextureRenderTarget2D* target = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		target->RenderTargetFormat = RTF_RG16f; // 16位浮点：整张图一遍遍乘衰减系数，8位会卡在某个小数上淡不干净
		target->ClearColor = FLinearColor::Black;
		target->bAutoGenerateMips = false;
		target->AddressX = TA_Wrap;             // 按世界坐标回绕
		target->AddressY = TA_Wrap;
		target->Filter = TF_Bilinear;
		target->bForceLinearGamma = true;       // 存的是数据：画进去的数不能被当成颜色做伽马
		target->InitAutoFormat(resolution, resolution);
		target->UpdateResourceImmediate(true);
		trailTargets.Add(target);
	}
	levels.SetNum(count);
}

int32 UForeverTrailFrameworkComponent::GetResolution() const {
	return trailTargets.Num() > 0 && trailTargets[0] ? trailTargets[0]->SizeX : 0;
}

void UForeverTrailFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	using namespace ForeverTrailDetail;
	EnsureTargets();
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (trailTargets.Num() == 0 || !camera) return;
	const FVector cameraLocation = camera->GetCameraLocation();

	GatherFootprints(DeltaTime, cameraLocation);
	GatherTyreTracks(cameraLocation);

	// 每张图隔一小会儿整张淡一次：lifetime秒后剩下不到2%。
	float fade = 1.f;
	fadeTimer += DeltaTime;
	if (fadeTimer >= kTrailFadeInterval) {
		fade = FMath::Exp(-4.f * fadeTimer / lifetime);
		fadeTimer = 0.f;
	}
	// 每一级各有各的窗口，都跟着相机挪；印子落在哪几级的窗口里就画进哪几级。
	// 从最粗的一级画起：细一级的窗口新盖到的地方要从粗一级的图里把那块内容拷过来(见Draw)，得等粗一级这一帧画完。
	TArray<FIntRect> fresh;
	for (int32 level = trailTargets.Num() - 1; level >= 0; level--) {
		fresh.Reset();
		ScrollWindow(level, cameraLocation, fresh);
		Draw(level, fresh, fade);
	}
	pending.Reset();

	// 已经销毁的人和车从表里清掉。
	pruneTimer += DeltaTime;
	if (pruneTimer > 5.f) {
		pruneTimer = 0.f;
		for (auto it = walkers.CreateIterator(); it; ++it) if (!it.Key().IsValid()) it.RemoveCurrent();
		for (auto it = vehicles.CreateIterator(); it; ++it) if (!it.Key().IsValid()) it.RemoveCurrent();
	}
}

void UForeverTrailFrameworkComponent::ScrollWindow(int32 level, const FVector& cameraLocation, TArray<FIntRect>& outFresh) {
	FIntPoint& windowCell = levels[level].windowCell;
	FVector2D& windowCenter = levels[level].windowCenter;
	bool& bWindowValid = levels[level].bWindowValid;
	const int32 pixels = trailTargets[level]->SizeX;
	const int32 half = pixels / 2;
	const double cell = GetWorldSize(level) / pixels;
	const FIntPoint cameraCell(FMath::FloorToInt32(cameraLocation.X / cell), FMath::FloorToInt32(cameraLocation.Y / cell));
	// 窗口盖住的格子是[中心-一半, 中心+一半)。
	const FIntRect whole(cameraCell.X - half, cameraCell.Y - half, cameraCell.X + half, cameraCell.Y + half);
	if (!bWindowValid) {
		bWindowValid = true;
		windowCell = cameraCell;
		windowCenter = FVector2D(cameraCell.X * cell, cameraCell.Y * cell);
		outFresh.Add(whole);
		return;
	}
	// 相机离窗口中心不到windowMargin就不动。
	const int32 marginCells = FMath::Max(FMath::FloorToInt32(windowMargin / cell), 1);
	const FIntPoint delta = cameraCell - windowCell;
	if (FMath::Abs(delta.X) < marginCells && FMath::Abs(delta.Y) < marginCells) return;

	if (FMath::Abs(delta.X) >= pixels || FMath::Abs(delta.Y) >= pixels) {
		outFresh.Add(whole);
	}
	else {
		// 挪了以后新盖到的那几列、几行(两条在角上重叠一块，无妨)。贴图里这些位置存的还是一个周期以外的旧痕迹。
		if (delta.X > 0) outFresh.Add(FIntRect(windowCell.X + half, whole.Min.Y, whole.Max.X, whole.Max.Y));
		else if (delta.X < 0) outFresh.Add(FIntRect(whole.Min.X, whole.Min.Y, windowCell.X - half, whole.Max.Y));
		if (delta.Y > 0) outFresh.Add(FIntRect(whole.Min.X, windowCell.Y + half, whole.Max.X, whole.Max.Y));
		else if (delta.Y < 0) outFresh.Add(FIntRect(whole.Min.X, whole.Min.Y, whole.Max.X, windowCell.Y - half));
	}
	windowCell = cameraCell;
	windowCenter = FVector2D(cameraCell.X * cell, cameraCell.Y * cell);
}

void UForeverTrailFrameworkComponent::GatherFootprints(float deltaTime, const FVector& cameraLocation) {
	using namespace ForeverTrailDetail;
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	const UForeverPopulaceFrameworkComponent* populace = frameworkActor ? frameworkActor->GetPopulaceFramework() : nullptr;
	if (!populace || deltaTime <= 1.0e-4f) return;
	const float reachSquared = stampDistance * stampDistance;
	populace->ForEachActiveCitizen([&](ACitizenElement* citizen) {
		if (!citizen) return;
		FWalker& walker = walkers.FindOrAdd(citizen);
		const UCapsuleComponent* capsule = citizen->GetCapsuleComponent();
		const UCharacterMovementComponent* movement = citizen->GetCharacterMovement();
		const FVector feet = citizen->GetActorLocation() - FVector(0.0, 0.0, capsule ? capsule->GetScaledCapsuleHalfHeight() : 0.f);
		// 在地面上走着的才留脚印：坐在车里(隐藏)、游泳、倒地、站着不动的都不算。屏幕外的人隔几帧才挪一次，按挪的那一段补上。
		const bool bWalking = !citizen->IsHidden() && movement && movement->IsMovingOnGround()
			&& FVector::DistSquared2D(feet, cameraLocation) < reachSquared;
		if (!bWalking || !walker.bValid || FVector::DistSquared(feet, walker.last) > kTrailJump * kTrailJump) {
			walker.last = feet;
			walker.bValid = bWalking;
			return;
		}
		const FVector delta = feet - walker.last;
		const float distance = (float)delta.Size2D();
		if (distance < 0.5f) return;
		const FVector direction = FVector(delta.X, delta.Y, 0.0) / distance;
		const float scale = (float)citizen->GetActorScale3D().X;
		// 步长跟速度走：慢走58厘米一步，跑起来到1.2米；再乘身高。
		const float speed = (float)citizen->GetVelocity().Size2D();
		const float step = FMath::Clamp(stepLength + (speed - 150.f) * 0.14f, stepLength, runStepLength) * scale;
		walker.travelled += distance;
		const float yaw = FMath::RadiansToDegrees(FMath::Atan2(direction.Y, direction.X));
		const FVector side(-direction.Y, direction.X, 0.0);
		int32 emitted = 0;
		while (walker.travelled >= step && emitted < kTrailMaxStepsPerFrame) {
			walker.travelled -= step;
			// 这一步落在这一段路上的哪里：从这一帧的位置往回退walker.travelled。
			const FVector at = feet - direction * FMath::Min(walker.travelled, distance) + side * ((walker.bLeft ? -1.f : 1.f) * footSpread * scale);
			FStamp& stamp = pending.AddDefaulted_GetRef();
			stamp.center = FVector2D(at.X, at.Y);
			stamp.size = FVector2D(footWidth, footLength) * scale;
			stamp.yaw = yaw;
			stamp.depth = footDepth;
			stamp.height = (float)feet.Z;
			walker.bLeft = !walker.bLeft;
			emitted++;
			footprintCount++;
		}
		if (walker.travelled >= step) walker.travelled = FMath::Fmod(walker.travelled, step);
		walker.last = feet;
	});
}

void UForeverTrailFrameworkComponent::GatherTyreTracks(const FVector& cameraLocation) {
	using namespace ForeverTrailDetail;
	UWorld* world = GetWorld();
	if (!world) return;
	const float reachSquared = stampDistance * stampDistance;
	for (TActorIterator<AVehicleElement> it(world); it; ++it) {
		AVehicleElement* vehicle = *it;
		// 路面上跑的四轮车才留车辙：火车(只走运动学、没有轮子设置)、船、飞机不留。远处运动学的车照样算，轮子位置按车身摆。
		const UChaosWheeledVehicleMovementComponent* movement = vehicle->GetVehicleMovement();
		const USkeletalMeshComponent* mesh = vehicle->GetCarMesh();
		if (!movement || !mesh || vehicle->bKinematicOnly || !vehicle->IsRoadVehicle() || movement->WheelSetups.Num() < 4) continue;
		FWheels& wheels = vehicles.FindOrAdd(vehicle);
		if (vehicle->IsHidden() || FVector::DistSquared2D(vehicle->GetActorLocation(), cameraLocation) > reachSquared) {
			wheels.bValid = false;
			continue;
		}
		// 轮子骨骼找不到(只给了网格、没按车型配轮子的车)：不留。
		bool bWheelBones = true;
		for (int32 i = 0; i < 4; i++) bWheelBones &= mesh->GetBoneIndex(movement->WheelSetups[i].BoneName) != INDEX_NONE;
		if (!bWheelBones) {
			wheels.bValid = false;
			continue;
		}
		const FVector up = vehicle->GetActorUpVector();
		const float scale = (float)vehicle->GetActorScale3D().X;
		FVector contacts[4];
		for (int32 i = 0; i < 4; i++) {
			const FChaosWheelSetup& setup = movement->WheelSetups[i];
			float radius = vehicle->wheelRadius;
			if (radius <= 0.f) {
				const UChaosVehicleWheel* wheelDefaults = setup.WheelClass ? setup.WheelClass->GetDefaultObject<UChaosVehicleWheel>() : nullptr;
				radius = wheelDefaults ? wheelDefaults->WheelRadius : 35.f;
			}
			// 触地点=轮子骨骼的位置往车身下方退一个轮半径。
			contacts[i] = mesh->GetBoneLocation(setup.BoneName) - up * radius * scale;
		}
		if (wheels.bValid) {
			for (int32 i = 0; i < 4; i++) {
				const FVector delta = contacts[i] - wheels.last[i];
				const float distance = (float)delta.Size2D();
				if (distance < 3.f) continue;       // 没怎么动：这一段先攒着
				if (distance > kTrailJump) {        // 瞬移
					wheels.last[i] = contacts[i];
					continue;
				}
				const FVector middle = (contacts[i] + wheels.last[i]) * 0.5;
				FStamp& stamp = pending.AddDefaulted_GetRef();
				stamp.center = FVector2D(middle.X, middle.Y);
				stamp.size = FVector2D(tyreWidth * scale, distance + 4.f); // 前后各多出2厘米，段和段之间不留缝
				stamp.yaw = FMath::RadiansToDegrees(FMath::Atan2(delta.Y, delta.X));
				stamp.depth = tyreDepth;
				stamp.height = (float)middle.Z;
				stamp.bTyre = true;
				wheels.last[i] = contacts[i];
				tyreSegmentCount++;
			}
		}
		else {
			for (int32 i = 0; i < 4; i++) wheels.last[i] = contacts[i];
			wheels.bValid = true;
		}
	}
}

void UForeverTrailFrameworkComponent::Draw(int32 level, const TArray<FIntRect>& fresh, float fade) {
	UTextureRenderTarget2D* target = trailTargets[level];
	const double pixels = target->SizeX;
	const double worldSize = GetWorldSize(level);
	const double scale = pixels / worldSize; // 世界厘米 -> 贴图像素
	// 落在这一级窗口里的印子才画：窗口外的画进去会回绕到窗口里别的地方。印子每个方向至少占2个像素——再小的话可能一个像素中心都盖不到
	// (粗的几级里脚印宽不到2个像素，车慢慢挪时的一小段车辙也是)，印子就漏了。
	struct FPlaced { const FStamp* stamp; FVector2D size; };
	TArray<FPlaced, TInlineAllocator<64>> placed;
	const FVector2D windowCenter = levels[level].windowCenter;
	for (const FStamp& stamp : pending) {
		const FVector2D size = FVector2D::Max(stamp.size * scale, FVector2D(2.0, 2.0));
		const double limit = worldSize * 0.5 - size.Size() * 0.5 / scale;
		if (FMath::Abs(stamp.center.X - windowCenter.X) > limit || FMath::Abs(stamp.center.Y - windowCenter.Y) > limit) continue;
		placed.Add({ &stamp, size });
	}
	if (fresh.Num() == 0 && placed.Num() == 0 && fade >= 1.f) return;

	UCanvas* canvas = nullptr;
	FVector2D canvasSize;
	FDrawToRenderTargetContext context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, target, canvas, canvasSize, context);
	if (canvas) {
		// 整张图的深度(R)乘一个小于1的数，高度(G)不动。(先淡再填新盖到的地方：填进来的内容在粗一级里这一帧已经淡过了。)
		if (fade < 1.f) {
			canvas->K2_DrawTexture(whiteTexture, FVector2D(0.0, 0.0), FVector2D(pixels, pixels), FVector2D(0.0, 0.0), FVector2D(1.0, 1.0), FLinearColor(fade, 1.f, 1.f, 1.f), BLEND_Modulate);
		}
		// 窗口新盖到的地方：贴图里这些位置存的还是一个周期以外的旧痕迹，得换掉。
		// 最粗的一级没有来源，清零。别的级从粗一级的图里把同一块地方拷过来(放大一倍)——那里的痕迹是它还在这一级的窗口外时留下的，只进了粗的几级；
		// 清零的话，使用者在这儿优先读细的一级，读到一片空白：车在前面走、人在后面跟，车辙会跟着细一级的窗口一截一截地消失(2026-12-23 出过)。
		// 世界格子编号对边长取模就是贴图像素；一块区域跨过贴图边就拆开画(横竖各至多两段)，拆开后每一段在贴图里和在世界里都是连着的。
		// 粗一级的格子是这一级的两倍大、同样从世界原点排起：这一级第c格在粗一级贴图里的坐标是c/(2×边长)，寻址是重复，取小数部分就行。
		UTextureRenderTarget2D* coarser = trailTargets.IsValidIndex(level + 1) && levels[level + 1].bWindowValid ? trailTargets[level + 1].Get() : nullptr;
		const int32 side = target->SizeX;
		for (const FIntRect& cells : fresh) {
			for (int32 x = cells.Min.X; x < cells.Max.X; ) {
				const int32 pixelX = ((x % side) + side) % side;
				const int32 width = FMath::Min(cells.Max.X - x, side - pixelX);
				for (int32 y = cells.Min.Y; y < cells.Max.Y; ) {
					const int32 pixelY = ((y % side) + side) % side;
					const int32 height = FMath::Min(cells.Max.Y - y, side - pixelY);
					if (coarser) {
						canvas->K2_DrawTexture(coarser, FVector2D(pixelX, pixelY), FVector2D(width, height),
							FVector2D(FMath::Frac(x / (2.0 * side)), FMath::Frac(y / (2.0 * side))), FVector2D(width / (2.0 * side), height / (2.0 * side)),
							FLinearColor::White, BLEND_Opaque);
					}
					else {
						canvas->K2_DrawTexture(whiteTexture, FVector2D(pixelX, pixelY), FVector2D(width, height), FVector2D(0.0, 0.0), FVector2D(1.0, 1.0), FLinearColor(0.f, 0.f, 0.f, 1.f), BLEND_Opaque);
					}
					y += height;
				}
				x += width;
			}
		}
		// 盖印：印章贴图R=形状、G全1，颜色乘上去就是(深度×形状, 高度)，不透明地盖上去——新印子整块顶掉底下的旧印子。
		// (不用半透明混合：那样印子软边上的高度会被旧值带偏，材质里按高度一比就把软边裁掉了。)
		// 贴图坐标=世界坐标/边长，x对世界X、y对世界Y；印章的"上"(贴图y小的一头)是行进方向，所以转(行进方向的偏航+90度)。
		// 印子跨过贴图边时在另一头再画一份。
		for (const FPlaced& item : placed) {
			const FStamp& stamp = *item.stamp;
			const FVector2D size = item.size;
			const double reach = size.Size() * 0.5;
			FVector2D center(FMath::Fmod(stamp.center.X * scale, pixels), FMath::Fmod(stamp.center.Y * scale, pixels));
			if (center.X < 0.0) center.X += pixels;
			if (center.Y < 0.0) center.Y += pixels;
			const float heightFraction = FMath::Frac(stamp.height / kHeightWrap);
			const FLinearColor color(stamp.depth, heightFraction, 0.f, 1.f);
			UTexture* texture = stamp.bTyre ? tyreTexture : footTexture;
			for (int32 wrapX = -1; wrapX <= 1; wrapX++) {
				for (int32 wrapY = -1; wrapY <= 1; wrapY++) {
					const FVector2D at(center.X + wrapX * pixels, center.Y + wrapY * pixels);
					if (at.X + reach < 0.0 || at.X - reach > pixels || at.Y + reach < 0.0 || at.Y - reach > pixels) continue;
					canvas->K2_DrawTexture(texture, at - size * 0.5, size, FVector2D(0.0, 0.0), FVector2D(1.0, 1.0), color, BLEND_Opaque, stamp.yaw + 90.f, FVector2D(0.5, 0.5));
				}
			}
		}
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, context);
}

void UForeverTrailFrameworkComponent::StampTest() {
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (trailTargets.Num() == 0 || !camera) return;
	const FVector cameraLocation = camera->GetCameraLocation();
	FVector forward = camera->GetCameraRotation().Vector();
	forward.Z = 0.0;
	forward = forward.GetSafeNormal(1.0e-4, FVector::ForwardVector);
	const FVector right(-forward.Y, forward.X, 0.0);
	const float yaw = FMath::RadiansToDegrees(FMath::Atan2(forward.Y, forward.X));
	// 相机前面每个落点往下打一条射线找地面。
	auto ground = [&](const FVector& at, float& outHeight) {
		FHitResult hit;
		FCollisionQueryParams params(SCENE_QUERY_STAT(TrailTest), false);
		if (!world->LineTraceSingleByChannel(hit, at + FVector(0.0, 0.0, 300.0), at - FVector(0.0, 0.0, 3000.0), ECC_Visibility, params)) return false;
		outHeight = (float)hit.ImpactPoint.Z;
		return true;
	};
	TArray<FStamp> stamps;
	// 一串脚印：从前方2米走到9米。
	bool bLeft = false;
	for (float along = 200.f; along < 900.f; along += stepLength) {
		const FVector at = cameraLocation + forward * along + right * ((bLeft ? -1.f : 1.f) * footSpread - 120.f);
		FStamp stamp;
		if (ground(at, stamp.height)) {
			stamp.center = FVector2D(at.X, at.Y);
			stamp.size = FVector2D(footWidth, footLength);
			stamp.yaw = yaw;
			stamp.depth = footDepth;
			stamps.Add(stamp);
		}
		bLeft = !bLeft;
	}
	// 两道车辙：轮距1.6米，从前方2米到9米。
	for (float along = 200.f; along < 900.f; along += 25.f) {
		for (const float offset : { 60.f, 220.f }) {
			const FVector at = cameraLocation + forward * along + right * offset;
			FStamp stamp;
			if (!ground(at, stamp.height)) continue;
			stamp.center = FVector2D(at.X, at.Y);
			stamp.size = FVector2D(tyreWidth, 29.f);
			stamp.yaw = yaw;
			stamp.depth = tyreDepth;
			stamp.bTyre = true;
			stamps.Add(stamp);
		}
	}
	pending = MoveTemp(stamps);
	for (int32 level = 0; level < trailTargets.Num(); level++) {
		if (levels[level].bWindowValid) Draw(level, TArray<FIntRect>(), 1.f);
	}
	UE_LOG(LogTemp, Display, TEXT("Trail: stamped %d test marks in front of the camera"), pending.Num());
	pending.Reset();
}

void UForeverTrailFrameworkComponent::LogInfo() const {
	int32 walking = 0, rolling = 0;
	for (const auto& pair : walkers) if (pair.Key.IsValid() && pair.Value.bValid) walking++;
	for (const auto& pair : vehicles) if (pair.Key.IsValid() && pair.Value.bValid) rolling++;
	FString targets = trailTargets.Num() > 0 ? FString::Printf(TEXT("%d levels of %dx%d over"), trailTargets.Num(), GetResolution(), GetResolution()) : FString(TEXT("none"));
	for (int32 level = 0; level < trailTargets.Num(); level++) targets += FString::Printf(TEXT(" %.0f"), GetWorldSize(level));
	const FVector2D center = GetWindowCenter(0);
	UE_LOG(LogTemp, Display, TEXT("Trail: targets %s cm, finest window centre (%.0f, %.0f), lifetime %.0f s; tracking %d walkers (of %d citizens) and %d vehicles (of %d); %lld footprints and %lld tyre segments stamped so far"),
		*targets, center.X, center.Y, lifetime, walking, walkers.Num(), rolling, vehicles.Num(), footprintCount, tyreSegmentCount);
}

namespace {
	// Forever.TrailInfo：正在跟踪多少人和车、累计盖了多少印子。
	FAutoConsoleCommandWithWorldAndArgs GTrailInfoCommand(
		TEXT("Forever.TrailInfo"),
		TEXT("Log how many walkers and vehicles the ground trail map is tracking and how many marks it has stamped"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				if (const UForeverTrailFrameworkComponent* trail = it->FindComponentByClass<UForeverTrailFrameworkComponent>()) {
					trail->LogInfo();
					return;
				}
			}
		}));

	// Forever.TrailTest：在相机前的地面上盖一串脚印和两道车辙，看雪地等使用者把它们显示成什么样。
	FAutoConsoleCommandWithWorldAndArgs GTrailTestCommand(
		TEXT("Forever.TrailTest"),
		TEXT("Stamp a row of footprints and two tyre tracks on the ground in front of the camera"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				if (UForeverTrailFrameworkComponent* trail = it->FindComponentByClass<UForeverTrailFrameworkComponent>()) {
					trail->StampTest();
					return;
				}
			}
		}));
}
