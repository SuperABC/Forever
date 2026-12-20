#include "Element/DoorElement.h"

#include "Framework/CoreGuard.h"

#include "map/door.h"
#include "populace/citizen.h"

#include "Element/CitizenElement.h"
#include "Element/DoorAnimInstance.h"
#include "Element/VehicleElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Player/ForeverPlayerController.h"
#include "UI/MeetOptionWidget.h"

#include "Animation/AnimInstance.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"

#define DOOR_WORLD_SCALE 1000.f // 地图单位->UE单位，和Building/ZoneWorldScale同一个数值
#define DOOR_DEFAULT_OPEN_SECONDS 0.5f
#define DOOR_CLOSE_DELAY_SECONDS 1.f // 触发盒空了之后延迟这么久才真正关门
// 挡板厚度(UE单位，即厘米)：和墙一样厚(BuildingElement.cpp::BUILDING_WALL_THICKNESS=0.01地图单位=10UE单位)，
// 关着的门把整个门洞堵死。骨骼网格自己的厚度来自资产(按门宽等比)，和这个无关。
#define DOOR_BLOCKER_THICKNESS 10.f
#define DOOR_BLOCKER_OPEN_THRESHOLD 0.5f // 开合度到这个值以上挡板放行
#define DOOR_PASSER_CHECK_INTERVAL 0.5f // 门开着时核对passers的间隔(秒)：EndOverlap漏掉(Pawn被流式销毁等)时靠它自己关上

TMap<const Door*, TWeakObjectPtr<ADoorElement>> ADoorElement::elementsByDoor;

ADoorElement::ADoorElement() {
	PrimaryActorTick.bCanEverTick = true; // 全关且空闲时自己关掉，见Tick末尾
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	doorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
	doorRoot->SetupAttachment(RootComponent);
	doorMesh = CreateDefaultSubobject<UDoorMeshComponent>(TEXT("DoorMesh"));
	doorMesh->SetupAttachment(doorRoot);
	doorMesh->SetCanEverAffectNavigation(false);
	doorMesh->SetGenerateOverlapEvents(false);
	// 没渲染的门不评估姿势(省CPU)；刚生成时还没被渲染的初始姿势由Init里的同步评估保证是关着的。
	doorMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// 门是小物件，不投阴影：骨骼网格的动态阴影会让虚拟阴影图(VSM)每个门都做一遍标记，门多的场景开销很大。
	doorMesh->SetCastShadow(false);
}

ADoorElement* ADoorElement::FindForDoor(const Door* door) {
	const TWeakObjectPtr<ADoorElement>* found = elementsByDoor.Find(door);
	return found ? found->Get() : nullptr;
}

void ADoorElement::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	if (door) {
		const TWeakObjectPtr<ADoorElement>* found = elementsByDoor.Find(door);
		if (found && found->Get() == this) elementsByDoor.Remove(door);
	}
	door = nullptr; // Overlap回调都先判空
	Super::EndPlay(EndPlayReason);
}

FTransform ADoorElement::MakeTransform(const Door& door) {
	// Door::GetYaw()是墙体外法线方向(弧度)——门自己的local X要对齐"沿墙"方向(资产约定"X轴=沿墙方向")，
	// 和法线正好相差90度，见door.md"坐标约定"一节。
	return FTransform(FRotator(0.f, FMath::RadiansToDegrees(door.GetYaw()) - 90.f, 0.f),
		FVector(door.GetX(), door.GetY(), door.GetZ()) * DOOR_WORLD_SCALE);
}

void ADoorElement::Init(Door* inDoor) {
	door = inDoor;
	if (!door) return;
	elementsByDoor.Add(door, this);

	if (doorMesh->GetSkeletalMeshAsset()) {
		if (doorMesh->GetPhysicsAsset()) {
			// 骨骼网格带Physics Asset：门扇的碰撞盒挂在door骨上，kinematic随动画转动，开着的门扇也挡人。
			// 只做查询碰撞(挡角色/载具)，不模拟物理，也不产生重叠事件(否则会和自己的触发盒互相触发)。
			doorMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			doorMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			// 第三人称弹簧臂用Camera通道探测：开着的门扇正好横在镜头和角色之间时，镜头会被忽进忽出而闪烁，所以忽略Camera。
			doorMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		} else {
			doorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 没有Physics Asset：只靠BuildBlocker的挡板挡关着的门
		}
	}

	// 门实际的宽高由缩放规则决定(见FitModel)，挡板/触发盒按实际尺寸摆，不一定等于门洞尺寸。
	float actualWidth = 0.f, actualHeight = 0.f;
	FitModel(door->GetWidth() * DOOR_WORLD_SCALE, door->GetHeight() * DOOR_WORLD_SCALE, actualWidth, actualHeight);
	// 立刻按开合度0同步评估一次姿势，保证第一帧就是关着的。
	ApplyOpenProgress();
	if (doorMesh->GetSkeletalMeshAsset()) {
		doorMesh->TickAnimation(0.f, false);
		doorMesh->RefreshBoneTransforms();
	}
	BuildBlocker(actualWidth, actualHeight);
	BuildTriggerBox(actualWidth, actualHeight);

	interactNameOnly = UTF8_TO_TCHAR(door->GetInteractName().c_str());
	cachedOptions.Reset();
	for (const std::string& option : door->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
}

FBox ADoorElement::MeasureModel() const {
	FBox box(ForceInit);
	const FTransform rootInverse = doorRoot->GetComponentTransform().Inverse();
	TArray<USceneComponent*> children;
	doorRoot->GetChildrenComponents(/*bIncludeAllDescendants=*/true, children);
	for (const USceneComponent* child : children) {
		const FTransform relative = child->GetComponentTransform() * rootInverse;
		// 骨骼网格取资产自带的(参考姿势=关门)，不取组件的(会随动画变)。
		if (const USkeletalMeshComponent* skeletal = Cast<USkeletalMeshComponent>(child)) {
			if (const USkeletalMesh* asset = skeletal->GetSkeletalMeshAsset()) box += asset->GetBounds().GetBox().TransformBy(relative);
		}
		else if (const UStaticMeshComponent* mesh = Cast<UStaticMeshComponent>(child)) {
			if (const UStaticMesh* asset = mesh->GetStaticMesh()) box += asset->GetBounds().GetBox().TransformBy(relative);
		}
	}
	return box;
}

void ADoorElement::FitModel(float doorWidth, float doorHeight, float& outWidth, float& outHeight) {
	outWidth = doorWidth;
	outHeight = doorHeight;
	const FBox box = MeasureModel();
	if (!box.IsValid) {
		UE_LOG(LogTemp, Warning, TEXT("ADoorElement: %s 的DoorRoot下面没有网格(模型要挂在DoorRoot下)"), *GetClass()->GetPathName());
		return;
	}

	// 缩放规则(DoorSpec::widthScale/heightScale/thicknessFollowsHeight)：
	//  宽度(X)：widthScale非0直接用，否则=门洞宽/包围盒宽。
	//  高度(Z)：heightScale非0直接用；否则园区门跟随宽度缩放(没有门洞高度的概念)，建筑/房间门=门洞高/包围盒高。
	//  厚度(Y)：thicknessFollowsHeight为false跟随宽度缩放，为true跟随高度缩放。
	// 包围盒中心落在(0,0,实际高/2)，不管资产pivot在哪。
	const FVector extent = box.GetExtent(), center = box.GetCenter();
	const float scaleX = door->GetWidthScale() > KINDA_SMALL_NUMBER ? door->GetWidthScale()
		: (extent.X > KINDA_SMALL_NUMBER ? doorWidth / (2.f * extent.X) : 1.f);
	float scaleZ;
	if (door->GetHeightScale() > KINDA_SMALL_NUMBER) scaleZ = door->GetHeightScale();
	else if (door->GetKind() == DOOR_KIND_ZONE) scaleZ = scaleX;
	else scaleZ = extent.Z > KINDA_SMALL_NUMBER ? doorHeight / (2.f * extent.Z) : 1.f;
	const bool thicknessFollowsHeight = door->GetThicknessFollowsHeight();
	const float scaleY = thicknessFollowsHeight ? scaleZ : scaleX;
	const FVector scale(scaleX, scaleY, scaleZ);
	outWidth = 2.f * extent.X * scaleX;
	outHeight = 2.f * extent.Z * scaleZ;
	doorRoot->SetRelativeScale3D(scale);
	doorRoot->SetRelativeLocation(FVector(0.f, 0.f, outHeight * 0.5f) - scale * center);

	// 包围盒(网格局部空间，UDoorMeshComponent::CalcBounds里再乘组件变换)：门扇绕铰链(在门洞边缘)转开，最远扫到离门洞
	// 约一个门宽的位置(厚度跟随高度的掀开门是一个门高)，两个方向都可能(OpenSide)，所以Y方向在原厚度上加这么多
	// (世界尺寸要除以Y缩放换回网格局部)；X、Z保持网格自带范围。
	// 默认的包围盒每帧按动画重算，跟不上门扇姿势会被剔除成一帧有一帧无；等比放大又会让包围球过大拖慢阴影/灯光。
	if (const USkeletalMesh* asset = doorMesh->GetSkeletalMeshAsset()) {
		const FBoxSphereBounds bounds = asset->GetBounds();
		const float sweepWorld = thicknessFollowsHeight ? outHeight : outWidth;
		const FVector doorExtent(bounds.BoxExtent.X, bounds.BoxExtent.Y + sweepWorld / FMath::Max(scaleY, KINDA_SMALL_NUMBER), bounds.BoxExtent.Z);
		doorMesh->SetDoorLocalBounds(FBoxSphereBounds(bounds.Origin, doorExtent, doorExtent.Size()));
		doorMesh->UpdateBounds();
	}
}

void ADoorElement::ApplyOpenProgress() {
	// 骨骼动画门：写给动画实例，模型怎么动由动画类决定(缓动也在里面加)。
	if (doorMesh->GetSkeletalMeshAsset()) {
		if (UDoorAnimInstance* anim = Cast<UDoorAnimInstance>(doorMesh->GetAnimInstance())) {
			anim->OpenProgress = openProgress;
			anim->OpenSide = openSide;
		} else if (doorMesh->GetAnimInstance() && !bWarnedAnimClass) {
			bWarnedAnimClass = true;
			UE_LOG(LogTemp, Warning, TEXT("ADoorElement: %s 的DoorMesh动画类没有继承DoorAnimInstance，门不会动"), *GetClass()->GetPathName());
		}
	}
	if (openProgress == notifiedProgress && openSide == notifiedSide) return;
	notifiedProgress = openProgress;
	notifiedSide = openSide;
	OnOpenProgressChanged(openProgress, openSide);
}

void ADoorElement::BuildBlocker(float doorWidth, float doorHeight) {
	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	box->SetBoxExtent(FVector(doorWidth * 0.5f, DOOR_BLOCKER_THICKNESS * 0.5f, doorHeight * 0.5f));
	box->SetRelativeLocation(FVector(0.f, 0.f, doorHeight * 0.5f));
	box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	box->SetGenerateOverlapEvents(false);
	box->SetCanEverAffectNavigation(false);
	box->SetHiddenInGame(true);
	box->SetMobility(EComponentMobility::Movable);
	box->SetupAttachment(RootComponent);
	box->RegisterComponent();

	blocker = box;
	bBlockerEnabled = true;
}

void ADoorElement::BuildTriggerBox(float doorWidth, float doorHeight) {
	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	// 门两侧各伸出1.5米；车行门伸出4米。注意单位：DOOR_WORLD_SCALE是地图单位->UE单位(1地图单位=10米)，
	// 这里的米数必须先换算成地图单位(米数/10)再乘DOOR_WORLD_SCALE，否则触发范围会放大10倍。
	float paddingMeters = door->IsVehicleGate() ? 4.f : 1.5f;
	float padding = (paddingMeters / 10.f) * DOOR_WORLD_SCALE;
	box->SetBoxExtent(FVector(doorWidth * 0.5f + padding * (door->IsVehicleGate() ? 1.5f : 1.f),
		padding, doorHeight * 0.5f));
	box->SetRelativeLocation(FVector(0.f, 0.f, doorHeight * 0.5f));
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetMobility(EComponentMobility::Movable);
	box->SetupAttachment(RootComponent);
	box->OnComponentBeginOverlap.AddDynamic(this, &ADoorElement::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &ADoorElement::OnOverlapEnd);
	box->RegisterComponent();
	// 门是按距离流式生成的：玩家可能已经站在触发盒里(开局、读档、切换控制权、下车)，此时不会有"进入"动作。
	// 先静默刷新重叠记录(不发通知，否则建筑的房间碰撞盒等静态物体也会触发开门)，再只对已经在里面的Pawn
	// (玩家/市民/载具)手动补一次BeginOverlap；之后它们离开时EndOverlap照常触发。
	box->UpdateOverlaps(nullptr, /*bDoNotifies=*/false);
	TArray<AActor*> overlappingPawns;
	box->GetOverlappingActors(overlappingPawns, APawn::StaticClass());
	for (AActor* pawn : overlappingPawns) {
		OnOverlapBegin(box, pawn, nullptr, 0, false, FHitResult());
	}

	trigger = box;
}

void ADoorElement::ResolvePasserIdentity(AActor* actor, Citizen*& outCitizen, bool& outIsPlayer) const {
	outCitizen = nullptr;
	outIsPlayer = false;

	APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (actor == playerPawn) {
		outIsPlayer = true;
		return;
	}
	if (ACitizenElement* citizenElement = Cast<ACitizenElement>(actor)) {
		outCitizen = citizenElement->GetCitizen();
		return;
	}
	if (AVehicleElement* vehicle = Cast<AVehicleElement>(actor)) {
		if (AActor* driver = vehicle->GetPreviousPawn().Get()) {
			// 空车(没人在开)GetPreviousPawn()返回这辆车被真正驾驶前"玩家原来的pawn"，这个
			// 字段只在车被真正驾驶期间有意义——用IsPlayerControlled()排除掉"车辆本身一直
			// 停在原地、从没被开过"的情况：没被开过的车不应该被当成"有驾驶员"。
			if (vehicle->IsPlayerControlled()) {
				outIsPlayer = true;
			} else if (ACitizenElement* driverCitizen = Cast<ACitizenElement>(driver)) {
				outCitizen = driverCitizen->GetCitizen();
			}
		}
		return;
	}
	// 其余(公交载具等)：身份判定不出来，按(nullptr,false)处理，只有Open的门会给它开，见
	// Door::CanPass。
}

void ADoorElement::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	// 门只响应Pawn(玩家/市民/载具)：Trigger预设会和WorldStatic/WorldDynamic/PhysicsBody等一切重叠，
	// 建筑碰撞盒、电梯轿厢、被扔出的物品等非Pawn进盒子既不该开门，也可能很久不离开让门常开。
	if (!door || !OtherActor || OtherActor == this || !OtherActor->IsA<APawn>()) return;

	Citizen* citizen = nullptr;
	bool isPlayer = false;
	ResolvePasserIdentity(OtherActor, citizen, isPlayer);

	if (door->CanPass(citizen, isPlayer)) {
		// 门是从全关状态被这个人推开的——按他在哪一侧决定往另一侧开。门已经开着/没关严时
		// 不改方向，避免门在半空中反向翻转(后来的人从另一侧过来就顺着已经开的方向走)。
		if (!bWantsOpen && openProgress <= KINDA_SMALL_NUMBER) ChooseOpenSide(OtherActor);
		passers.Add(OtherActor);
		UpdateOpenState();
	}

	// 交互选项(MeetOption)只认玩家本人靠近，门禁拒绝通行也照常弹出——拒绝通行和拒绝对话是
	// 两件独立的事，见door.md。
	APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (OtherActor != playerPawn || door->GetScript() == nullptr || cachedOptions.Num() == 0) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
				UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
			for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
				meetOption->AddOption(frameworkActor, cachedOptions[idx], interactNameOnly, idx);
			}
		}
	}
}

void ADoorElement::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	if (!OtherActor || !OtherActor->IsA<APawn>()) return;

	// 一个Pawn有多个碰撞部件(胶囊体、网格...)，每个部件各自Begin/End；这里只在最后一个部件离开
	// (触发盒里已经没有这个Actor的任何部件)时才算离开，否则会提前关门/撤掉选项。
	if (trigger && trigger->IsOverlappingActor(OtherActor)) return;

	passers.Remove(OtherActor);
	UpdateOpenState();
	RemoveMeetOptions(OtherActor);
}

void ADoorElement::RemoveMeetOptions(AActor* actor) {
	APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (actor != playerPawn || !door || door->GetScript() == nullptr) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(interactNameOnly);
		}
	}
}

void ADoorElement::ChooseOpenSide(AActor* approacher) {
	if (!approacher) return;
	// 本地+Y就是墙法线方向(local X=沿墙，见MakeTransform)。触发者在
	// +Y一侧就往-Y开，反之往+Y开——永远往远离触发者的一侧推开。
	float approacherLocalY = GetActorTransform().InverseTransformPosition(approacher->GetActorLocation()).Y;
	openSide = approacherLocalY >= 0.f ? -1.f : 1.f;
}

void ADoorElement::UpdateOpenState() {
	// passers先清理掉已经失效的弱指针，避免悬空Actor一直占着"该开门"的状态。
	for (auto it = passers.CreateIterator(); it; ++it) {
		if (!it->IsValid()) it.RemoveCurrent();
	}

	if (passers.Num() > 0) {
		bWantsOpen = true;
		closeAtTime = -1.f;
	} else if (bWantsOpen) {
		closeAtTime = GetWorld() ? GetWorld()->GetTimeSeconds() + DOOR_CLOSE_DELAY_SECONDS : -1.f;
	}

	// 唤醒：恢复动画评估，重新计空闲帧。
	bAnimPaused = false;
	idleTicks = 0;
	if (doorMesh) doorMesh->bPauseAnims = false;
	SetActorTickEnabled(true);
}

void ADoorElement::Tick(float DeltaTime) {
	Super::Tick(DeltaTime);
	CORE_GUARD_BEGIN("ADoorElement::Tick")

	// 兜底核对：EndOverlap可能漏掉(Pawn在盒内被按距离流式销毁、被隐藏/关碰撞...)，passers里就会留着
	// 已经不在盒里的项，门永远开着。门开着时隔一段时间用触发盒的实际重叠记录核对一次。
	if (passers.Num() > 0 && trigger) {
		passerCheckTimer += DeltaTime;
		if (passerCheckTimer >= DOOR_PASSER_CHECK_INTERVAL) {
			passerCheckTimer = 0.f;
			bool changed = false;
			for (auto it = passers.CreateIterator(); it; ++it) {
				AActor* passer = it->Get();
				if (passer && trigger->IsOverlappingActor(passer)) continue;
				if (passer) RemoveMeetOptions(passer);
				it.RemoveCurrent();
				changed = true;
			}
			if (changed) UpdateOpenState();
		}
	} else {
		passerCheckTimer = 0.f;
	}

	if (closeAtTime >= 0.f && GetWorld() && GetWorld()->GetTimeSeconds() >= closeAtTime) {
		bWantsOpen = false;
		closeAtTime = -1.f;
	}

	float target = bWantsOpen ? 1.f : 0.f;
	float openSeconds = door && door->GetOpenSeconds() > 0.f ? door->GetOpenSeconds() : DOOR_DEFAULT_OPEN_SECONDS;
	float speed = openSeconds > 0.f ? 1.f / openSeconds : 1.f;
	openProgress = FMath::FInterpConstantTo(openProgress, target, DeltaTime, speed);

	ApplyOpenProgress();

	// 挡板：关着挡人，开到阈值以上放行；只在状态变化时切换。
	if (blocker) {
		bool shouldBlock = openProgress < DOOR_BLOCKER_OPEN_THRESHOLD;
		if (shouldBlock != bBlockerEnabled) {
			bBlockerEnabled = shouldBlock;
			blocker->SetCollisionEnabled(shouldBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}

	// 全关且没有待处理的开门请求：多Tick一帧让动画实例评估一次0，之后暂停动画并停Tick，见door.md"性能"一节。
	if (FMath::IsNearlyEqual(openProgress, target) && FMath::IsNearlyEqual(openProgress, 0.f, 0.001f)) {
		if (++idleTicks >= 2) {
			if (doorMesh) doorMesh->bPauseAnims = true;
			bAnimPaused = true;
			SetActorTickEnabled(false);
		}
	} else {
		idleTicks = 0;
	}
	CORE_GUARD_END
}

void ADoorElement::RefreshOptions() {
	if (!door) return;
	cachedOptions.Reset();
	for (const std::string& option : door->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
				UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
			// 玩家正压着触发盒(过滤同OnOverlapBegin)：先清再整组弹出。不能只靠ReplaceOptions——玩家进盒时
			// 这扇门还没有选项的话屏幕上没有这个名字，ReplaceOptions是空操作，要走出去再回来才会出现。
			APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
			if (trigger && playerPawn && door->GetScript() && trigger->IsOverlappingActor(playerPawn)) {
				meetOption->RemoveName(interactNameOnly);
				for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
					meetOption->AddOption(frameworkActor, cachedOptions[idx], interactNameOnly, idx);
				}
			} else {
				meetOption->ReplaceOptions(frameworkActor, interactNameOnly, cachedOptions);
			}
		}
	}
}
