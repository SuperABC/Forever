#include "Player/ForeverWeaponComponent.h"
#include "Settings/ForeverGameUserSettings.h"

#include "Framework/CoreGuard.h"

#include "Player/ForeverCharacter.h"
#include "Player/ForeverDamage.h"
#include "Player/ForeverWeaponVisualComponent.h"
#include "Element/CitizenElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverSplashFrameworkComponent.h"
#include "Framework/ForeverWindowFrameworkComponent.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Player/ForeverPlayerController.h"
#include "UI/ModWidget.h"
#include "UI/WeaponHudWidget.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Async/Async.h"
#include "Engine/GameViewportClient.h"
#include "ImageUtils.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "common/registry.h"
#include "common/implement.h"
#include "player/weapon.h"
#include "story/event.h"
#include "story/script.h"
#include "player/player.h"
#include "populace/citizen.h"

using namespace std;

UForeverWeaponComponent::UForeverWeaponComponent() {
	PrimaryComponentTick.bCanEverTick = true;
}

void UForeverWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	CloseHud();
	currentWeapon = nullptr; // Weapon归Core的Player常驻持有，这里只是引用
	Super::EndPlay(EndPlayReason);
}

bool UForeverWeaponComponent::EquipWeapon(const FString& weaponId) {
	// Weapon(含脚本)由Player常驻持有、不随装备增删；id未注册/未在config.json"weapon_mods"数组里启用，静默保留原武器。
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Player* player = framework ? framework->GetPlayer() : nullptr;
	Weapon* newWeapon = player ? player->FindWeapon(TCHAR_TO_UTF8(*weaponId)) : nullptr;
	if (!newWeapon) return false;

	// 换武器先关掉上一把的HUD，再加载这一把的(没配就没有)；显示交给UpdateHud(只在玩家操控时显示)。
	CloseHud();
	currentWeapon = newWeapon;
	hudClass = currentWeapon->GetHudWidgetPath().empty() ? nullptr
		: UModWidgetLibrary::LoadWidgetClass(UTF8_TO_TCHAR(currentWeapon->GetHudWidgetPath().c_str()), TEXT("weapon hud"));
	if (hudClass && !hudClass->IsChildOf(UWeaponHudWidget::StaticClass())) {
		UE_LOG(LogTemp, Warning, TEXT("weapon hud: %s is not a UWeaponHudWidget blueprint, shown anyway but has no weapon readouts."), *hudClass->GetPathName());
	}
	currentAmmo = currentWeapon->GetMagazineCapacity();
	sourceSlot = 0; // 由调用方(ActivateShoulderWeapon)再绑定槽位并恢复该Asset记着的余量
	bReloading = false;
	bWantsToFire = false;
	UpdateHud();

	// 相机第一次拍照要加载ImageWrapper模块/初始化PNG编码，装备时用一张1x1的图预热，避免第一次拍照多卡。
	if (currentWeapon->GetFireMode() == FireMode::Custom) {
		static bool bWarmedUp = false;
		if (!bWarmedUp) {
			bWarmedUp = true;
			FColor pixel(0, 0, 0, 255);
			TArray64<uint8> ignored;
			FImageUtils::CompressImage(ignored, TEXT("png"), FImageView(&pixel, 1, 1));
		}
	}
	return true;
}

void UForeverWeaponComponent::SetCurrentAmmo(int32 value) {
	currentAmmo = FMath::Clamp(value, 0, GetMagazineCapacity());
	SyncAmmoToAsset();
}

void UForeverWeaponComponent::SyncAmmoToAsset() {
	if (sourceSlot != 1 && sourceSlot != 2 || !currentWeapon || !currentWeapon->UsesAmmo()) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!player) return;
	Asset* asset = sourceSlot == 1 ? player->GetLeftShoulder() : player->GetRightShoulder();
	if (asset) asset->SetMagazineAmmo(currentAmmo);
}

void UForeverWeaponComponent::WarmUpScreenshot() {
	static bool bWarmedUp = false;
	if (bWarmedUp) return;
	bWarmedUp = true;

	// 订阅回调时引擎不写文件，直接把像素交给我们，这里丢掉即可；一次性订阅，用完退订。
	auto handle = MakeShared<FDelegateHandle>();
	*handle = UGameViewportClient::OnScreenshotCaptured().AddLambda(
		[handle](int32, int32, const TArray<FColor>&) {
			UGameViewportClient::OnScreenshotCaptured().Remove(*handle);
		});
	FScreenshotRequest::RequestScreenshot(TEXT("warmup.png"), /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
}

void UForeverWeaponComponent::ClearWeapon() {
	if (!currentWeapon) return;

	CloseHud();
	hudClass = nullptr;
	currentWeapon = nullptr; // 只放下，Weapon和它的脚本继续由Player持有
	currentAmmo = 0;
	sourceSlot = 0;
	bReloading = false;
	bWantsToFire = false;
}

int32 UForeverWeaponComponent::GetMagazineCapacity() const {
	return currentWeapon ? currentWeapon->GetMagazineCapacity() : 0;
}

float UForeverWeaponComponent::GetReloadProgress() const {
	if (!bReloading || !currentWeapon || !GetWorld()) return 0.f;
	const float duration = currentWeapon->GetReloadDuration();
	if (duration <= 0.f) return 1.f;
	return FMath::Clamp(1.f - (reloadEndTime - GetWorld()->GetTimeSeconds()) / duration, 0.f, 1.f);
}

int32 UForeverWeaponComponent::GetReserveAmmo() const {
	if (!currentWeapon || !currentWeapon->UsesAmmo()) return 0;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Player* player = framework ? framework->GetPlayer() : nullptr;
	return player ? player->CountByType(currentWeapon->GetAmmoType()) : 0;
}

void UForeverWeaponComponent::UpdateHud() {
	APawn* ownerPawn = Cast<APawn>(GetOwner());
	const bool bWant = currentWeapon && hudClass && ownerPawn && ownerPawn->IsPlayerControlled();
	if (!bWant) {
		CloseHud();
		return;
	}
	if (hudWidget.IsValid()) return;
	if (AForeverPlayerController* controller = Cast<AForeverPlayerController>(ownerPawn->GetController())) {
		// 所有者是拿枪的角色，没有所属脚本：把武器脚本的键传进去，HUD里的$$self就是武器自己的脚本。换枪会先CloseHud，键不会过期。
		const Script* script = currentWeapon->GetScript();
		hudWidget = controller->ShowModWidget(ownerPawn, hudClass, /*bModal=*/false, script ? FString(UTF8_TO_TCHAR(script->GetStableKey().c_str())) : FString());
	}
}

void UForeverWeaponComponent::CloseHud() {
	UModWidget* widget = hudWidget.Get();
	hudWidget = nullptr;
	if (!widget) return;
	// 按"所有者+类"关：所有者是拿枪的角色，下车/换人后它已经不是当前Pawn，所以不从Pawn找控制器，直接用界面所属的玩家控制器。
	if (AForeverPlayerController* controller = Cast<AForeverPlayerController>(widget->GetOwningPlayer())) {
		controller->CloseModWidget(widget);
	}
}

void UForeverWeaponComponent::StartFire() {
	bWantsToFire = true;
	Fire(); // 单发/全自动按下的第一发都立刻打（仍然受fireRate冷却限制，不是无条件立即开火）
}

void UForeverWeaponComponent::StopFire() {
	bWantsToFire = false;
}

void UForeverWeaponComponent::Reload() {
	if (!currentWeapon || bReloading || !currentWeapon->UsesAmmo()) return;
	if (currentAmmo >= currentWeapon->GetMagazineCapacity()) return;

	bReloading = true;
	bWantsToFire = false;
	reloadEndTime = GetWorld()->GetTimeSeconds() + currentWeapon->GetReloadDuration();
}

void UForeverWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CORE_GUARD_BEGIN("UForeverWeaponComponent::TickComponent")

	if (bReloading && GetWorld()->GetTimeSeconds() >= reloadEndTime) {
		bReloading = false;
		if (currentWeapon) {
			// 一次换弹扣整个弹匣容量的备弹(不是补齐差额)；备弹不够就不扣、不填满。
			if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
				UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
				if (Player* player = framework->GetPlayer()) {
					if (player->ConsumeByType(currentWeapon->GetAmmoType(), currentWeapon->GetMagazineCapacity())) {
						currentAmmo = currentWeapon->GetMagazineCapacity();
						SyncAmmoToAsset();
					}
				}
			}
		}
	}

	if (bWantsToFire && currentWeapon && currentWeapon->IsFullAuto()) {
		Fire();
	}

	// 武器HUD跟着"有武器且正被玩家操控"走：上车/换人(不再被操控)关掉，回来重新打开。
	UpdateHud();
	CORE_GUARD_END
}

void UForeverWeaponComponent::Fire() {
	if (!currentWeapon || bReloading) return;

	// 必须瞄准中才能开火，且要放在冷却/弹药检查之前，否则没瞄准时点按会白白消耗弹药和冷却。
	AForeverCharacter* character = Cast<AForeverCharacter>(GetOwner());
	if (!character || !character->IsAiming()) return;

	float now = GetWorld()->GetTimeSeconds();
	if (now - lastFireTime < currentWeapon->GetFireRate()) return;

	// 不用弹药的武器(相机，magazineCapacity=0)跳过弹药检查和扣减。
	if (currentWeapon->UsesAmmo()) {
		if (currentAmmo <= 0) return;
		currentAmmo--;
		SyncAmmoToAsset();
	}
	lastFireTime = now;

	// 武器HUD的开火回调(基类空实现，蓝图按需重写)：在射线/截屏之前、同一帧的游戏线程里调，
	// 蓝图在这里改画面(比如相机隐藏手上的模型)能赶上这一帧的渲染和截图。
	if (UWeaponHudWidget* hud = Cast<UWeaponHudWidget>(hudWidget.Get())) hud->OnFire();

	// 按开火方式分派：射线(发weapon_fire事件，结算在武器脚本里)/拍照。
	switch (currentWeapon->GetFireMode()) {
	case FireMode::Custom:
		FireCustom(character);
		break;
	case FireMode::Hitscan:
	default:
		FireHitscan(character);
		break;
	}
}

void UForeverWeaponComponent::FireCustom(AForeverCharacter* character) {
	// 现场构造一个RequestImplement交给武器mod的OnFire(做法和UPuzzleWidget的MakePost一致)，mod通过它向Core发请求。
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	RequestImplement request(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		framework ? framework->GetStory() : nullptr,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	// Post "screen capture"请求的执行者：存到截屏文件夹/<name>_<时间戳>.png，FScreenshotRequest在本帧渲染结束后写盘。
	// 截屏文件夹=玩家设置里的截屏路径(设置界面"文件"页)，没设置就是<项目Saved>/Photos；每次拍照时现读。
	// 截图读的是视口渲染结果，UMG(Slate，包括武器HUD/取景框)本来就不在里面，不用另外隐藏界面。
	// (2026-12-11删了截屏这一帧临时关AHUD的逻辑：准星已改成武器HUD画，AHUD只剩左上角测试用的生命值，拍进去不管。)
	request.SetScreenshotHandler([](const string& name) -> string {
		FString fileName = FString::Printf(TEXT("%s_%s.png"), UTF8_TO_TCHAR(name.c_str()),
			*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
		const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
		const FString folder = settings ? settings->GetScreenshotFolder() : UForeverGameUserSettings::GetDefaultScreenshotFolder();
		FString path = FPaths::ConvertRelativePathToFull(FPaths::Combine(folder, fileName));
		// 引擎默认在游戏线程同步压PNG+写盘(约250ms，第一次更久)。这里订阅截屏回调接管：引擎只做GPU回读，
		// 拿到像素后马上返回，PNG压缩和写盘丢到线程池。回调是一次性的，用完立刻退订，不影响别处的截屏。
		auto handle = MakeShared<FDelegateHandle>();
		*handle = UGameViewportClient::OnScreenshotCaptured().AddLambda(
			[handle](int32 width, int32 height, const TArray<FColor>& colors) {
				UGameViewportClient::OnScreenshotCaptured().Remove(*handle);
				FString file = FScreenshotRequest::GetFilename();
				if (file.IsEmpty() || colors.Num() < width * height) return;

				Async(EAsyncExecution::ThreadPool, [pixels = colors, width, height, file]() {
					IFileManager::Get().MakeDirectory(*FPaths::GetPath(file), true);
					FImageView view(pixels.GetData(), width, height);
					FImageUtils::SaveImageByExtension(*file, view);
				});
			});
		FScreenshotRequest::RequestScreenshot(path, /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
		return string(TCHAR_TO_UTF8(*path));
	});

	Weapon* weapon = currentWeapon;
	weapon->FireCustom(&request);

	// Custom开火也发一次weapon_fire(同FireHitscan，给武器自己的脚本)：没有射线，命中对象/部位留空，hit是镜头正前方
	// maxRange处(没设射程就100米)，方向取镜头朝向。这样任何开火方式脚本都能知道"开火了"(比如新手教学检测拍照)。
	UCameraComponent* camera = character->IsFirstPerson() ? character->GetFirstPersonCamera() : character->GetFollowCamera();
	UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr;
	if (!camera || !story || currentWeapon != weapon) return;
	FWeaponFireInfo info;
	if (ACitizenElement* shooterElement = Cast<ACitizenElement>(GetOwner())) {
		if (Citizen* core = shooterElement->GetCitizen()) info.shooter = core->GetName();
	}
	info.asset = GetOwner()->GetActorLocation();
	info.fire = camera->GetComponentLocation();
	if (UForeverWeaponVisualComponent* visual = character->GetWeaponVisualComponent()) {
		visual->GetActiveWeaponWorldLocation(info.asset);
		visual->GetActiveMuzzleWorldLocation(info.fire);
	}
	const float range = weapon->GetMaxRange() > 0.f ? weapon->GetMaxRange() : 10000.f;
	info.direction = camera->GetForwardVector();
	info.hit = camera->GetComponentLocation() + info.direction * range;
	info.distance = range;
	story->NotifyWeaponFire(weapon, info);
}

void UForeverWeaponComponent::ApplyRecoil(AForeverCharacter* character) {
	// 后坐力：踢的是下一发的朝向，不影响这一发。直接改ControlRotation而不用AddControllerPitchInput
	// (会被InputPitchScale缩放、方向不直观)；不自动回正，见md。
	if (AController* controller = character->GetController()) {
		float pitchKick = FMath::FRandRange(currentWeapon->GetRecoilPitchMin(), currentWeapon->GetRecoilPitchMax());
		float yawKick = FMath::FRandRange(currentWeapon->GetRecoilYawMin(), currentWeapon->GetRecoilYawMax());
		FRotator recoiledRotation = controller->GetControlRotation();
		recoiledRotation.Pitch += pitchKick;
		recoiledRotation.Yaw += yawKick;
		controller->SetControlRotation(recoiledRotation);
	}
}

void UForeverWeaponComponent::FireHitscan(AForeverCharacter* character) {
	UCameraComponent* camera = character->IsFirstPerson() ? character->GetFirstPersonCamera() : character->GetFollowCamera();
	if (!camera || !currentWeapon) return;

	// 开火起点用摄像机(眼睛)位置，不是枪口位置——保证"看哪打哪"的精确命中判定。
	const FVector start = camera->GetComponentLocation();

	FVector fire = start;
	if (UForeverWeaponVisualComponent* visual = character->GetWeaponVisualComponent()) {
		visual->GetActiveMuzzleWorldLocation(fire);
	}
	FVector asset = GetOwner()->GetActorLocation();
	if (UForeverWeaponVisualComponent* visual = character->GetWeaponVisualComponent()) {
		visual->GetActiveWeaponWorldLocation(asset);
	}

	string shooter;
	if (ACitizenElement* shooterElement = Cast<ACitizenElement>(GetOwner())) {
		if (Citizen* core = shooterElement->GetCitizen()) shooter = core->GetName();
	}

	// 必须用ECC_Pawn：本项目Pawn碰撞预设忽略ECC_Visibility，射线会穿过市民胶囊体(见CONVENTIONS第11节)；
	// 墙/地面也挡Pawn通道，所以同一条射线既能打到市民也能打到场景。
	FCollisionQueryParams params;
	params.AddIgnoredActor(GetOwner());

	// 先把每颗弹丸的射线结果都算出来(只读场景)，再发事件：事件里的Change可能让市民死亡/销毁，不能夹在射线中间。
	const float spreadRad = FMath::DegreesToRadians(currentWeapon->GetBaseSpread());
	const float maxRange = currentWeapon->GetMaxRange();
	TArray<FWeaponFireInfo> shots;
	// 打中的组件：射线全算完以后看是不是窗，是就打碎(这一发停在窗上，下一发穿过去)。
	TArray<TTuple<TWeakObjectPtr<UPrimitiveComponent>, FVector, FVector>> impacts;
	for (int32 pellet = 0; pellet < FMath::Max(1, currentWeapon->GetPelletCount()); ++pellet) {
		const FVector direction = FMath::VRandCone(camera->GetForwardVector(), spreadRad);
		const FVector end = start + direction * maxRange;

		FHitResult hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(hit, start, end, ECC_Pawn, params);

		FWeaponFireInfo info;
		info.shooter = shooter;
		info.pellet = pellet;
		info.asset = asset;
		info.fire = fire;
		info.hit = bHit ? FVector(hit.ImpactPoint) : end;
		// 交给脚本的出射方向是枪口→瞄准点(射线交点，没打中是射程终点)的连线：射线从眼睛出发，枪口在旁边，
		// 沿镜头方向从枪口放出的弹射物(火箭弹)会偏离准星。瞄准点几乎贴着枪口时退回镜头方向。
		const FVector muzzleToHit = info.hit - fire;
		info.direction = muzzleToHit.SizeSquared() > 1.f ? muzzleToHit.GetSafeNormal() : direction;
		info.normal = bHit ? FVector(hit.ImpactNormal) : FVector::UpVector;
		info.distance = FVector::Dist(start, info.hit);
		if (bHit && hit.GetComponent()) impacts.Add(MakeTuple(TWeakObjectPtr<UPrimitiveComponent>(hit.GetComponent()), FVector(hit.ImpactPoint), direction));
		if (bHit) {
			ACitizenElement* hitCitizen = Cast<ACitizenElement>(hit.GetActor());
			Citizen* core = hitCitizen ? hitCitizen->GetCitizen() : nullptr;
			if (core && !core->IsDead()) {
				info.sufferer = core->GetName();
				info.part = FForeverDamage::ClassifyPart(hitCitizen, hit.ImpactPoint);
			}
		}
		shots.Add(MoveTemp(info));
	}

	ApplyRecoil(character);

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr;
	// 子弹打中窗：打碎(主程序的通用规则，不经脚本；weapon_fire事件照发，hit就是窗上的命中点)。
	// 只算Hitscan：Launch(火箭筒)的射线只是瞄准用的，窗要等飞出去的弹体爆炸(area_damage)才碎。
	UForeverWindowFrameworkComponent* windows = framework && currentWeapon->GetFireMode() == FireMode::Hitscan ? framework->GetWindowFramework() : nullptr;
	if (windows) {
		for (const auto& impact : impacts) {
			if (const UPrimitiveComponent* component = impact.Get<0>().Get()) windows->BreakWindowAt(component, impact.Get<1>(), impact.Get<2>());
		}
	}
	// 子弹穿过水面：水面没有碰撞，射线打不到它，由水花组件沿这条线另算交点(起一个小圈、溅一股水)。同样只算Hitscan。
	if (UForeverSplashFrameworkComponent* splash = framework && currentWeapon->GetFireMode() == FireMode::Hitscan ? framework->GetSplashFramework() : nullptr) {
		for (const FWeaponFireInfo& info : shots) splash->NotifyShot(start, info.hit);
	}
	if (!story) return;

	// 脚本里的Change(伤害致死、换枪等)可能销毁这把武器，每发之后核对一次。
	Weapon* weapon = currentWeapon;
	for (const FWeaponFireInfo& info : shots) {
		if (currentWeapon != weapon) break;
		story->NotifyWeaponFire(weapon, info);
	}
}
