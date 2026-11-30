#include "Element/DoorComponent.h"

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
#include "Engine/SkeletalMesh.h"
#include "Kismet/GameplayStatics.h"

#define DOOR_WORLD_SCALE 1000.f // 地图单位->UE单位，和Building/ZoneWorldScale同一个数值
#define DOOR_DEFAULT_OPEN_SECONDS 0.5f
#define DOOR_CLOSE_DELAY_SECONDS 1.f // 触发盒空了之后延迟这么久才真正关门
// 挡板厚度(UE单位，即厘米)：和墙一样厚(BuildingElement.cpp::BUILDING_WALL_THICKNESS=0.01地图单位=10UE单位)，
// 关着的门把整个门洞堵死。骨骼网格自己的厚度来自资产(按门宽等比)，和这个无关。
#define DOOR_BLOCKER_THICKNESS 10.f
#define DOOR_BLOCKER_OPEN_THRESHOLD 0.5f // 开合度到这个值以上挡板放行
#define DOOR_PASSER_CHECK_INTERVAL 0.5f // 门开着时核对passers的间隔(秒)：EndOverlap漏掉(Pawn被流式销毁等)时靠它自己关上

namespace {
	// 门资产缓存：按软路径缓存已解析的骨骼网格/动画蓝图类，避免每扇门Init()各自Load(近LOD生成会变卡)；
	// 用TWeakObjectPtr避免永久持有资产不被GC。
	TMap<FString, TWeakObjectPtr<USkeletalMesh>> GDoorMeshCache;
	TMap<FString, TWeakObjectPtr<UClass>> GDoorAnimClassCache;

	USkeletalMesh* LoadDoorMesh(const FString& path) {
		if (path.IsEmpty()) return nullptr;
		if (TWeakObjectPtr<USkeletalMesh>* cached = GDoorMeshCache.Find(path)) {
			if (USkeletalMesh* mesh = cached->Get()) return mesh;
		}
		USkeletalMesh* mesh = LoadObject<USkeletalMesh>(nullptr, *path);
		GDoorMeshCache.Add(path, mesh);
		return mesh;
	}

	// 动画蓝图类，加载失败或没配路径回退到UDoorAnimInstance基类(门不动)。
	UClass* LoadDoorAnimClass(const FString& path) {
		if (!path.IsEmpty()) {
			if (TWeakObjectPtr<UClass>* cached = GDoorAnimClassCache.Find(path)) {
				if (UClass* animClass = cached->Get()) return animClass;
			}
			UClass* animClass = LoadClass<UAnimInstance>(nullptr, *path);
			if (animClass) {
				GDoorAnimClassCache.Add(path, animClass);
				return animClass;
			}
			UE_LOG(LogTemp, Warning, TEXT("UForeverDoorComponent: 门动画蓝图加载失败，回退到UDoorAnimInstance: %s"), *path);
		}
		return UDoorAnimInstance::StaticClass();
	}
}

UForeverDoorComponent::UForeverDoorComponent() {
	PrimaryComponentTick.bCanEverTick = true;
}

TMap<const Door*, TWeakObjectPtr<UForeverDoorComponent>> UForeverDoorComponent::componentsByDoor;

UForeverDoorComponent* UForeverDoorComponent::FindForDoor(const Door* door) {
	const TWeakObjectPtr<UForeverDoorComponent>* found = componentsByDoor.Find(door);
	return found ? found->Get() : nullptr;
}

void UForeverDoorComponent::OnComponentDestroyed(bool bDestroyingHierarchy) {
	if (door) {
		const TWeakObjectPtr<UForeverDoorComponent>* found = componentsByDoor.Find(door);
		if (found && found->Get() == this) componentsByDoor.Remove(door);
	}
	// 只销毁父组件时，子组件(门网格/挡板/触发盒)会被提升挂到别处而不是销毁，残留的关着的旧门留在原位，
	// 和新生成的门叠在一起(开了新门，旧门仍挡着)。这里显式销毁。
	TArray<USceneComponent*> children;
	GetChildrenComponents(true, children);
	for (USceneComponent* child : children) {
		if (child && child->GetOuter() == this) child->DestroyComponent();
	}
	doorMesh = nullptr;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UForeverDoorComponent::Init(Door* inDoor) {
	door = inDoor;
	if (!door) return;
	componentsByDoor.Add(door, this);

	// Door::GetYaw()是墙体外法线方向(弧度)——这个组件自己的local X要对齐"沿墙"方向(资产
	// 约定"X轴=沿墙方向")，和法线正好相差90度，见door.md"坐标约定"一节。
	float componentYawDegrees = FMath::RadiansToDegrees(door->GetYaw()) - 90.f;
	SetWorldLocation(FVector(door->GetX() * DOOR_WORLD_SCALE, door->GetY() * DOOR_WORLD_SCALE,
		door->GetZ() * DOOR_WORLD_SCALE));
	SetWorldRotation(FRotator(0.f, componentYawDegrees, 0.f));

	float doorWidth = door->GetWidth() * DOOR_WORLD_SCALE;
	float doorHeight = door->GetHeight() * DOOR_WORLD_SCALE;

	USkeletalMesh* mesh = LoadDoorMesh(UTF8_TO_TCHAR(door->GetMesh().c_str()));
	if (!mesh) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverDoorComponent::Init: 门资产加载失败: %s (交互名=%s)"),
			UTF8_TO_TCHAR(door->GetMesh().c_str()), UTF8_TO_TCHAR(door->GetInteractName().c_str()));
		return;
	}

	// 门实际的宽高由缩放规则决定(见BuildSkeletalDoor)，挡板/触发盒按实际尺寸摆，不一定等于门洞尺寸。
	float actualWidth = doorWidth, actualHeight = doorHeight;
	BuildSkeletalDoor(mesh, doorWidth, doorHeight, actualWidth, actualHeight);
	BuildBlocker(actualWidth, actualHeight);
	BuildTriggerBox(actualWidth, actualHeight);

	interactNameOnly = UTF8_TO_TCHAR(door->GetInteractName().c_str());
	cachedOptions.Reset();
	for (const std::string& option : door->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
}

void UForeverDoorComponent::BuildSkeletalDoor(USkeletalMesh* mesh, float doorWidth, float doorHeight, float& outWidth, float& outHeight) {
	UDoorMeshComponent* comp = NewObject<UDoorMeshComponent>(this, NAME_None, RF_Transient);
	comp->SetSkeletalMeshAsset(mesh);
	if (mesh->GetPhysicsAsset()) {
		// 骨骼网格带Physics Asset：门扇的碰撞盒挂在door骨上，kinematic随动画转动，开着的门扇也挡人。
		// 只做查询碰撞(挡角色/载具)，不模拟物理，也不产生重叠事件(否则会和自己的触发盒互相触发)。
		comp->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		// 第三人称弹簧臂用Camera通道探测：开着的门扇正好横在镜头和角色之间时，镜头会被忽进忽出而闪烁，所以忽略Camera。
		comp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		comp->SetGenerateOverlapEvents(false);
		comp->SetCanEverAffectNavigation(false);
	} else {
		comp->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 没有Physics Asset：只靠BuildBlocker的挡板挡关着的门
	}
	comp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	comp->SetAnimInstanceClass(LoadDoorAnimClass(UTF8_TO_TCHAR(door->GetAnimClass().c_str())));
	// 没渲染的门不评估姿势(省CPU)；刚生成时还没被渲染的初始姿势由下面的同步评估保证是关着的。
	comp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// 门是小物件，不投阴影：骨骼网格的动态阴影会让虚拟阴影图(VSM)每个门都做一遍标记，门多的场景开销很大。
	comp->SetCastShadow(false);	comp->SetupAttachment(this);
	comp->RegisterComponent();

	// 立刻按开合度0同步评估一次姿势，保证第一帧就是关着的。
	comp->InitAnim(true);
	if (UDoorAnimInstance* anim = Cast<UDoorAnimInstance>(comp->GetAnimInstance())) {
		anim->OpenProgress = 0.f;
		anim->OpenSide = openSide;
	}
	comp->TickAnimation(0.f, false);
	comp->RefreshBoneTransforms();

	// 缩放规则(DoorSpec::widthScale/heightScale/thicknessFollowsHeight)：
	//  宽度(X)：widthScale非0直接用，否则=门洞宽/包围盒宽。
	//  高度(Z)：heightScale非0直接用；否则园区门跟随宽度缩放(没有门洞高度的概念)，建筑/房间门=门洞高/包围盒高。
	//  厚度(Y)：thicknessFollowsHeight为false跟随宽度缩放，为true跟随高度缩放。
	// 包围盒中心落在(0,0,实际高/2)，不管资产pivot在哪。
	FBoxSphereBounds bounds = mesh->GetBounds();
	FVector extent = bounds.BoxExtent;
	float scaleX = door->GetWidthScale() > KINDA_SMALL_NUMBER ? door->GetWidthScale()
		: (extent.X > KINDA_SMALL_NUMBER ? doorWidth / (2.f * extent.X) : 1.f);
	float scaleZ;
	if (door->GetHeightScale() > KINDA_SMALL_NUMBER) scaleZ = door->GetHeightScale();
	else if (door->GetKind() == DOOR_KIND_ZONE) scaleZ = scaleX;
	else scaleZ = extent.Z > KINDA_SMALL_NUMBER ? doorHeight / (2.f * extent.Z) : 1.f;
	const bool thicknessFollowsHeight = door->GetThicknessFollowsHeight();
	float scaleY = thicknessFollowsHeight ? scaleZ : scaleX;
	FVector scale(scaleX, scaleY, scaleZ);
	comp->SetRelativeScale3D(scale);
	outWidth = 2.f * extent.X * scaleX;
	outHeight = 2.f * extent.Z * scaleZ;

	comp->SetRelativeLocation(FVector(0.f, 0.f, outHeight * 0.5f) -
		FVector(scale.X * bounds.Origin.X, scale.Y * bounds.Origin.Y, scale.Z * bounds.Origin.Z));

	// 包围盒(网格局部空间，UDoorMeshComponent::CalcBounds里再乘组件变换)：门扇绕铰链(在门洞边缘)转开，最远扫到离门洞
	// 约一个门宽的位置(厚度跟随高度的掀开门是一个门高)，两个方向都可能(OpenSide)，所以Y方向在原厚度上加这么多
	// (世界尺寸要除以Y缩放换回网格局部)；X、Z保持网格自带范围。
	// 默认的包围盒每帧按动画重算，跟不上门扇姿势会被剔除成一帧有一帧无；等比放大又会让包围球过大拖慢阴影/灯光。
	const float sweepWorld = thicknessFollowsHeight ? outHeight : outWidth;
	FVector doorExtent(extent.X, extent.Y + sweepWorld / FMath::Max(scaleY, KINDA_SMALL_NUMBER), extent.Z);
	comp->SetDoorLocalBounds(FBoxSphereBounds(bounds.Origin, doorExtent, doorExtent.Size()));
	comp->UpdateBounds();

	doorMesh = comp;
}

void UForeverDoorComponent::BuildBlocker(float doorWidth, float doorHeight) {
	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	box->SetBoxExtent(FVector(doorWidth * 0.5f, DOOR_BLOCKER_THICKNESS * 0.5f, doorHeight * 0.5f));
	box->SetRelativeLocation(FVector(0.f, 0.f, doorHeight * 0.5f));
	box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	box->SetGenerateOverlapEvents(false);
	box->SetCanEverAffectNavigation(false);
	box->SetHiddenInGame(true);
	box->SetMobility(EComponentMobility::Movable);
	box->SetupAttachment(this);
	box->RegisterComponent();

	blocker = box;
	bBlockerEnabled = true;
}

void UForeverDoorComponent::BuildTriggerBox(float doorWidth, float doorHeight) {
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
	box->SetupAttachment(this);
	box->OnComponentBeginOverlap.AddDynamic(this, &UForeverDoorComponent::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &UForeverDoorComponent::OnOverlapEnd);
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

void UForeverDoorComponent::ResolvePasserIdentity(AActor* actor, Citizen*& outCitizen, bool& outIsPlayer) const {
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

void UForeverDoorComponent::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	// 门只响应Pawn(玩家/市民/载具)：Trigger预设会和WorldStatic/WorldDynamic/PhysicsBody等一切重叠，
	// 建筑碰撞盒、电梯轿厢、被扔出的物品等非Pawn进盒子既不该开门，也可能很久不离开让门常开。
	if (!door || !OtherActor || OtherActor == GetOwner() || !OtherActor->IsA<APawn>()) return;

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

void UForeverDoorComponent::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	if (!OtherActor || !OtherActor->IsA<APawn>()) return;

	// 一个Pawn有多个碰撞部件(胶囊体、网格...)，每个部件各自Begin/End；这里只在最后一个部件离开
	// (触发盒里已经没有这个Actor的任何部件)时才算离开，否则会提前关门/撤掉选项。
	if (trigger && trigger->IsOverlappingActor(OtherActor)) return;

	passers.Remove(OtherActor);
	UpdateOpenState();
	RemoveMeetOptions(OtherActor);
}

void UForeverDoorComponent::RemoveMeetOptions(AActor* actor) {
	APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (actor != playerPawn || !door || door->GetScript() == nullptr) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(interactNameOnly);
		}
	}
}

void UForeverDoorComponent::ChooseOpenSide(AActor* approacher) {
	if (!approacher) return;
	// 组件本地+Y就是墙法线方向(local X=沿墙，见Init里componentYaw=法线yaw-90)。触发者在
	// +Y一侧就往-Y开，反之往+Y开——永远往远离触发者的一侧推开。
	float approacherLocalY = GetComponentTransform().InverseTransformPosition(approacher->GetActorLocation()).Y;
	openSide = approacherLocalY >= 0.f ? -1.f : 1.f;
}

void UForeverDoorComponent::UpdateOpenState() {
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
	SetComponentTickEnabled(true);
}

void UForeverDoorComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CORE_GUARD_BEGIN("UForeverDoorComponent::TickComponent")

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

	// 把开合度写给动画实例，模型怎么动由动画蓝图决定(缓动也在动画蓝图里加)。
	if (doorMesh) {
		if (UDoorAnimInstance* anim = Cast<UDoorAnimInstance>(doorMesh->GetAnimInstance())) {
			anim->OpenProgress = openProgress;
			anim->OpenSide = openSide;
		} else if (!bWarnedAnimClass) {
			bWarnedAnimClass = true;
			UE_LOG(LogTemp, Warning, TEXT("UForeverDoorComponent: 门的动画实例不是UDoorAnimInstance(动画蓝图父类要选DoorAnimInstance)，门不会动: %s"),
				door ? UTF8_TO_TCHAR(door->GetAnimClass().c_str()) : TEXT(""));
		}
	}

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
			SetComponentTickEnabled(false);
		}
	} else {
		idleTicks = 0;
	}
	CORE_GUARD_END
}

void UForeverDoorComponent::RefreshOptions() {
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
