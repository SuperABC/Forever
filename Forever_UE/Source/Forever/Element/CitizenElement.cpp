#include "Element/CitizenElement.h"
#include "map/geometry.h"
#include "Element/StreamFadeComponent.h"

#include "Framework/CoreGuard.h"
#include "common/random.h"

#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverCharacter.h"
#include "Player/ForeverAvatarSubsystem.h"
#include "Engine/GameInstance.h"
#include "UI/MeetOptionWidget.h"

#include "Controller/CitizenController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

#include "populace/citizen.h"
#include "populace/scheduler.h"
#include "story/script.h"
#include "populace/populace.h"
#include "player/player.h"
#include "populace/experience.h"
#include "populace/school.h"
#include "society/organization.h"
#include "map/building.h"
#include "map/room.h"
#include "map/green.h"
#include "common/utility.h"

// 地图单位 -> UE单位，和BuildingElement.cpp的BUILDING_WORLD_SCALE同值(各文件各自维护一份)。
#define CITIZEN_WORLD_SCALE MapGeometry::kMapUnitCm
// 楼层Z起算的"地坪"偏移(UE单位)，和BUILDING_HEIGHT_EPSILON同一个值/同一个理由。
#define CITIZEN_HEIGHT_EPSILON 10.f
// 地板slab厚度(UE单位)，对应BuildingElement.cpp里kSlabThickness(0.02地图单位)。Ground slab中心在楼层底部+半个厚度，
// 站人的表面(slab顶面)比floorBaseZ换算出的楼层底部高一个完整厚度，落脚点必须按顶面算，否则会陷进地板。
#define CITIZEN_GROUND_SLAB_THICKNESS (MapGeometry::kSlabThickness * MapGeometry::kMapUnitCm)
// 街上生成时找路面顶的竖直射线：从路网高度往上/往下各查多少(cm)，路面mesh厚20cm，顶面在路网高度之上。
#define CITIZEN_SPAWN_TRACE_UP 60.f
#define CITIZEN_SPAWN_TRACE_DOWN 20.f
// 靠近检测碰撞盒尺寸(UE单位，纯UE层判定，与Core数据无关)：水平半宽~1.2m，垂直半高~0.9m，贴近"对话交互"的实际范围。
#define CITIZEN_PROXIMITY_HALF_XY 120.f
#define CITIZEN_PROXIMITY_HALF_Z 90.f
// 流式加载尸体时身体中线离地多高(cm，身高缩放前)：仰面躺平的人后背到中线大约这么多，开布娃娃后只塌一小下。
#define CITIZEN_CORPSE_LIFT 20.f

using namespace std;

namespace {
	// 把Floor局部坐标(原点在楼体左下角，未旋转)转成世界坐标，公式同BuildingElement.cpp的ComputeWorldPosition。
	// 函数名在整个Forever模块内必须唯一：UBT的unity build会把多个.cpp拼进同一个翻译单元，
	// 匿名namespace里的同名同签名函数会报重定义(实测踩过)。
	void ComputeCitizenWorldPosition(const Building& building, float localX, float localY,
		float& outWorldX, float& outWorldY) {
		float relX = localX - building.GetBodySizeX() * 0.5f + building.GetBodyOffsetX();
		float relY = localY - building.GetBodySizeY() * 0.5f + building.GetBodyOffsetY();
		float rot = building.GetRotation();
		float c = FMath::Cos(rot), s = FMath::Sin(rot);
		outWorldX = (building.GetPosX() + relX * c - relY * s) * CITIZEN_WORLD_SCALE;
		outWorldY = (building.GetPosY() + relX * s + relY * c) * CITIZEN_WORLD_SCALE;
	}

}

ACitizenElement::ACitizenElement() {
	// 默认关闭Tick：绝大多数citizen静止不动；只有被玩家占有时才打开(见PossessedBy)。
	PrimaryActorTick.bCanEverTick = true;
	SetActorTickEnabled(false);

	// mesh/anim/摄像机/移动/输入全部由基类AForeverCharacter负责。默认禁用移动模式，避免重力/地面检测把Init()摆好的位置挪走；
	// 被玩家占有时切MOVE_Walking，被自己的ACitizenController带着走路时由Controller切换。
	GetCharacterMovement()->SetMovementMode(MOVE_None);

	streamFade = CreateDefaultSubobject<UStreamFadeComponent>(TEXT("StreamFade"));
}

void ACitizenElement::PossessedBy(AController* NewController) {
	Super::PossessedBy(NewController); // AForeverCharacter::PossessedBy：增删Input Mapping Context
	if (CoreGuard::IsSessionFailed()) return;

	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::PossessedBy")
	// 自己的AIController占有：保持MOVE_None和关Tick，Controller开始执行指令时才切换（见CitizenController）。
	if (!Cast<APlayerController>(NewController)) return;

	streamFade->ShowNow(); // 正在渐显/渐隐的市民被玩家接管：立刻完全显示
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);

		// 被玩家占有后，AForeverCharacter::Tick()要每帧跑才能做瞄准摄像机的平滑插值，必须重新打开(UnPossessed里关回)。
	SetActorTickEnabled(true);

	// 被占有期间禁掉自己的proximityBox：自己就是玩家时box和自己的capsule必然常驻重叠，会不停产生自己的Overlap事件。
	if (proximityBox) proximityBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CORE_BOUNDARY_GUARD_END
}

void ACitizenElement::UnPossessed() {
	// 先判断是谁在放手：玩家放手 → 恢复静止状态并让自己的AI Controller重新接管；
	// 自己的AIController被玩家顶掉 → 只是换手，PossessedBy(玩家)马上会把状态设好。
	const bool bPlayerLetGo = Cast<APlayerController>(GetController()) != nullptr;

	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::UnPossessed")
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	if (proximityBox) SetProximityResponse(proximityBox); // 恢复成只对Pawn重叠
	bProximityActive = true; // Trigger预设是开着的；离玩家远的话下一次人口组件检查会关掉
	SetActorTickEnabled(false); // 玩家放手后恢复"静止citizen默认不跑Tick"的省性能状态
	CORE_BOUNDARY_GUARD_END

	Super::UnPossessed(); // AForeverCharacter::UnPossessed：增删Input Mapping Context

	if (CoreGuard::IsSessionFailed()) return;
	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::UnPossessed")
	if (bPlayerLetGo) RepossessAIController();
	CORE_BOUNDARY_GUARD_END
}

void ACitizenElement::RepossessAIController() {
	if (!aiController) return;
	// 不能在UnPossessed调用栈里直接Possess：此时APawn::Controller还没清空，下一帧再接管。
	TWeakObjectPtr<ACitizenElement> weakThis(this);
	if (UWorld* world = GetWorld()) {
		world->GetTimerManager().SetTimerForNextTick([weakThis]() {
			if (ACitizenElement* self = weakThis.Get()) self->EnsureAIController();
		});
	}
}

void ACitizenElement::EnsureAIController() {
	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::EnsureAIController")
	if (!aiController || GetController()) return;
	CoreGuard::RunEngineCall([&]() { aiController->Possess(this); });
	// 引擎在Possess末尾会Restart，把移动模式改回默认的走路。上车时人藏在原地、碰撞关着，没有地面接着，会一直往下掉，
	// 几分钟后掉出世界下限被引擎销毁，玩家就下不了车了：这种情况停住不动(下车时玩家重新占有会切回走路)。
	if (!GetActorEnableCollision()) GetCharacterMovement()->SetMovementMode(MOVE_None);
	CORE_BOUNDARY_GUARD_END
}

void ACitizenElement::WalkTo(const TArray<FVector>& waypoints, Room* destination) {
	if (waypoints.Num() == 0 || !aiController) return;
	EnsureAIController();
	aiController->ClearCommands(); // 新路线取代还没走完的旧路线，不排队
	FCharacterCommand command = FCharacterCommand::MakeFollowPath(waypoints, destination);
	if (citizen) command.speedScale = citizen->GetWalkSpeedFactor(); // 脚本给的speed×该市民固定的0.8~1.2扰动
	aiController->PushCommand(command);
}

void ACitizenElement::WalkToGreen(const TArray<FVector>& waypoints, Green* destination, int32 circle) {
	if (waypoints.Num() == 0 || !aiController) return;
	EnsureAIController();
	aiController->ClearCommands();
	FCharacterCommand command = FCharacterCommand::MakeFollowPathToGreen(waypoints, destination, circle);
	if (citizen) command.speedScale = citizen->GetWalkSpeedFactor();
	aiController->PushCommand(command);
}

void ACitizenElement::FleeFrom(Citizen* target, float speedScale) {
	if (!aiController || !target) return;
	if (aiController->RetargetFlee(target)) return; // 连续受伤：不重新开始，也不发事件
	aiController->ClearCommands();
	aiController->PushCommand(FCharacterCommand::MakeFlee(target, speedScale));
}

Green* ACitizenElement::GetWalkGreen(int32& outCircle) const {
	Green* green = nullptr;
	outCircle = -1;
	if (aiController) aiController->GetCurrentGreenDestination(green, outCircle);
	return green;
}

Room* ACitizenElement::GetWalkDestination() const {
	return aiController ? aiController->GetCurrentDestination() : nullptr;
}

void ACitizenElement::Tick(float DeltaTime) {
	Super::Tick(DeltaTime); // AForeverCharacter::Tick：瞄准摄像机插值，被玩家占有期间必须持续跑
	CORE_GUARD_BEGIN("ACitizenElement::Tick")

	// 走路已经搬到ACitizenController里；这个Actor的Tick只有被玩家占有时才需要（瞄准插值），
	// 其余时候立刻关掉。
	if (!IsPlayerControlled()) SetActorTickEnabled(false);
	CORE_GUARD_END
}

void ACitizenElement::SetupAppearance() {
	UForeverPopulaceFrameworkComponent* inFramework = framework.Get();
	// 当前游戏日期(按生日算年龄用)；全局时钟还没建时退回人口模拟"当前年份"的1月1日。
	Time now(0, 1, 1, Player::kStartHour);
	if (AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(inFramework ? inFramework->GetOwner() : nullptr)) {
		if (Player* player = frameworkActor->GetPlayer(); player && player->GetTime()) now = *player->GetTime();
		else if (Populace* populace = frameworkActor->GetPopulace()) now = Time(populace->GetCurrentYear(), 1, 1, Player::kStartHour);
	}
	UForeverAvatarSubsystem* avatars = GetGameInstance() ? GetGameInstance()->GetSubsystem<UForeverAvatarSubsystem>() : nullptr;

	// 身体：avatar指定了骨骼网格(骨骼和默认身体一致)就用它当角色；否则是默认的小白人(男Manny、女Quinn)加头像方块。
	// 身体和身高要先定，下面按胶囊体半高算落脚点。
	ApplyBodyMesh(citizen->GetGender() == GENDER_FEMALE);
	bool bCustomBody = false;
	if (USkeletalMesh* body = avatars ? avatars->GetCitizenBody(citizen) : nullptr) {
		bCustomBody = ApplyCustomBody(body);
		if (!bCustomBody) {
			UE_LOG(LogTemp, Warning, TEXT("ACitizenElement: avatar \"%s\" of citizen \"%s\" is a skeletal mesh whose bones differ from the default body, using the default body."),
				UTF8_TO_TCHAR(citizen->GetAvatar().c_str()), UTF8_TO_TCHAR(citizen->GetName().c_str()));
		}
	}
	// 身高：成年身高和成长曲线都在Core(Citizen::GetHeight)，这里只管缩放到这么高。Actor存在期间年龄变了不会跟着变，下次生成才更新。
	ApplyHeight(citizen->GetHeight(now));
	// 头像：小白人才有头像方块，按这个市民的头像文件贴上去；没有头像文件时保留默认头像。
	if (avatars && !bCustomBody) SetAvatarTexture(avatars->GetCitizenAvatar(citizen, now));
}

void ACitizenElement::Init(Citizen* inCitizen, UForeverPopulaceFrameworkComponent* inFramework) {
	citizen = inCitizen;
	framework = inFramework;
	if (!citizen) return;

	// 身体和身高要先定，下面按胶囊体半高算落脚点。
	SetupAppearance();

	float worldX = 0.f, worldY = 0.f, worldZ = 0.f;
	if (citizen->HasPosition()) {
		// 反之直接在记录的位置出现——不再随机抖动一次。
		float mapX, mapY, mapZ;
		citizen->GetPosition(mapX, mapY, mapZ);
		worldX = mapX * CITIZEN_WORLD_SCALE;
		worldY = mapY * CITIZEN_WORLD_SCALE;
		// Citizen记录的位置统一是脚底高度(和Core推算行走的路径点一致)，Actor位置是胶囊体中心，抬一个半高。
		worldZ = mapZ * CITIZEN_WORLD_SCALE + GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		// 在街上(不在房间/绿化区里)：路网高度是路面mesh的底面，mesh实际有20cm厚、顶面比它高20cm，直接按路网高度生成，
		// 胶囊体就整个陷在路面实体里(三角面碰撞)，桥上没有地形兜底，被推出时会从底面掉到桥下。向下打一条线找到路面顶，脚底放上去。
		if (!citizen->GetCurrentRoom() && !citizen->GetCurrentGreen()) {
			if (UWorld* world = GetWorld()) {
				FCollisionQueryParams traceParams(SCENE_QUERY_STAT(CitizenSpawnGround), false, this);
				FHitResult hit;
				const FVector feet(worldX, worldY, mapZ * CITIZEN_WORLD_SCALE);
				if (world->LineTraceSingleByChannel(hit, feet + FVector(0.f, 0.f, CITIZEN_SPAWN_TRACE_UP),
					feet - FVector(0.f, 0.f, CITIZEN_SPAWN_TRACE_DOWN), ECC_Visibility, traceParams)) {
					worldZ = hit.ImpactPoint.Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + CITIZEN_HEIGHT_EPSILON * 0.1f;
				}
			}
		}
	}
	else {
		// 换了新房间之后从未在场景里实例化过：房间中心+随机偏移+楼层高度换算落脚点，见
		// ComputeRoomLandingSpot()。算出来立刻写回Citizen，这样"首次随机、此后复用"的
		// 记录在这一步就完成。
		ComputeRoomLandingSpot(citizen->GetCurrentRoom(), worldX, worldY, worldZ);
		citizen->SetPosition(worldX / CITIZEN_WORLD_SCALE, worldY / CITIZEN_WORLD_SCALE,
			(worldZ - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) / CITIZEN_WORLD_SCALE);
	}

	SetActorLocation(FVector(worldX, worldY, worldZ));

	BuildProximityBox();

	// 自己的AI Controller：只在市民被spawn期间存在，EndPlay里销毁。
	if (UWorld* world = GetWorld(); world && !aiController) {
		FActorSpawnParameters params;
		params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		aiController = CoreGuard::RunEngineCall([&]() {
			return world->SpawnActor<ACitizenController>(ACitizenController::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, params);
		});
		if (aiController) CoreGuard::RunEngineCall([&]() { aiController->Possess(this); });
	}
}

void ACitizenElement::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	// Controller随Actor一起销毁，正在执行的指令/路径一并消失。
	if (aiController) {
		aiController->ClearCommands();
		if (GetController() == aiController) aiController->UnPossess();
		aiController->Destroy();
		aiController = nullptr;
	}
	// 不管流式销毁还是被引擎销毁，都要把自己从framework的activeInstances摘掉(TMap的Citizen*键不会被GC置空，悬空指针会让下一次轮询崩溃)。
	// 只处理真正的Destroy()：退出游戏/切关卡/PIE结束时Core的Populace、脚本可能已先释放，citizen指针已悬空，碰它们会崩。
	if (citizen && EndPlayReason == EEndPlayReason::Destroyed) {
		if (UForeverPopulaceFrameworkComponent* owner = framework.Get()) owner->HandleElementEndPlay(citizen, this);
	}
	citizen = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ACitizenElement::BecomeCorpse(const FVector& velocity) {
	if (bCorpse) return;
	bCorpse = true;

	// AI控制器：尸体不走路，正在执行的指令一起丢掉(同EndPlay)。
	if (aiController) {
		aiController->ClearCommands();
		if (GetController() == aiController) aiController->UnPossess();
		aiController->Destroy();
		aiController = nullptr;
	}
	// 靠近检测盒和交互选项：玩家正站在旁边的话，把屏幕上他的选项拿掉。
	if (proximityBox) {
		if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
			if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) meetOption->RemoveName(citizenNameOnly);
		}
		proximityBox->DestroyComponent();
		proximityBox = nullptr;
	}
	cachedOptions.Reset();
	// 识别模式挂在身上的名字标签(UForeverIdentifyComponent::AddTag挂的UWidgetComponent)。
	TArray<UWidgetComponent*> widgets;
	GetComponents<UWidgetComponent>(widgets);
	for (UWidgetComponent* widget : widgets) widget->DestroyComponent();

	// 胶囊体留在原地、不再参与碰撞：人和子弹直接穿过，门这类按Pawn重叠的触发盒当他离开了。
	// (玩家自己死的时候不能关，见AForeverCharacter::StartRagdoll的注释；市民没有那些按胶囊体重叠算的状态。)
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorTickEnabled(false);
	StartRagdoll(velocity);
	// 车直接开过去(Ragdoll预设默认挡车)：AI开的车不会被路上的尸体卡住，也不会把它撞飞。
	if (USkeletalMeshComponent* body = GetMesh()) body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
}

void ACitizenElement::InitCorpse(Citizen* inCitizen, UForeverPopulaceFrameworkComponent* inFramework) {
	citizen = inCitizen;
	framework = inFramework;
	if (!citizen) return;
	SetupAppearance();

	// Core记的是尸体(骨盆)下方的地面。这里再找一次：记下的高度可能是路网底面，当时压着的东西也可能不在了。
	float mapX = 0.f, mapY = 0.f, mapZ = 0.f;
	citizen->GetPosition(mapX, mapY, mapZ);
	FVector ground(mapX * CITIZEN_WORLD_SCALE, mapY * CITIZEN_WORLD_SCALE, mapZ * CITIZEN_WORLD_SCALE);
	if (UWorld* world = GetWorld()) {
		FCollisionQueryParams traceParams(SCENE_QUERY_STAT(CorpseSpawnGround), false, this);
		FHitResult hit;
		if (world->LineTraceSingleByChannel(hit, ground + FVector(0.f, 0.f, CITIZEN_SPAWN_TRACE_UP),
			ground - FVector(0.f, 0.f, CITIZEN_SPAWN_TRACE_UP), ECC_Visibility, traceParams)) {
			ground.Z = hit.ImpactPoint.Z;
		}
	}
	// 躺着放：整个Actor仰面放平(俯仰90度=脸朝上，头指向记下的朝向)，身体中线离地CITIZEN_CORPSE_LIFT(随身高缩放)，
	// 开了布娃娃只会塌一小下，不会从站姿重新倒一遍。
	SetActorLocationAndRotation(ground + FVector(0.f, 0.f, CITIZEN_CORPSE_LIFT * GetActorScale3D().Z),
		FRotator(90.f, citizen->GetCorpseYaw() + 180.f, 0.f));
	BecomeCorpse(FVector::ZeroVector);
}

namespace {
	// 尸体某根骨骼现在的世界位置。布娃娃在模拟时读它的刚体：市民的网格只在看得见时刷新骨骼姿势(OnlyTickPoseWhenRendered)，
	// 尸体多半是在玩家背后、视野外被收回的，读骨骼会拿到倒下之前的旧位置。没有刚体(没开布娃娃)才退回骨骼。
	bool CorpseBoneLocation(const USkeletalMeshComponent* body, FName bone, FVector& out) {
		if (!body) return false;
		if (const FBodyInstance* instance = body->GetBodyInstance(bone); instance && instance->IsValidBodyInstance()) {
			out = instance->GetUnrealWorldTransform().GetLocation();
			return true;
		}
		if (body->GetBoneIndex(bone) == INDEX_NONE) return false;
		out = body->GetBoneLocation(bone);
		return true;
	}
}

FVector ACitizenElement::GetCorpseLocation() const {
	FVector pelvis;
	return CorpseBoneLocation(GetMesh(), TEXT("pelvis"), pelvis) ? pelvis : GetActorLocation();
}

void ACitizenElement::GetCorpseRest(FVector& outGround, float& outYaw) const {
	const FVector pelvis = GetCorpseLocation();
	outGround = pelvis - FVector(0.f, 0.f, CITIZEN_CORPSE_LIFT);
	if (UWorld* world = GetWorld()) {
		// 布娃娃(Ragdoll预设)和市民的胶囊体都不挡Visibility，打到的是地面、楼板或者压着的家具。
		FCollisionQueryParams traceParams(SCENE_QUERY_STAT(CorpseGround), false, this);
		FHitResult hit;
		if (world->LineTraceSingleByChannel(hit, pelvis + FVector(0.f, 0.f, 30.f), pelvis - FVector(0.f, 0.f, 300.f), ECC_Visibility, traceParams)) {
			outGround = hit.ImpactPoint;
		}
	}
	// 躺着的朝向=骨盆指向头的水平方向。人还直着(刚死、或者没法布娃娃)时按"仰面倒下"估：头朝身后。
	outYaw = GetActorRotation().Yaw + 180.f;
	FVector head;
	if (CorpseBoneLocation(GetMesh(), TEXT("head"), head)) {
		const FVector spine = head - pelvis;
		if (spine.SizeSquared2D() > 100.f) outYaw = FMath::RadiansToDegrees(FMath::Atan2(spine.Y, spine.X));
	}
	outYaw = FMath::UnwindDegrees(outYaw);
}

bool ACitizenElement::ComputeRoomLandingSpot(Room* room, float& outWorldX, float& outWorldY, float& outWorldZ) {
	// building必须从room->GetParentBuilding()反查，不能用citizen->GetBuilding()(那是"家"，换房间后不一定同一栋楼)。
	Building* building = room ? room->GetParentBuilding() : nullptr;
	if (!room || !building) return false;

	// 房间中心+随机偏移(抖动±0.2地图单位)，Z用Building::GetFloorWorldZ(room->GetLayer())；
	// actor location是capsule中心，要比楼板高一个capsule半高，脚底才落在楼板上。
	ComputeCitizenWorldPosition(*building, room->GetPosX(), room->GetPosY(), outWorldX, outWorldY);
	// 落脚点抖动也取带种子的流(UE层的GetRandom不包作用域会被计入漏包抽取)。
	CORE_RANDOM_SCOPE("ue.citizen_landing");
	outWorldX += (GetRandom(11) / 10.f - 0.5f) * 0.4f * CITIZEN_WORLD_SCALE;
	outWorldY += (GetRandom(11) / 10.f - 0.5f) * 0.4f * CITIZEN_WORLD_SCALE;
	float floorZ = CITIZEN_HEIGHT_EPSILON + building->GetFloorWorldZ(room->GetLayer()) * CITIZEN_WORLD_SCALE
		+ CITIZEN_GROUND_SLAB_THICKNESS;
	outWorldZ = floorZ + GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	return true;
}

void ACitizenElement::TeleportToRoom(Room* destination) {
	if (!citizen || !destination) return;

	float worldX, worldY, worldZ;
	if (!ComputeRoomLandingSpot(destination, worldX, worldY, worldZ)) return;

	// 瞬移会打断正在走的路(否则走完会回调NotifyArrived把currentRoom改回原来的目标)。
	if (aiController) aiController->ClearCommands();

	SetActorLocation(FVector(worldX, worldY, worldZ));
	citizen->SetCurrentRoom(destination);
	citizen->SetPosition(worldX / CITIZEN_WORLD_SCALE, worldY / CITIZEN_WORLD_SCALE,
		(worldZ - GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) / CITIZEN_WORLD_SCALE);
}

bool ACitizenElement::ComputeGreenLandingSpot(Green* green, int32 circle, FVector& outFeet) {
	if (!green || circle < 0 || circle >= static_cast<int32>(green->GetCircles().size())) return false;
	const Node* center = green->GetCircles()[circle].centerNode;
	if (!center) return false;
	CORE_RANDOM_SCOPE("ue.citizen_landing");
	const std::pair<float, float> point = green->RandomPointInCircle(circle);
	outFeet = FVector(point.first, point.second, center->GetZ()) * CITIZEN_WORLD_SCALE;
	return true;
}

void ACitizenElement::TeleportToGreen(Green* destination, int32 circle) {
	if (!citizen || !destination) return;
	FVector feet;
	if (!ComputeGreenLandingSpot(destination, circle, feet)) return;

	// 同TeleportToRoom：打断正在走的路。
	if (aiController) aiController->ClearCommands();

	SetActorLocation(feet + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	citizen->SetCurrentGreen(destination, circle);
	citizen->SetPosition(feet.X / CITIZEN_WORLD_SCALE, feet.Y / CITIZEN_WORLD_SCALE, feet.Z / CITIZEN_WORLD_SCALE);
}

void ACitizenElement::BuildProximityBox() {
	if (!citizen || proximityBox) return;
	// 没有Scheduler脚本、也没有任何选项就不挂触发盒；之后选项出现时RefreshOptions会补建。
	if ((!citizen->GetScheduler() || !citizen->GetScheduler()->GetScript()) && citizen->GetOptions().empty()) return;

	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	box->SetBoxExtent(FVector(CITIZEN_PROXIMITY_HALF_XY, CITIZEN_PROXIMITY_HALF_XY, CITIZEN_PROXIMITY_HALF_Z));
	SetProximityResponse(box);
	box->SetupAttachment(RootComponent); // RootComponent就是ACharacter自带的CapsuleComponent
	box->OnComponentBeginOverlap.AddDynamic(this, &ACitizenElement::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &ACitizenElement::OnOverlapEnd);
	box->RegisterComponent();
	bProximityActive = true; // 新盒子开着；离玩家远的话下一次人口组件检查会关掉

	// 姓名和选项快照在这里烘焙，Overlap回调绝不解引用citizen；此时game_start广播已跑完，选项已稳定。
	citizenNameOnly = UTF8_TO_TCHAR(citizen->GetName().c_str());

	cachedOptions.Reset();
	for (const std::string& option : citizen->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}

	proximityBox = box;
}

void ACitizenElement::SetProximityResponse(UPrimitiveComponent* box) {
	// 只和Pawn通道(人物胶囊)重叠：回调只认玩家操控的人物(OnOverlapBegin)。原来是Trigger预设对所有通道Overlap，
	// 市民一走，盒子就扫过墙、家具、路面的一个个实例(2026-12-19，同VehicleElement的选项盒)。
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetCollisionResponseToAllChannels(ECR_Ignore);
	box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ACitizenElement::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::OnOverlapBegin")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	// 必须排除OtherActor==this(自己被占有时box与自己的capsule天然重叠)，并要求OtherActor是AForeverCharacter(人物)：
	// 否则开车靠近市民也会弹选项。
	if (!pawn || OtherActor != pawn || OtherActor == this || !Cast<AForeverCharacter>(OtherActor)) return;

	// 把这个市民当前的对话选项(cachedOptions快照)推给MeetOption UI——不解引用citizen，
	// 见citizenNameOnly/cachedOptions字段声明处的安全原则说明。
	ShowOptions();
	CORE_BOUNDARY_GUARD_END
}

void ACitizenElement::SetProximityActive(bool bActive) {
	if (!proximityBox || bActive == bProximityActive) return;
	if (Cast<APlayerController>(GetController())) return; // 被玩家占有：盒子由PossessedBy/UnPossessed管
	bProximityActive = bActive;
	proximityBox->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (bActive) proximityBox->UpdateOverlaps(); // 玩家已经在盒里：补发Begin(弹选项)
}

bool ACitizenElement::IsPlayerInProximity() const {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!proximityBox || !pawn || pawn == this || !Cast<AForeverCharacter>(pawn)) return false;
	return proximityBox->IsOverlappingActor(pawn);
}

void ACitizenElement::ShowOptions() {
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = framework.IsValid() ? Cast<AForeverFrameworkActor>(framework->GetOwner()) : nullptr;
			meetOption->RemoveName(citizenNameOnly); // 先清再加，重复的Begin事件/RefreshOptions不会叠出两份
			for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
				meetOption->AddOption(frameworkActor, cachedOptions[idx], citizenNameOnly, idx);
			}
		}
	}
}

void ACitizenElement::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("ACitizenElement::OnOverlapEnd")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	// 同OnOverlapBegin的过滤。
	if (!pawn || OtherActor != pawn || OtherActor == this || !Cast<AForeverCharacter>(OtherActor)) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(citizenNameOnly);
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void ACitizenElement::RefreshOptions() {
	if (!citizen || bCorpse) return; // 尸体没有交互选项，也不补建检测盒
	cachedOptions.Reset();
	for (const std::string& option : citizen->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
	if (!proximityBox) {
		BuildProximityBox(); // 之前没有脚本/选项没建盒，现在有选项了
		if (!proximityBox) return;
		// 新注册的盒子不会对已经站在里面的玩家发Begin(要等有人动)：静默刷新一次重叠记录，下面按"在盒内"补弹。
		// 不发通知，同ADoorElement::BuildTriggerBox。
		proximityBox->UpdateOverlaps(nullptr, /*bDoNotifies=*/false);
	}
	// 玩家正压着触发盒：直接整组弹出。不能只靠ReplaceOptions——玩家进盒时这个市民还没有选项的话，
	// 屏幕上没有这个名字，ReplaceOptions是空操作，要走出去再回来才会出现。
	if (IsPlayerInProximity()) {
		ShowOptions();
		return;
	}
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = framework.IsValid() ? Cast<AForeverFrameworkActor>(framework->GetOwner()) : nullptr;
			meetOption->ReplaceOptions(frameworkActor, citizenNameOnly, cachedOptions);
		}
	}
}
