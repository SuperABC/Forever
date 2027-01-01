#include "Framework/ForeverSplashFrameworkComponent.h"
#include "Framework/CoreGuard.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

#include "Element/AssetElement.h"
#include "Element/CitizenElement.h"
#include "Element/VehicleElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverRippleFrameworkComponent.h"
#include "Water/WaterQuery.h"

// 粒子由Tools/Internal/WaterSplash/build_splash_assets.py生成，声音由Tools/Internal/SoundGen/soundgen.py合成、import_sounds.py导入。
#define SPLASH_EFFECT_PATH "/Game/Asset/Core/Effects/Water/%s.%s"
#define SPLASH_SOUND_PATH "/Game/Asset/Core/Sound/%s_%d.%s_%d"
#define SPLASH_LOOP_PATH "/Game/Asset/Core/Sound/%s.%s"

namespace ForeverSplashDetail {
	constexpr float kSplashJump = 300.f;         // 一帧里挪了超过这么远(cm)算瞬移，不算速度
	constexpr int32 kSplashMaxPerFrame = 8;      // 一帧最多放几团水花
	constexpr float kSplashSoundGap = 0.07f;     // 同一种声音至少隔这么久(秒)才再放一条
	constexpr float kSplashSettle = 1.5f;        // 载具生成出来的头这么久(秒)里落到水面上不算砸水
	constexpr int32 kSplashVoices = 8;           // 持续的水声同时最多放几条(趟水、游泳、船行都算)
	constexpr float kVoiceIdle = 2.5f;           // 一条循环声安静了这么久(秒)才放掉(两次划水之间的安静不算停)
	constexpr float kLimbStale = 0.5f;           // 手脚的位置这么久(秒)没变过，算动画没在更新(屏幕外的市民)
	constexpr float kLimbTopTime = 2.f;          // "最近几步、几次划水里最快的那一下"记多久(秒)
	constexpr float kLimbBurstTime = 0.12f;      // 脚踩进水里的那一声多快收掉(秒)
	constexpr float kSoleBelowAnkle = 8.f;       // 脚踝骨骼离脚底多高(cm)
}

UForeverSplashFrameworkComponent::UForeverSplashFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	// 人和车这一帧的位置定下来之后再找。
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UForeverSplashFrameworkComponent::EnsureAssets() {
	if (bAssetsLoaded) return;
	bAssetsLoaded = true;
	// 在第一次Tick时才加载：打包版里引擎初始化阶段(构造类默认对象时)加载轻量Niagara系统会崩(BoatElement.h里记过)。
	auto effect = [](const TCHAR* name) {
		return LoadObject<UNiagaraSystem>(nullptr, *FString::Printf(TEXT(SPLASH_EFFECT_PATH), name, name));
	};
	splashSmall = effect(TEXT("NS_WaterSplashSmall"));
	splashMedium = effect(TEXT("NS_WaterSplashMedium"));
	splashLarge = effect(TEXT("NS_WaterSplashLarge"));
	splashSpray = effect(TEXT("NS_WaterSpray"));
	splashBullet = effect(TEXT("NS_WaterSplashBullet"));
	if (!splashSmall || !splashMedium || !splashLarge || !splashSpray || !splashBullet) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverSplashFrameworkComponent: splash effects under /Game/Asset/Core/Effects/Water are missing (run Tools/Internal/WaterSplash/build_splash_assets.py), water splashes show no particles."));
	}
	auto sounds = [](const TCHAR* name, int32 count, TArray<TObjectPtr<USoundBase>>& out) {
		for (int32 index = 1; index <= count; index++) {
			if (USoundBase* sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT(SPLASH_SOUND_PATH), name, index, name, index))) out.Add(sound);
		}
	};
	sounds(TEXT("water_splash_small"), 2, smallSounds);
	sounds(TEXT("water_bullet"), 2, bulletSounds);
	sounds(TEXT("water_splash_medium"), 2, mediumSounds);
	sounds(TEXT("water_splash_large"), 2, largeSounds);
	sounds(TEXT("water_blast"), 1, blastSounds);
	auto loop = [](const TCHAR* name) {
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT(SPLASH_LOOP_PATH), name, name));
	};
	wadeLoop = loop(TEXT("water_wade_loop"));
	swimLoop = loop(TEXT("water_swim_loop"));
	washLoop = loop(TEXT("water_wash_loop"));
	if (smallSounds.Num() == 0 || bulletSounds.Num() == 0 || mediumSounds.Num() == 0 || largeSounds.Num() == 0 || blastSounds.Num() == 0 || !wadeLoop || !swimLoop || !washLoop) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverSplashFrameworkComponent: some water sounds under /Game/Asset/Core/Sound are missing (run Tools/Internal/SoundGen/soundgen.py and Tools/Internal/import_sounds.py), those splashes are silent."));
	}
	attenuation = NewObject<USoundAttenuation>(this, NAME_None, RF_Transient);
	attenuation->Attenuation.bAttenuate = true;
	attenuation->Attenuation.bSpatialize = true;
	attenuation->Attenuation.AttenuationShapeExtents = FVector(200.f, 0.f, 0.f);
	attenuation->Attenuation.FalloffDistance = FMath::Max(soundDistance - 200.f, 100.f);
	// 持续的水声：自己趟水、自己开船时镜头就在声源边上，4米以内满音量；从4米往里方位感逐渐去掉、1.5米以内完全不分左右
	// (否则镜头绕着人转时声音左右乱跳)。
	loopAttenuation = NewObject<USoundAttenuation>(this, NAME_None, RF_Transient);
	loopAttenuation->Attenuation.bAttenuate = true;
	loopAttenuation->Attenuation.bSpatialize = true;
	loopAttenuation->Attenuation.NonSpatializedRadiusStart = 400.f;
	loopAttenuation->Attenuation.NonSpatializedRadiusEnd = 150.f;
	loopAttenuation->Attenuation.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
	loopAttenuation->Attenuation.FalloffDistance = FMath::Max(soundDistance - 400.f, 100.f);
}

bool UForeverSplashFrameworkComponent::QueryWater(const FVector& at, float& outSurfaceZ) const {
	if (!frameMap) return false;
	// 先按格子筛掉岸上的：绝大多数人和车不在水边。
	if (!ForeverWater::CellHasWater(FMath::FloorToInt32(at.X / ForeverWater::kMapUnitCm), FMath::FloorToInt32(at.Y / ForeverWater::kMapUnitCm))) return false;
	float bedZ = 0.f;
	if (!ForeverWater::QuerySurface(frameMap, at, frameTime, outSurfaceZ, bedZ)) return false;
	// 沙滩格也算有水，那里水底比水面高；海底隧道里的东西在地形以下，不在水里。
	return bedZ < outSurfaceZ - 1.f && !ForeverWater::IsBelowTerrain(frameMap, at);
}

void UForeverSplashFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CORE_BOUNDARY_GUARD_BEGIN("UForeverSplashFrameworkComponent::TickComponent")
	// 无画面运行(自动化测试)什么都不做。
	if (!FApp::CanEverRender() || DeltaTime <= 1.0e-4f) return;
	UWorld* world = GetWorld();
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	frameMap = frameworkActor ? frameworkActor->GetMap() : nullptr;
	frameRipple = frameworkActor ? frameworkActor->GetRippleFramework() : nullptr;
	if (!frameMap || !frameRipple || !camera) {
		// 地图没了(这一局结束)：正放着的循环声没人要了，让它们淡出。
		UpdateLoops(DeltaTime);
		return;
	}
	EnsureAssets();
	frameTime = world->GetTimeSeconds();
	frameCamera = camera->GetCameraLocation();
	emittedThisFrame = 0;
	const float reach = frameRipple->GetReach();

	GatherPeople(DeltaTime, frameCamera, reach);
	GatherVehicles(DeltaTime, frameCamera, reach);
	GatherItems(DeltaTime, frameCamera, reach);
	TickTest(DeltaTime);
	UpdateLoops(DeltaTime);

	// 已经销毁的人、车、物品从表里清掉。
	pruneTimer += DeltaTime;
	if (pruneTimer > 5.f) {
		pruneTimer = 0.f;
		for (auto it = bodies.CreateIterator(); it; ++it) if (!it.Key().IsValid()) it.RemoveCurrent();
		for (auto it = hulls.CreateIterator(); it; ++it) if (!it.Key().IsValid()) it.RemoveCurrent();
		for (auto it = items.CreateIterator(); it; ++it) if (!it.Key().IsValid()) it.RemoveCurrent();
	}
	CORE_BOUNDARY_GUARD_END
}

void UForeverSplashFrameworkComponent::GatherPeople(float deltaTime, const FVector& cameraLocation, float reach) {
	using namespace ForeverSplashDetail;
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	const UForeverPopulaceFrameworkComponent* populace = frameworkActor ? frameworkActor->GetPopulaceFramework() : nullptr;
	if (!populace) return;
	populace->ForEachActiveCitizen([&](ACitizenElement* citizen) {
		if (!citizen) return;
		const FVector location = citizen->GetActorLocation();
		const UCapsuleComponent* capsule = citizen->GetCapsuleComponent();
		// 坐在车里的人是隐藏的，不算。
		const bool bSeen = !citizen->IsHidden() && FVector::DistSquared2D(location, cameraLocation) < reach * reach;
		TrackBody(bodies.FindOrAdd(citizen), location, capsule ? capsule->GetScaledCapsuleHalfHeight() : 90.f, (float)citizen->GetActorScale3D().X, citizen->IsSwimmingNow(), bSeen, deltaTime,
			citizen->GetMesh(), citizen->GetActorForwardVector());
	});
}

void UForeverSplashFrameworkComponent::TrackBody(FBody& body, const FVector& location, float halfHeight, float scale, bool bSwimming, bool bSeen, float deltaTime,
	const USkeletalMeshComponent* mesh, const FVector& forward) {
	using namespace ForeverSplashDetail;
	// 碰水=脚没进水里、头顶没潜到水面下半米以外。
	float surfaceZ = 0.f;
	const bool bWater = bSeen && QueryWater(location, surfaceZ);
	const float immersion = bWater ? surfaceZ - (float)(location.Z - halfHeight) : -1.f;
	const bool bTouch = immersion > touchDepth && surfaceZ - (float)(location.Z + halfHeight) < diveDepth;
	if (!body.bValid || FVector::DistSquared(location, body.last) > kSplashJump * kSplashJump) {
		body.last = location;
		body.lastImmersion = immersion;
		body.travelled = 0.f;
		body.bLimbs = false;
		body.bValid = true;
		return;
	}
	// 屏幕外的市民隔几帧才挪一次位置：速度按位移算，没挪的那几帧就是0，挪的那一帧偏大，攒起来走过的距离是对的。
	const FVector velocity = (location - body.last) / deltaTime;
	// 持续的水声跟的是平滑过的速度：按位移算出来的速度一帧一帧地跳。
	body.speed = FMath::FInterpTo(body.speed, bTouch ? (float)velocity.Size2D() : 0.f, deltaTime, 6.f);
	if (bTouch) {
		const FVector2D center(location.X, location.Y);
		const FVector surface(location.X, location.Y, surfaceZ);
		const float speed = (float)velocity.Size2D();
		// 从水面上方掉进水里(跳水、从岸上掉下去)。慢慢走进水里的不算。
		if (body.lastImmersion <= touchDepth && -velocity.Z > plungeSpeed) {
			frameRipple->AddImpact(center, 32.f * scale, (float)-velocity.Z);
			Emit(ESplash::Medium, surface, scale);
		}
		if (speed > 12.f) {
			// 涉水：两条腿那么大的一块；游泳：身子那么长的一条。
			const float yaw = FMath::RadiansToDegrees(FMath::Atan2((float)velocity.Y, (float)velocity.X));
			frameRipple->AddMotion(center, yaw, (bSwimming ? 45.f : 18.f) * scale, (bSwimming ? 22.f : 14.f) * scale, speed, bSwimming ? 9.f : 0.f);
			body.travelled += speed * deltaTime;
			const float spacing = FMath::Max((bSwimming ? swimStroke : wadeStep) * scale, 10.f);
			if (body.travelled >= spacing) {
				body.travelled = FMath::Fmod(body.travelled, spacing);
				// 每一步(每划一下)在水面上起一个小圈。只是波纹：不溅水花(一步一团看着怪)，也不出声(声音是下面的循环声)。慢慢游(踩水)不起。
				if (!bSwimming || speed > 150.f) frameRipple->AddImpact(center, 11.f * scale, bSwimming ? 260.f : 180.f);
			}
		}
		// 趟水、游泳的水声：一条没有自带节奏的水声跟着人，按手脚的动作调大调小(LimbDrive)，所以一步一声、一次划水一声，
		// 时间点和动画对得上。试过两种不行的：一步放一声一次性的音效，走快了成了一串哒哒哒；循环声里自带步子和划水的节奏，
		// 和动画对不上(蛙泳2.3秒划一次，循环里0.85秒一次，听着是划一次水响四五声)。
		const float fullSpeed = FMath::Max(bSwimming ? swimFullSpeed : wadeFullSpeed, 30.f);
		const float pace = FMath::Pow(FMath::Clamp((body.speed - 15.f) / (fullSpeed - 15.f), 0.f, 1.f), 0.6f);   // 走(游)得多快，0~1
		const float limbs = LimbDrive(body, mesh, forward, surfaceZ, scale, bSwimming, deltaTime);
		float level = 0.f;
		float pitch = 1.f;
		if (bSwimming) {
			// 原地踩水也有手脚的动作声；往前游时两次划水之间留一点水流声。读不到手脚就按游的速度出声。
			level = limbs < 0.f ? pace : FMath::Max(limbs, swimFloor * pace);
			pitch = FMath::GetMappedRangeValueClamped(FVector2f(fullSpeed * 0.4f, fullSpeed * 2.2f), FVector2f(0.95f, 1.15f), body.speed);
		}
		else {
			// 站着不动、原地挪脚不出声；水刚没过脚面时声音小。读不到脚就按走的速度出声。
			level = (limbs < 0.f ? 1.f : limbs) * pace * FMath::GetMappedRangeValueClamped(FVector2f(touchDepth, 15.f), FVector2f(0.45f, 1.f), immersion);
			pitch = FMath::GetMappedRangeValueClamped(FVector2f(fullSpeed * 0.3f, fullSpeed * 2.25f), FVector2f(0.95f, 1.2f), body.speed);
		}
		// 人的水声不滤波、音调也不往低里压：水声一闷就不像水了(试过按水深压暗、慢的时候降调，听着发闷)。
		DriveLoop(body.voice, bSwimming ? ELoop::Swim : ELoop::Wade, surface, level * FMath::Clamp(scale, 0.6f, 1.2f), pitch / FMath::Clamp(FMath::Sqrt(scale), 0.85f, 1.2f), 20000.f);
	}
	else {
		body.bLimbs = false;
	}
	body.last = location;
	body.lastImmersion = immersion;
}

float UForeverSplashFrameworkComponent::LimbDrive(FBody& body, const USkeletalMeshComponent* mesh, const FVector& forward, float surfaceZ, float scale, bool bSwimming, float deltaTime) {
	using namespace ForeverSplashDetail;
	// 两只脚、两只手：引擎小白人的骨骼名。别的骨架(mod的形象)没有这四根就不看手脚。
	static const FName limbNames[4] = { FName(TEXT("foot_l")), FName(TEXT("foot_r")), FName(TEXT("hand_l")), FName(TEXT("hand_r")) };
	if (!mesh) return -1.f;
	for (const FName& name : limbNames) if (!mesh->DoesSocketExist(name)) return -1.f;

	const FTransform& toWorld = mesh->GetComponentTransform();
	FVector world[4];
	FVector local[4];
	bool bMoved = false;
	for (int32 limb = 0; limb < 4; limb++) {
		world[limb] = mesh->GetSocketLocation(limbNames[limb]);
		local[limb] = toWorld.InverseTransformPosition(world[limb]);
		bMoved |= !local[limb].Equals(body.limbLocal[limb], 0.01);
	}
	body.limbElapsed += deltaTime;
	body.burst *= FMath::Exp(-deltaTime / kLimbBurstTime);
	if (!body.bLimbs) {
		// 刚碰到水：先记下位置，下一帧起才有速度。
		for (int32 limb = 0; limb < 4; limb++) {
			body.limbWorld[limb] = world[limb];
			body.limbLocal[limb] = local[limb];
		}
		body.limbElapsed = 0.f;
		body.swingTop = wadeSwing;
		body.pullTop = swimPullSpeed;
		body.burst = 0.f;
		body.drive = 0.f;
		body.bSoleUnder[0] = body.bSoleUnder[1] = true;
		body.bLimbs = true;
		return 0.f;
	}
	if (!bMoved) {
		// 动画这一帧没更新(远处的市民动画是降频的)：沿用上一次的；一直不更新就不看手脚了。
		return body.limbElapsed > kLimbStale ? -1.f : FMath::Max(body.drive, body.burst);
	}
	const float step = FMath::Max(body.limbElapsed, 1.0e-4f);
	const float keep = FMath::Exp(-step / kLimbTopTime);
	float drive = 0.f;
	if (bSwimming) {
		// 手相对身体往后划得多快：划水的那一下。往前伸(收手)不算——那是顺着水的，没什么声音。
		// "最快"按最近几次划水里最快的那一下算，所以动画放快放慢、换一套泳姿，都是一次划水一个完整的起伏。
		const FVector back = -toWorld.InverseTransformVectorNoScale(forward);
		float hands = 0.f;
		float feet = 0.f;
		for (int32 limb = 2; limb < 4; limb++) hands = FMath::Max(hands, (float)FVector::DotProduct(local[limb] - body.limbLocal[limb], back) / step);
		for (int32 limb = 0; limb < 2; limb++) feet = FMath::Max(feet, (float)FVector::Dist(local[limb], body.limbLocal[limb]) / step);
		body.pullTop = FMath::Clamp(FMath::Max(hands, body.pullTop * keep), swimPullSpeed * 0.5f, swimPullSpeed * 2.5f);
		const float pull = FMath::Clamp((hands - body.pullTop * 0.26f) / (body.pullTop * 0.74f), 0.f, 1.f);
		const float legs = FMath::Clamp((feet - swimPullSpeed * 0.37f) / (swimPullSpeed * 0.63f), 0.f, 1.f);
		drive = FMath::Max(FMath::Pow(pull, 1.5f), swimKick * legs);
	}
	else {
		// 脚在水里往前摆得多快(是走路速度的几倍；站着的那只脚在世界里不动，是0)，摆得最快的那一下是这一步最响的时候。
		// 水浅的时候迈步的脚是抬出水面的，摆的时候没声，踩回水里的那一下另算一声，脚落得越快越响。
		const float pace = FMath::Max(body.speed, 60.f);
		body.swingTop *= keep;
		for (int32 foot = 0; foot < 2; foot++) {
			const FVector moved = world[foot] - body.limbWorld[foot];
			const float swing = (float)moved.Size2D() / step / pace;
			body.swingTop = FMath::Clamp(FMath::Max(body.swingTop, swing), wadeSwing * 0.5f, wadeSwing * 1.5f);
			const bool bUnder = world[foot].Z - kSoleBelowAnkle * scale < surfaceZ;
			if (bUnder) {
				drive = FMath::Max(drive, FMath::Cube(FMath::Clamp(swing / body.swingTop, 0.f, 1.f)));
				if (!body.bSoleUnder[foot]) body.burst = FMath::Max(body.burst, FMath::Clamp((float)moved.Size() / step / FMath::Max(wadeEntrySpeed, 1.f), 0.4f, 1.f));
			}
			body.bSoleUnder[foot] = bUnder;
		}
	}
	for (int32 limb = 0; limb < 4; limb++) {
		body.limbWorld[limb] = world[limb];
		body.limbLocal[limb] = local[limb];
	}
	body.limbElapsed = 0.f;
	body.drive = drive;
	return FMath::Max(body.drive, body.burst);
}

void UForeverSplashFrameworkComponent::GatherVehicles(float deltaTime, const FVector& cameraLocation, float reach) {
	using namespace ForeverSplashDetail;
	UWorld* world = GetWorld();
	for (TActorIterator<AVehicleElement> it(world); it; ++it) {
		AVehicleElement* vehicle = *it;
		const USkeletalMeshComponent* mesh = vehicle->GetCarMesh();
		FHull* known = hulls.Find(vehicle);
		// 船、车、飞机、mod的载具一视同仁：只看车身的包围盒底面在不在水面下。
		float surfaceZ = 0.f;
		if (!mesh || vehicle->IsHidden() || FVector::DistSquared2D(vehicle->GetActorLocation(), cameraLocation) > reach * reach || !QueryWater(vehicle->GetActorLocation(), surfaceZ)) {
			if (known) known->bValid = false;
			continue;
		}
		FHull& hull = known ? *known : hulls.Add(vehicle);
		if (!hull.bBounds) {
			// 车身网格自己坐标系里的包围盒，只算一次。
			const FBoxSphereBounds local = mesh->CalcBounds(FTransform::Identity);
			hull.origin = local.Origin;
			hull.extent = local.BoxExtent;
			hull.bBounds = true;
		}
		const FTransform& transform = mesh->GetComponentTransform();
		// 刚生成的头一秒半不算砸水：载具刚流式加载出来、读档刚摆好时是从稍高的地方落到水面上的，不该每条船都炸一下。
		TrackHull(hull, transform.TransformPosition(hull.origin), hull.extent * transform.GetScale3D(), transform.GetUnitAxis(EAxis::X), vehicle->GetGameTimeSinceCreation() > kSplashSettle, deltaTime);
	}
}

void UForeverSplashFrameworkComponent::TrackHull(FHull& hull, const FVector& center, const FVector& extent, const FVector& forwardAxis, bool bSettled, float deltaTime) {
	using namespace ForeverSplashDetail;
	// 水面高度取包围盒中心那一点的；底面没入水下多深；整个沉到水面下60厘米以外就看不出来了。
	float surfaceZ = 0.f;
	const bool bWater = QueryWater(center, surfaceZ);
	const float depth = bWater ? surfaceZ - (float)(center.Z - extent.Z) : -1.f;
	const bool bTouch = depth > 3.f && surfaceZ - (float)(center.Z + extent.Z) < 60.f;
	if (!hull.bValid || FVector::DistSquared(center, hull.last) > kSplashJump * kSplashJump) {
		hull.last = center;
		hull.lastDepth = depth;
		hull.travelled = 0.f;
		hull.bValid = true;
		return;
	}
	const FVector velocity = (center - hull.last) / deltaTime;
	hull.speed = FMath::FInterpTo(hull.speed, bTouch ? (float)velocity.Size2D() : 0.f, deltaTime, 5.f);
	if (bTouch) {
		FVector forward = forwardAxis;
		forward.Z = 0.0;
		forward = forward.GetSafeNormal(1.0e-4, FVector::ForwardVector);
		const FVector2D center2(center.X, center.Y);
		const float yaw = FMath::RadiansToDegrees(FMath::Atan2((float)forward.Y, (float)forward.X));
		const float along = (float)FVector::DotProduct(velocity, forward);
		const float sinking = (depth - hull.lastDepth) / deltaTime;
		const float size = (float)FMath::Max(extent.X, extent.Y);
		if (hull.lastDepth <= 3.f && sinking > plungeSpeed && bSettled) {
			// 从水面上方砸进水里(车掉下去、飞机迫降)。
			frameRipple->AddImpact(center2, size * 0.8f, sinking);
			Emit(ESplash::Large, FVector(center.X, center.Y, surfaceZ), FMath::Clamp(size / 250.f, 0.6f, 2.5f));
		}
		else if (sinking > plungeSpeed * 2.f) {
			// 已经在水里、又猛地往下一沉(船头从浪尖拍下来)：小一些的圈。
			frameRipple->AddImpact(center2, size * 0.6f, sinking * 0.35f);
		}
		if (FMath::Abs(along) > 20.f) {
			// 水线按包围盒的内接椭圆算。
			// 吃水越深挤开的水越多、浪越高。
			frameRipple->AddMotion(center2, yaw, (float)extent.X * 0.9f, (float)extent.Y * 0.85f, along, FMath::Clamp(depth, 5.f, 50.f));
			const float heading = along >= 0.f ? 1.f : -1.f;
			// 开得快时船头两侧往外喷水花。
			hull.travelled += FMath::Abs(along) * deltaTime;
			if (FMath::Abs(along) > spraySpeed && hull.travelled >= spraySpacing) {
				hull.travelled = FMath::Fmod(hull.travelled, FMath::Max(spraySpacing, 10.f));
				const FVector right(-forward.Y, forward.X, 0.0);
				const FVector bow = center + forward * heading * extent.X * 0.75;
				const float strength = FMath::Clamp(FMath::Abs(along) / 900.f, 0.6f, 1.6f) * FMath::Clamp(size / 300.f, 0.5f, 1.8f);
				// 喷溅的粒子系统往自己的-X方向斜着甩：要它往"外侧偏后"甩(右舷是船头方向顺时针115度)，系统的朝向就是那个方向再转180度。
				Emit(ESplash::Spray, FVector(bow.X + right.X * extent.Y * 0.6, bow.Y + right.Y * extent.Y * 0.6, surfaceZ), strength, yaw + (heading > 0.f ? -65.f : -115.f));
				Emit(ESplash::Spray, FVector(bow.X - right.X * extent.Y * 0.6, bow.Y - right.Y * extent.Y * 0.6, surfaceZ), strength, yaw + (heading > 0.f ? 65.f : 115.f));
			}
		}
		// 船身划开水的声音：一条循环声跟着船，开得越快越响、音调略高；大船比小船响。慢的时候只压掉最亮的那一层
		// (4千赫以上的飞沫声)，开到六成速度就完全放开——压得再狠就发闷，不像水声了。
		// 往哪个方向挪都算(横着漂也在划水)。引擎声不归这里，是船自己的事。
		const float drive = FMath::Clamp((hull.speed - 40.f) / FMath::Max(washFullSpeed - 40.f, 1.f), 0.f, 1.f);
		DriveLoop(hull.voice, ELoop::Wash, FVector(center.X, center.Y, surfaceZ), FMath::Pow(drive, 0.7f) * FMath::Clamp(size / 300.f, 0.5f, 1.2f),
			0.9f + 0.3f * drive, FMath::Exp(FMath::Lerp(FMath::Loge(4000.f), FMath::Loge(16000.f), FMath::Sqrt(drive))));
	}
	hull.last = center;
	hull.lastDepth = depth;
}

void UForeverSplashFrameworkComponent::GatherItems(float deltaTime, const FVector& cameraLocation, float reach) {
	using namespace ForeverSplashDetail;
	UWorld* world = GetWorld();
	// 扔出去的和掉在地上的物品：只看正在动的(物理模拟着、没睡着)。
	for (TActorIterator<AAssetElement> it(world); it; ++it) {
		AAssetElement* item = *it;
		const UPrimitiveComponent* root = Cast<UPrimitiveComponent>(item->GetRootComponent());
		if (!root || !root->IsSimulatingPhysics() || !root->RigidBodyIsAwake()) {
			if (FItem* known = items.Find(item)) known->bValid = false;
			continue;
		}
		const FVector location = root->GetComponentLocation();
		FItem& state = items.FindOrAdd(item);
		if (!state.bValid || FVector::DistSquared(location, state.last) > kSplashJump * kSplashJump * 9.f) {
			state.last = location;
			state.bValid = true;
			continue;
		}
		// 上一帧在水面上方、这一帧在水面下：穿过了水面(飞得快的一帧能穿过去，所以看前后两帧，不看"离水面多近")。
		float surfaceZ = 0.f;
		if (state.last.Z > location.Z && FVector::DistSquared2D(location, cameraLocation) < reach * reach && QueryWater(location, surfaceZ)
			&& state.last.Z > surfaceZ && location.Z <= surfaceZ) {
			const FVector velocity = (location - state.last) / deltaTime;
			const float alpha = (float)((state.last.Z - surfaceZ) / FMath::Max(state.last.Z - location.Z, 1.0e-3));
			const FVector at = FMath::Lerp(state.last, location, alpha);
			const float radius = FMath::Clamp((float)root->Bounds.SphereRadius * 0.6f, 5.f, 120.f);
			frameRipple->AddImpact(FVector2D(at.X, at.Y), radius, (float)velocity.Size());
			Emit(radius > 35.f ? ESplash::Medium : ESplash::Small, FVector(at.X, at.Y, surfaceZ), FMath::Clamp(radius / 20.f, 0.6f, 1.6f));
		}
		state.last = location;
	}
}

void UForeverSplashFrameworkComponent::NotifyShot(const FVector& start, const FVector& end) {
	UWorld* world = GetWorld();
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	frameMap = frameworkActor ? frameworkActor->GetMap() : nullptr;
	frameRipple = frameworkActor ? frameworkActor->GetRippleFramework() : nullptr;
	if (!world || !frameMap || !frameRipple || !FApp::CanEverRender()) return;
	EnsureAssets();
	frameTime = world->GetTimeSeconds();
	const FVector delta = end - start;
	const double length = delta.Size();
	if (length < 1.0) return;
	// 水面没有碰撞，射线打不到它：沿着这条线每隔2.5米看一眼在不在水面下，找到从水面上方进到水下的那一段，再二分出交点。
	const int32 steps = FMath::Clamp(FMath::CeilToInt32(length / 250.0), 1, 80);
	float surfaceZ = 0.f;
	FVector previous = start;
	bool bPreviousUnder = QueryWater(start, surfaceZ) && start.Z < surfaceZ;
	for (int32 step = 1; step <= steps; step++) {
		const FVector point = start + delta * ((double)step / steps);
		const bool bUnder = QueryWater(point, surfaceZ) && point.Z < surfaceZ;
		if (bUnder && !bPreviousUnder) {
			FVector above = previous, below = point;
			for (int32 pass = 0; pass < 8; pass++) {
				const FVector middle = (above + below) * 0.5;
				if (QueryWater(middle, surfaceZ) && middle.Z < surfaceZ) below = middle;
				else above = middle;
			}
			frameRipple->AddImpact(FVector2D(below.X, below.Y), 12.f, 700.f);
			Emit(ESplash::Bullet, below, 1.f);
			return;
		}
		previous = point;
		bPreviousUnder = bUnder;
	}
}

void UForeverSplashFrameworkComponent::NotifyExplosion(const FVector& center, float radius) {
	UWorld* world = GetWorld();
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	frameMap = frameworkActor ? frameworkActor->GetMap() : nullptr;
	frameRipple = frameworkActor ? frameworkActor->GetRippleFramework() : nullptr;
	if (!world || !frameMap || !frameRipple || !FApp::CanEverRender()) return;
	EnsureAssets();
	frameTime = world->GetTimeSeconds();
	float surfaceZ = 0.f;
	if (!QueryWater(center, surfaceZ)) return;
	// 离水面越远越弱，上下blastHeight以外没有反应。
	const float strength = 1.f - (float)FMath::Abs(center.Z - surfaceZ) / FMath::Max(blastHeight, 1.f);
	if (strength <= 0.f) return;
	const float size = FMath::Clamp(radius * 0.25f, 80.f, 350.f);
	frameRipple->AddImpact(FVector2D(center.X, center.Y), size, 1600.f * strength);
	Emit(ESplash::Blast, FVector(center.X, center.Y, surfaceZ), FMath::Clamp(size / 150.f, 0.8f, 2.5f) * FMath::Lerp(0.6f, 1.f, strength));
}

void UForeverSplashFrameworkComponent::Emit(ESplash kind, const FVector& location, float scale, float yaw) {
	using namespace ForeverSplashDetail;
	UWorld* world = GetWorld();
	if (!world) return;
	emitted[(int32)kind]++;
	// 太远的看不见也听不见。相机位置用最近一次Tick记下的(子弹和爆炸的通知不在Tick里)。
	if (FVector::DistSquared(location, frameCamera) > effectDistance * effectDistance) return;

	UNiagaraSystem* system = nullptr;
	float size = scale;
	const TArray<TObjectPtr<USoundBase>>* sounds = nullptr;
	float volume = 1.f;
	switch (kind) {
	case ESplash::Small: system = splashSmall; size = 0.8f * scale; sounds = &smallSounds; volume = 0.7f; break;
	case ESplash::Bullet: system = splashBullet; size = 1.4f * scale; sounds = &bulletSounds; volume = 0.6f; break;
	case ESplash::Medium: system = splashMedium; sounds = &mediumSounds; volume = 0.9f; break;
	case ESplash::Large: system = splashLarge; sounds = &largeSounds; volume = 1.f; break;
	case ESplash::Blast: system = splashLarge; size = 1.5f * scale; sounds = &blastSounds; volume = 1.f; break;
	case ESplash::Spray: system = splashSpray; break;
	default: break;
	}
	// 一帧最多放kSplashMaxPerFrame团：一群东西同时落水、卡顿后补的一帧不至于一下子冒出一大片。
	if (system && emittedThisFrame < kSplashMaxPerFrame) {
		emittedThisFrame++;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, system, location, FRotator(0.f, yaw, 0.f), FVector(FMath::Max(size, 0.1f)), true, true, ENCPoolMethod::AutoRelease);
	}
	// 同一种声音隔一小会儿才再放：两条腿、两侧的喷溅不会叠成一声炸响。
	const double now = world->GetTimeSeconds();
	if (sounds && sounds->Num() > 0 && now - lastSoundTime[(int32)kind] >= kSplashSoundGap && FVector::DistSquared(location, frameCamera) < soundDistance * soundDistance) {
		lastSoundTime[(int32)kind] = now;
		USoundBase* sound = (*sounds)[FMath::RandRange(0, sounds->Num() - 1)];
		UGameplayStatics::PlaySoundAtLocation(world, sound, location, volume * soundVolume * FMath::Clamp(scale, 0.5f, 1.5f), FMath::FRandRange(0.92f, 1.08f) / FMath::Clamp(FMath::Sqrt(scale), 0.8f, 1.3f), 0.f, attenuation);
	}
}

void UForeverSplashFrameworkComponent::DriveLoop(int32& voice, ELoop kind, const FVector& location, float level, float pitch, float lowPass) {
	using namespace ForeverSplashDetail;
	// 太远的听不见，不占位置(正放着的没人要了会自己淡出)。
	if (FVector::DistSquared(location, frameCamera) > soundDistance * soundDistance) return;
	int32 index = INDEX_NONE;
	if (voice != 0) {
		for (int32 candidate = 0; candidate < voices.Num(); candidate++) {
			if (voices[candidate].serial == voice && voices[candidate].kind == kind) {
				index = candidate;
				break;
			}
		}
	}
	if (index == INDEX_NONE) {
		// 还没在放：够响才开一条。从趟水变成游泳这样换了种类的也走这里，原来那条没人要了自己淡出。
		USoundBase* sound = kind == ELoop::Wade ? wadeLoop : kind == ELoop::Swim ? swimLoop : washLoop;
		AActor* owner = GetOwner();
		if (level < 0.03f || !sound || !owner) return;
		if (voices.Num() == 0) {
			voices.SetNum(kSplashVoices);
			loopAudio.SetNum(kSplashVoices);
		}
		for (int32 candidate = 0; candidate < voices.Num(); candidate++) {
			if (voices[candidate].serial == 0) {
				index = candidate;
				break;
			}
		}
		// 位置都占满了：这一帧没声，等别的放完。
		if (index == INDEX_NONE) return;
		UAudioComponent* audio = loopAudio[index];
		if (!audio) {
			audio = NewObject<UAudioComponent>(owner, NAME_None, RF_Transient);
			audio->SetupAttachment(owner->GetRootComponent());
			audio->bAutoActivate = false;
			audio->bAutoDestroy = false;
			audio->bStopWhenOwnerDestroyed = true;
			audio->bAllowSpatialization = true;
			audio->AttenuationSettings = loopAttenuation;
			audio->RegisterComponent();
			owner->AddInstanceComponent(audio);
			loopAudio[index] = audio;
		}
		audio->SetSound(sound);
		audio->SetWorldLocation(location);
		audio->SetVolumeMultiplier(0.001f);
		// 从循环里随便一处开始放(三条循环都长过4秒)：每次迈步不是同一个开头，两条船也不会齐步。
		audio->Play(FMath::FRandRange(0.f, 4.f));
		voices[index] = FVoice();
		voices[index].kind = kind;
		voices[index].serial = voice = ++nextVoice;
	}
	FVoice& state = voices[index];
	state.target = FMath::Clamp(level, 0.f, 1.5f);
	state.bDriven = true;
	if (UAudioComponent* audio = loopAudio[index]) {
		audio->SetWorldLocation(location);
		audio->SetPitchMultiplier(FMath::Clamp(pitch, 0.5f, 2.f));
		audio->SetLowPassFilterEnabled(lowPass < 12000.f);
		audio->SetLowPassFilterFrequency(FMath::Clamp(lowPass, 200.f, 20000.f));
	}
}

void UForeverSplashFrameworkComponent::UpdateLoops(float deltaTime) {
	using namespace ForeverSplashDetail;
	for (int32 index = 0; index < voices.Num(); index++) {
		FVoice& voice = voices[index];
		if (voice.serial == 0) continue;
		UAudioComponent* audio = loopAudio[index];
		if (!voice.bDriven) voice.target = 0.f;
		voice.bDriven = false;
		// 人的水声跟着手脚的动作，要跟得紧(起来约0.02秒、落下约0.12秒)；船的水声跟着船速，起落都慢(0.1秒、0.3秒)。
		const bool bLimbs = voice.kind != ELoop::Wash;
		voice.level = FMath::FInterpTo(voice.level, voice.target, deltaTime, voice.target > voice.level ? (bLimbs ? 45.f : 9.f) : (bLimbs ? 8.f : 3.5f));
		// 没声了先不放掉：两次划水、两步之间本来就有安静的时候，每次都重新开一条会掐掉起音。安静够久才放。
		voice.idle = voice.target <= 0.f && voice.level < 0.01f ? voice.idle + deltaTime : 0.f;
		if (voice.idle > kVoiceIdle) {
			if (audio) audio->Stop();
			voice.serial = 0;
			continue;
		}
		const float volume = voice.kind == ELoop::Wade ? wadeVolume : voice.kind == ELoop::Swim ? swimVolume : washVolume;
		if (audio) audio->SetVolumeMultiplier(FMath::Max(voice.level * volume * soundVolume, 0.001f));
	}
}

void UForeverSplashFrameworkComponent::RunTest(const FString& kind) {
	UWorld* world = GetWorld();
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	frameMap = frameworkActor ? frameworkActor->GetMap() : nullptr;
	frameRipple = frameworkActor ? frameworkActor->GetRippleFramework() : nullptr;
	if (!camera || !frameMap || !frameRipple) return;
	EnsureAssets();
	frameTime = world->GetTimeSeconds();
	frameCamera = camera->GetCameraLocation();
	emittedThisFrame = 0;
	if (kind == TEXT("shot")) {
		NotifyShot(frameCamera, frameCamera + camera->GetCameraRotation().Vector() * 8000.0);
		return;
	}
	FVector forward = camera->GetCameraRotation().Vector();
	forward.Z = 0.0;
	forward = forward.GetSafeNormal(1.0e-4, FVector::ForwardVector);
	// 假人假车：只记下路线的中心，之后每帧在TickTest里挪。
	const ETestMover mover = kind == TEXT("wade") ? ETestMover::Wade : kind == TEXT("swim") ? ETestMover::Swim : kind == TEXT("dive") ? ETestMover::Dive
		: kind == TEXT("boat") ? ETestMover::Boat : kind == TEXT("drop") ? ETestMover::Drop : ETestMover::None;
	if (mover != ETestMover::None) {
		const double ahead = mover == ETestMover::Boat ? 2400.0 : mover == ETestMover::Drop ? 900.0 : 650.0;
		testKind = mover;
		testCenter = frameCamera + forward * ahead;
		testYaw = (float)camera->GetCameraRotation().Yaw;
		testStart = frameTime;
		testBody = FBody();
		testHull = FHull();
		return;
	}
	FVector point = frameCamera + forward * 600.0;
	float surfaceZ = 0.f;
	if (!QueryWater(point, surfaceZ)) {
		UE_LOG(LogTemp, Display, TEXT("Splash: no water 6 m in front of the camera"));
		return;
	}
	point.Z = surfaceZ;
	const FVector2D center(point.X, point.Y);
	if (kind == TEXT("blast")) NotifyExplosion(point, 800.f);
	else if (kind == TEXT("small")) { frameRipple->AddImpact(center, 12.f, 500.f); Emit(ESplash::Small, point, 1.f); }
	else if (kind == TEXT("large")) { frameRipple->AddImpact(center, 200.f, 800.f); Emit(ESplash::Large, point, 1.f); }
	else if (kind == TEXT("spray")) Emit(ESplash::Spray, point, 1.f, camera->GetCameraRotation().Yaw);
	else { frameRipple->AddImpact(center, 32.f, 600.f); Emit(ESplash::Medium, point, 1.f); }
}

void UForeverSplashFrameworkComponent::TickTest(float deltaTime) {
	if (testKind == ETestMover::None) return;
	const float elapsed = (float)(frameTime - testStart);
	float surfaceZ = 0.f;
	// 绕圈的：半径、速度(cm/s)、演多久。人的胶囊体半高按90算。
	const bool bPerson = testKind == ETestMover::Wade || testKind == ETestMover::Swim || testKind == ETestMover::Dive;
	const float radius = testKind == ETestMover::Wade ? 250.f : testKind == ETestMover::Swim ? 400.f : testKind == ETestMover::Boat ? 1500.f : 0.f;
	const float speed = testKind == ETestMover::Wade ? 140.f : testKind == ETestMover::Swim ? 260.f : testKind == ETestMover::Boat ? 900.f : 0.f;
	const float duration = testKind == ETestMover::Boat ? 25.f : testKind == ETestMover::Dive ? 3.f : testKind == ETestMover::Drop ? 8.f : 14.f;
	const float angle = FMath::DegreesToRadians(testYaw) + (radius > 0.f ? speed * elapsed / radius : 0.f);
	FVector location = testCenter + FVector(FMath::Cos(angle), FMath::Sin(angle), 0.f) * radius;
	if (elapsed > duration || !QueryWater(location, surfaceZ)) {
		if (elapsed <= duration) UE_LOG(LogTemp, Display, TEXT("Splash: the test path left the water, stopped"));
		testKind = ETestMover::None;
		return;
	}
	const FVector tangent(-FMath::Sin(angle), FMath::Cos(angle), 0.f);
	if (bPerson) {
		// 涉水：水没到小腿；游泳：头露在水面上；跳水：从3米高自由落体，落到水面下1米半停住。
		const float fall = 300.f - 490.f * elapsed * elapsed;
		const float feet = testKind == ETestMover::Wade ? -35.f : testKind == ETestMover::Swim ? -150.f : FMath::Max(fall, -150.f);
		location.Z = surfaceZ + feet + 90.f;
		TrackBody(testBody, location, 90.f, 1.f, testKind != ETestMover::Wade && feet < -100.f, true, deltaTime);
	}
	else {
		// 船：7米长2.4米宽，吃水40厘米；车：4.6米长，从4米高掉下来，底面入水60厘米后每秒沉30厘米。
		const FVector extent = testKind == ETestMover::Boat ? FVector(350.f, 120.f, 80.f) : FVector(230.f, 95.f, 75.f);
		const float fall = 400.f - 490.f * elapsed * elapsed;
		const float landed = FMath::Sqrt(460.f / 490.f);
		const float bottom = testKind == ETestMover::Boat ? -40.f : (fall > -60.f ? fall : -60.f - 30.f * (elapsed - landed));
		location.Z = surfaceZ + bottom + extent.Z;
		TrackHull(testHull, location, extent, testKind == ETestMover::Boat ? tangent : FVector(FMath::Cos(angle), FMath::Sin(angle), 0.f), true, deltaTime);
	}
}

void UForeverSplashFrameworkComponent::LogInfo() const {
	int32 people = 0, vehicles = 0, things = 0;
	for (const auto& pair : bodies) if (pair.Key.IsValid() && pair.Value.bValid && pair.Value.lastImmersion > touchDepth) people++;
	for (const auto& pair : hulls) if (pair.Key.IsValid() && pair.Value.bValid && pair.Value.lastDepth > 3.f) vehicles++;
	for (const auto& pair : items) if (pair.Key.IsValid() && pair.Value.bValid) things++;
	// 还活着的水花粒子组件：放完的应该自己回收，这个数一直涨就是没回收。
	int32 alive = 0, active = 0;
	for (TObjectIterator<UNiagaraComponent> it; it; ++it) {
		const UNiagaraSystem* asset = it->GetAsset();
		if (it->GetWorld() != GetWorld() || !asset || (asset != splashSmall && asset != splashMedium && asset != splashLarge && asset != splashSpray && asset != splashBullet)) continue;
		alive++;
		if (it->IsActive()) active++;
	}
	UE_LOG(LogTemp, Display, TEXT("Splash: %d splash particle components exist, %d of them still playing"), alive, active);
	// 正在放的循环声：种类和现在的音量(0~1)。人和船都停了之后应该一条不剩。
	FString loops;
	for (const FVoice& voice : voices) {
		if (voice.serial == 0) continue;
		loops += FString::Printf(TEXT(" %s %.2f"), voice.kind == ELoop::Wade ? TEXT("wade") : voice.kind == ELoop::Swim ? TEXT("swim") : TEXT("wash"), voice.level);
	}
	UE_LOG(LogTemp, Display, TEXT("Splash: looping water sounds playing:%s"), loops.IsEmpty() ? TEXT(" none") : *loops);
	UE_LOG(LogTemp, Display, TEXT("Splash: %d people and %d vehicles in the water, %d moving items watched; splashes so far: small %lld bullet %lld medium %lld large %lld blast %lld spray %lld"),
		people, vehicles, things, emitted[(int32)ESplash::Small], emitted[(int32)ESplash::Bullet], emitted[(int32)ESplash::Medium],
		emitted[(int32)ESplash::Large], emitted[(int32)ESplash::Blast], emitted[(int32)ESplash::Spray]);
}

namespace {
	// Forever.SplashTest <种类>：在镜头前的水面上演一遍某种碰水。
	FAutoConsoleCommandWithWorldAndArgs GSplashTestCommand(
		TEXT("Forever.SplashTest"),
		TEXT("Act out one kind of water contact in front of the camera: Forever.SplashTest <shot|blast|small|medium|large|spray|wade|swim|dive|boat|drop>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				if (UForeverSplashFrameworkComponent* splash = it->FindComponentByClass<UForeverSplashFrameworkComponent>()) {
					splash->RunTest(args.Num() >= 1 ? args[0] : FString(TEXT("medium")));
					return;
				}
			}
		}));

	// Forever.SplashInfo：水里有几个人几辆车、累计放了多少水花。
	FAutoConsoleCommandWithWorldAndArgs GSplashInfoCommand(
		TEXT("Forever.SplashInfo"),
		TEXT("Log who is in the water and how many splashes have been emitted"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				if (const UForeverSplashFrameworkComponent* splash = it->FindComponentByClass<UForeverSplashFrameworkComponent>()) {
					splash->LogInfo();
					return;
				}
			}
		}));
}
