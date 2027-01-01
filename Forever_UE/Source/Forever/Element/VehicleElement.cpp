#include "Element/VehicleElement.h"
#include "map/geometry.h"
#include "EngineUtils.h"
#include "Settings/ForeverGameUserSettings.h"

#include "Framework/CoreGuard.h"

#include "traffic/vehicle.h"
#include "traffic/route.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverLampFrameworkComponent.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverCharacter.h"
#include "UI/MeetOptionWidget.h"
#include "UI/ModWidget.h"
#include "Water/WaterQuery.h"

#include "Element/StreamFadeComponent.h"
#include "Element/VehicleWheelFront.h"
#include "Element/VehicleWheelRear.h"
#include "Element/VehicleWheelAnimInstance.h"

#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/ForeverKeyBindingSubsystem.h"
#include "Mod/ModAssetSubsystem.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/ConstructorHelpers.h"

AVehicleElement::AVehicleElement()
{
	PrimaryActorTick.bCanEverTick = true;

	streamFade = CreateDefaultSubobject<UStreamFadeComponent>(TEXT("StreamFade"));
	carMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CarMesh"));
	RootComponent = carMesh;
	carMesh->SetReceivesDecals(false); // 天气地面贴花不画在载具上
	carMesh->SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	// 直接写BodyInstance.bSimulatePhysics字段，不调用SetSimulatePhysics()：后者会查物理材质，
	// 而构造函数在CDO构造阶段(GEngine未初始化)也会跑，会报"GEngine not initialized"。
	// 必须是true(与AWheeledVehiclePawn原版不同)：底盘骨骼在物理资产里不一定是Simulated，
	// 留false车能创建但不响应油门、不受重力(Chaos发现刚体不是Dynamic就跳过整个模拟)，见VehicleElement.md。
	carMesh->BodyInstance.bSimulatePhysics = true;
	carMesh->SetGenerateOverlapEvents(true);
	carMesh->SetCanEverAffectNavigation(false);

	// 纯C++驱动轮子滚动/转向，不需要Animation Blueprint，见VehicleWheelAnimInstance.md。
	carMesh->SetAnimInstanceClass(UVehicleWheelAnimInstance::StaticClass());

	vehicleMovement = CreateDefaultSubobject<UChaosWheeledVehicleMovementComponent>(TEXT("VehicleMovement"));
	vehicleMovement->SetUpdatedComponent(carMesh);
	vehicleMovement->WheelSetups.SetNum(4);
	vehicleMovement->WheelSetups[0].WheelClass = UVehicleWheelFront::StaticClass();
	vehicleMovement->WheelSetups[1].WheelClass = UVehicleWheelFront::StaticClass();
	vehicleMovement->WheelSetups[2].WheelClass = UVehicleWheelRear::StaticClass();
	vehicleMovement->WheelSetups[3].WheelClass = UVehicleWheelRear::StaticClass();

	// 骨骼网格和WheelSetups[i].BoneName故意不在这里赋值，由蓝图子类的CDO提供(时序原因见VehicleElement.md)。

	// 默认扭矩曲线是空的，FillEngineSetup()按它的MaxVal归一化会除0出NaN，所以手写一条普通形状的曲线，
	// 数值只是能跑起来的合理默认(加速手感不满意先调这里)。
	FRichCurve* torqueCurve = vehicleMovement->EngineSetup.TorqueCurve.GetRichCurve();
	torqueCurve->AddKey(0.f, 400.f);
	torqueCurve->AddKey(1890.f, 500.f);
	torqueCurve->AddKey(5730.f, 400.f);
	vehicleMovement->EngineSetup.MaxTorque = 500.f;
	vehicleMovement->EngineSetup.MaxRPM = 5730.f;

	cameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	cameraBoom->SetupAttachment(RootComponent);
	// 骨骼网格原点通常在车轮接地点，不抬高的话镜头会缩进底盘；但偏移跟着车身转，翻车时过大会让相机钻进地里，
	// 所以默认只抬50cm，个别车型可在蓝图子类里覆盖。
	cameraBoom->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	cameraBoom->TargetArmLength = 600.0f;
	cameraBoom->bUsePawnControlRotation = true;

	followCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	followCamera->SetupAttachment(cameraBoom, USpringArmComponent::SocketName);
	followCamera->bUsePawnControlRotation = false;

	// 第一视角相机：插槽名是蓝图填的，构造时还不知道，BeginPlay再挂上去。朝向由UpdateFirstPersonCamera每帧摆(跟着车身歪)。
	firstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	firstPersonCamera->SetupAttachment(RootComponent);
	firstPersonCamera->bUsePawnControlRotation = false;
	firstPersonCamera->bAutoActivate = false;

	// 和AForeverCharacter指向同一份输入资源。
	static ConstructorHelpers::FObjectFinder<UInputAction> moveFinder(
		TEXT("/Game/Blueprint/Player/Input/Actions/IA_Move.IA_Move"));
	if (moveFinder.Succeeded()) {
		moveAction = moveFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction> lookFinder(
		TEXT("/Game/Blueprint/Player/Input/Actions/IA_Look.IA_Look"));
	if (lookFinder.Succeeded()) {
		lookAction = lookFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction> mouseLookFinder(
		TEXT("/Game/Blueprint/Player/Input/Actions/IA_MouseLook.IA_MouseLook"));
	if (mouseLookFinder.Succeeded()) {
		mouseLookAction = mouseLookFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputMappingContext> inputMappingFinder(
		TEXT("/Game/Blueprint/Player/Input/IMC_Default.IMC_Default"));
	if (inputMappingFinder.Succeeded()) {
		inputMapping = inputMappingFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputMappingContext> inputLookMappingFinder(
		TEXT("/Game/Blueprint/Player/Input/IMC_MouseLook.IMC_MouseLook"));
	if (inputLookMappingFinder.Succeeded()) {
		inputLookMapping = inputLookMappingFinder.Object;
	}
}

void AVehicleElement::Init(Vehicle* inVehicle, APawn* inPreviousPawn)
{
	// 外观由蓝图子类决定，这里只记住上下车要用到的两个引用。
	vehicle = inVehicle;
	previousPawn = inPreviousPawn;
	BuildProximityBox();

	// 预置车辆没人操控时刚体处于睡眠、不受重力，会悬在半空直到第一次踩油门才落地，所以生成后主动唤醒一次。
	if (carMesh) carMesh->WakeAllRigidBodies();

	// 没人操控的车必须驻车：Chaos的输入(含SetHandbrakeInput)默认要有Controller才处理、而且每帧处理完就清零，
	// 没人开的车拉手刹根本不生效，轮子自由滚动，停着的车会一直慢慢溜。驻车(SetParked)走ParkingEnabled，
	// 不需要Controller、一直保持。开车的一方(SetDriveInput，玩家和AI每帧都调)会自动解除。
	SetParked(true);
}

void AVehicleElement::SetupMeshOnly(Vehicle* inVehicle, int32 inCarIndex)
{
	if (!inVehicle || !carMesh || !vehicleMovement || meshOnlyBody) return;
	carIndex = inCarIndex;

	// 组件注册之前调用(生成参数的CustomPreSpawnInitalization)：载具移动组件不注册就不会建Chaos载具(没有骨骼网格
	// 也没有轮子骨骼，建了只会报错)，也不Tick；车身(没有网格)不模拟物理。
	vehicleMovement->WheelSetups.Reset();
	vehicleMovement->bAutoRegister = false;
	carMesh->BodyInstance.bSimulatePhysics = false;
	bApplyWaterPhysics = false;

	// 静态网格、骨骼网格都行。缩放和朝向修正加在子组件上，
	// 根组件保持1倍、朝向就是行驶方向，触发盒和相机不受影响。
	// 后面的车厢用transitCars里自己那一节的网格；掉头摆的只是网格转180度，Actor的朝向每节都是行驶方向(下车点、坡度不用另外处理)。
	const std::vector<VehicleMod::TransitCar>& cars = inVehicle->GetTransitCars();
	const VehicleMod::TransitCar* trailing = carIndex > 0 && carIndex <= static_cast<int32>(cars.size()) ? &cars[carIndex - 1] : nullptr;
	const std::string& meshPath = trailing ? trailing->meshPath : inVehicle->GetTransitMeshPath();
	const FModAsset asset = UModAssetSubsystem::Load(this, meshPath, std::string(), TEXT("线路车车身"));
	FVector scale(inVehicle->GetMeshScale());
	float yawOffset = inVehicle->GetMeshYawOffsetDegrees() + (trailing && trailing->reversed ? 180.f : 0.f);
	UPrimitiveComponent* body = nullptr;
	if (USkeletalMesh* skeletal = asset.skeletalMesh) {
		USkeletalMeshComponent* component = NewObject<USkeletalMeshComponent>(this, TEXT("MeshOnlyBody"));
		component->SetSkeletalMesh(skeletal);
		body = component;
	}
	else if (UStaticMesh* mesh = asset.staticMesh) {
		UStaticMeshComponent* component = NewObject<UStaticMeshComponent>(this, TEXT("MeshOnlyBody"));
		component->SetStaticMesh(mesh);
		body = component;
	}
	else {
		if (!meshPath.empty()) {
			UE_LOG(LogTemp, Warning, TEXT("AVehicleElement::SetupMeshOnly: 加载线路车网格失败: %s(第%d节)，用立方体占位"), UTF8_TO_TCHAR(meshPath.c_str()), carIndex);
		}
		// Cube.Cube边长100cm，缩放系数=目标尺寸/100。
		UStaticMeshComponent* component = NewObject<UStaticMeshComponent>(this, TEXT("MeshOnlyBody"));
		component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		float sizeX, sizeY, sizeZ;
		inVehicle->GetSize(sizeX, sizeY, sizeZ);
		scale = FVector(sizeX, sizeY, sizeZ) / 100.f;
		yawOffset = 0.f;
		body = component;
	}
	// 只做查询碰撞(挡人、挡子弹、挡镜头)，不参与物理模拟：车身每帧被直接摆位置，物理碰撞会把别的物体弹飞。
	// 可搭乘的车由Init里的触发盒负责靠近检测。弹簧臂的探测忽略自己这个Actor，坐在车上镜头不会被车身挡。
	body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	body->SetCanEverAffectNavigation(false);
	body->SetReceivesDecals(false); // 只给网格的线路车同样不接天气贴花
	body->SetupAttachment(carMesh);
	body->SetRelativeRotation(FRotator(0.f, yawOffset, 0.f));
	body->SetRelativeScale3D(scale);
	meshOnlyBody = body;
	// 第一视角(只给网格的车没有蓝图可填)：车头网格上有seat_driver插槽(自制载具的约定，座位骨骼/插槽在坐垫上表面中心、人面朝+X)
	// 就用它，眼睛在坐垫上方kMeshOnlyEyeHeight、往前kMeshOnlyEyeForward。后面的车厢不需要(玩家开的是车头)。
	if (carIndex == 0 && firstPersonSocket.IsNone() && body->DoesSocketExist(TEXT("seat_driver"))) {
		constexpr float kMeshOnlyEyeForward = 10.f;
		constexpr float kMeshOnlyEyeHeight = 75.f;
		firstPersonSocket = TEXT("seat_driver");
		firstPersonOffset = FVector(kMeshOnlyEyeForward, 0.f, kMeshOnlyEyeHeight);
	}

	// 搭乘视角：绕模型顶面中心转，臂长按模型大小。
	const FBoxSphereBounds bounds = body->CalcBounds(body->GetRelativeTransform());
	cameraBoom->SetRelativeLocation(bounds.Origin + FVector(0.f, 0.f, bounds.BoxExtent.Z));
	cameraBoom->TargetArmLength = FMath::Max(600.f, bounds.BoxExtent.Size2D());
}

AVehicleElement* AVehicleElement::GetCar(int32 index)
{
	if (index == 0) return this;
	return trailingCars.IsValidIndex(index - 1) && IsValid(trailingCars[index - 1]) ? trailingCars[index - 1].Get() : nullptr;
}

AVehicleElement* AVehicleElement::FindNearestCar(const FVector& location)
{
	AVehicleElement* nearest = this;
	double best = TNumericLimits<double>::Max();
	for (int32 index = 0; index <= trailingCars.Num(); index++) {
		AVehicleElement* car = GetCar(index);
		if (!car || !car->carMesh) continue;
		// 点到车身盒子的距离(在这一节自己的坐标系里量)，站在车身旁边时就是到侧面的距离。带蓝图的车头用车身网格的包围盒。
		const FBox box = car->meshOnlyBody ? car->meshOnlyBody->CalcBounds(car->meshOnlyBody->GetRelativeTransform()).GetBox()
			: car->carMesh->CalcBounds(FTransform::Identity).GetBox();
		const double distance = box.ComputeSquaredDistanceToPoint(car->GetActorTransform().InverseTransformPosition(location));
		if (distance < best) { best = distance; nearest = car; }
	}
	return nearest;
}

void AVehicleElement::SetParked(bool bParked)
{
	// 驻车靠Chaos自己的刹车：轮子的扭矩覆盖(DriveWheelsAtSpeed/BrakeWheels)还在的话会盖掉它，所以先取消。
	if (bParked) ClearWheelOverride();
	if (vehicleMovement) vehicleMovement->SetParked(bParked);
}

void AVehicleElement::PreRegisterAllComponents()
{
	// 只做运动学的载具：组件注册之前关掉Chaos载具组件的注册(和SetupMeshOnly一样)。这时蓝图默认值已经生效、组件还没注册。
	if (bKinematicOnly && vehicleMovement && carMesh) {
		vehicleMovement->WheelSetups.Reset();
		vehicleMovement->bAutoRegister = false;
		carMesh->BodyInstance.bSimulatePhysics = false;
		bApplyWaterPhysics = false;
	}
	Super::PreRegisterAllComponents();
}

void AVehicleElement::BeginPlay()
{
	Super::BeginPlay();
	bPostTickImplemented = GetClass()->IsFunctionImplementedInScript(GET_FUNCTION_NAME_CHECKED(AVehicleElement, ReceivePostTick));
	SetPlayerCameraActive(Cast<APlayerController>(GetController()) != nullptr);
	if (HasFirstPersonView()) {
		firstPersonCamera->AttachToComponent(GetFirstPersonHost(), FAttachmentTransformRules::KeepRelativeTransform, firstPersonSocket);
	}

	// 车灯不进Lumen全局光照(所有载具一律，含mod的蓝图；半径等设计值不动，见.md"车灯不参与间接光照")。
	TInlineComponentArray<ULocalLightComponent*> lights(this);
	for (ULocalLightComponent* light : lights) {
		if (light) light->SetIndirectLightingIntensity(0.f);
	}

	// 重心偏移和轮子半径是蓝图按车型填的参数，放BeginPlay而不是Init(Init只有交通系统生成才调，
	// 直接摆在关卡里的车走不到)。重心：直接改根骨刚体的COM nudge(同APlaneElement::BeginPlay)。
	if (carMesh && !centerOfMassOffset.IsNearlyZero()) {
		carMesh->SetCenterOfMass(centerOfMassOffset);
	}

	// 轮子半径在轮子类的CDO里，Chaos建物理时读CDO，没法按实例改；这里在物理建好之后按轮位覆盖。
	if (vehicleMovement && wheelRadius > 0.f) {
		for (int32 i = 0; i < vehicleMovement->WheelSetups.Num(); i++) vehicleMovement->SetWheelRadius(i, wheelRadius);
	}
	// 转向角和抓地力：写的是这辆车自己的轮子模拟状态(悬挂参数不行，Chaos里悬挂设置指向轮子类CDO，改了所有车一起变)。
	// 约定WheelSetups[0..1]是前轮(见构造函数)。
	if (vehicleMovement && maxSteerAngle > 0.f) {
		for (int32 i = 0; i < FMath::Min(2, vehicleMovement->WheelSetups.Num()); i++) vehicleMovement->SetWheelMaxSteerAngle(i, maxSteerAngle);
	}
	if (vehicleMovement && wheelFriction > 0.f) {
		for (int32 i = 0; i < vehicleMovement->WheelSetups.Num(); i++) vehicleMovement->SetWheelFrictionMultiplier(i, wheelFriction);
	}

	// 水体受力采样点：车身局部包围盒(和触发盒同一个来源)的底面4角(往里收到0.8倍)+底面中心。
	waterSamplePoints.Reset();
	if (carMesh && bApplyWaterPhysics) {
		const FBoxSphereBounds localBounds = carMesh->CalcBounds(FTransform::Identity);
		const FVector origin = localBounds.Origin;
		const FVector extent = localBounds.BoxExtent;
		const float bottomZ = origin.Z - extent.Z;
		waterColumnHeight = FMath::Max(2.f * extent.Z, 10.f);
		waterSamplePoints = {
			FVector(origin.X + extent.X * 0.8f, origin.Y + extent.Y * 0.8f, bottomZ),
			FVector(origin.X + extent.X * 0.8f, origin.Y - extent.Y * 0.8f, bottomZ),
			FVector(origin.X - extent.X * 0.8f, origin.Y + extent.Y * 0.8f, bottomZ),
			FVector(origin.X - extent.X * 0.8f, origin.Y - extent.Y * 0.8f, bottomZ),
			FVector(origin.X, origin.Y, bottomZ),
		};
	}
}

Map* AVehicleElement::GetCoreMap()
{
	AForeverFrameworkActor* framework = cachedFramework.Get();
	if (!framework) {
		framework = Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
		cachedFramework = framework;
	}
	return framework ? framework->GetMap() : nullptr;
}

void AVehicleElement::SetPlayerCameraActive(bool bActive)
{
	// 弹簧臂每帧做一次扫掠，只有玩家坐着/开着的那辆需要；AI开的车和停着的车(路口常有几十辆)不跑(2026-12-19，OPTIMIZATION.md方案B)。
	// 蓝图里自己加的弹簧臂(cameraBoom是C++的)也一起关。
	// 第一视角时用不到弹簧臂，也不跑。
	TArray<USpringArmComponent*> arms;
	GetComponents<USpringArmComponent>(arms);
	for (USpringArmComponent* arm : arms) arm->SetComponentTickEnabled(bActive && !bFirstPersonView);
}

USceneComponent* AVehicleElement::GetFirstPersonHost() const
{
	return meshOnlyBody ? static_cast<USceneComponent*>(meshOnlyBody) : static_cast<USceneComponent*>(carMesh);
}

bool AVehicleElement::HasFirstPersonView() const
{
	const USceneComponent* host = GetFirstPersonHost();
	return !firstPersonSocket.IsNone() && host && host->DoesSocketExist(firstPersonSocket);
}

FRotator AVehicleElement::GetFirstPersonLook() const
{
	return Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator;
}

FRotator AVehicleElement::GetViewRotationWorld() const
{
	if (!Controller) return FRotator(0.f, GetActorRotation().Yaw, 0.f);
	FRotator rotation = bFirstPersonView ? (GetActorQuat() * GetFirstPersonLook().Quaternion()).Rotator() : Controller->GetControlRotation();
	rotation.Roll = 0.f;
	return rotation;
}

void AVehicleElement::SetViewRotationWorld(const FRotator& rotation)
{
	if (!Controller) return;
	const FRotator world(rotation.Pitch, rotation.Yaw, 0.f);
	if (!bFirstPersonView) {
		Controller->SetControlRotation(world);
		return;
	}
	FRotator local = (GetActorQuat().Inverse() * world.Quaternion()).Rotator();
	local.Roll = 0.f;
	Controller->SetControlRotation(local);
}

void AVehicleElement::SetFirstPersonView(bool bFirstPerson)
{
	if (bFirstPerson && !HasFirstPersonView()) bFirstPerson = false;
	if (bFirstPerson == bFirstPersonView) return;

	// 控制器旋转换算：第三视角存世界朝向(Roll恒为0)，第一视角存相对车身的朝向。两边的Roll都丢掉：
	// 第一视角的歪斜来自车身本身(UpdateFirstPersonCamera)，第三视角永远正着。
	if (Controller) {
		FRotator converted = bFirstPerson
			? (GetActorQuat().Inverse() * Controller->GetControlRotation().Quaternion()).Rotator()
			: (GetActorQuat() * GetFirstPersonLook().Quaternion()).Rotator();
		converted.Roll = 0.f;
		Controller->SetControlRotation(converted);
	}
	bFirstPersonView = bFirstPerson;
	followCamera->SetActive(!bFirstPerson);
	firstPersonCamera->SetActive(bFirstPerson);
	SetPlayerCameraActive(Cast<APlayerController>(Controller) != nullptr);
	if (bFirstPerson) UpdateFirstPersonCamera();
}

void AVehicleElement::UpdateFirstPersonCamera()
{
	// 相机挂在插槽上：相对变换=目标(车身坐标)相对插槽(车身坐标)。目标位置=插槽+偏移(偏移按车身坐标)，朝向=GetFirstPersonLook。
	// 插槽按车身(Actor)坐标取：只给网格的车插槽在车身子组件上，子组件自己有朝向修正和缩放，这样一起算进去。
	// 用相对变换而不是每帧设世界朝向：车身被物理挪动时相机跟着父组件一起动，不会比车身晚一帧。
	const FTransform socket = GetFirstPersonHost()->GetSocketTransform(firstPersonSocket, RTS_Actor);
	const FTransform target(GetFirstPersonLook().Quaternion(), socket.GetLocation() + firstPersonOffset);
	const FTransform relative = target.GetRelativeTransform(socket);
	firstPersonCamera->SetRelativeLocationAndRotation(relative.GetLocation(), relative.GetRotation());
}

bool AVehicleElement::AnyCharacterNear(UWorld* world, const FBox& box)
{
	// 本帧场景里的人物(玩家+市民Actor，几十个)，每帧取一次给所有车共用；用位置先粗筛，附近有人才做物理重叠查询。
	static uint64 cachedFrame = 0;
	static TArray<TWeakObjectPtr<ACharacter>> characters;
	static TWeakObjectPtr<UWorld> cachedWorld;
	if (cachedFrame != GFrameCounter || cachedWorld.Get() != world) {
		cachedFrame = GFrameCounter;
		cachedWorld = world;
		characters.Reset();
		for (TActorIterator<ACharacter> it(world); it; ++it) characters.Add(*it);
	}
	for (const TWeakObjectPtr<ACharacter>& weak : characters) {
		const ACharacter* character = weak.Get();
		if (character && box.IsInsideXY(character->GetActorLocation()) && character->GetActorLocation().Z >= box.Min.Z && character->GetActorLocation().Z <= box.Max.Z) return true;
	}
	return false;
}

void AVehicleElement::ApplyWaterForces()
{
	waterImmersion = 0.f;
	if (!bApplyWaterPhysics || bKinematicMode || !carMesh || waterSamplePoints.IsEmpty()) return;
	// IsSimulatingPhysics()对骨骼网格按根骨查body，物理资产配置不同时可能误判，用IsAnySimulatingPhysics()(同ABoatElement)。
	if (!carMesh->IsAnySimulatingPhysics()) return;
	// 刚体睡着了(停稳的车)：没有在动，浮力也不用算(2026-12-19)。
	if (!carMesh->RigidBodyIsAwake()) return;
	const float mass = carMesh->GetMass();
	if (mass <= 0.f) return;
	Map* map = GetCoreMap();
	if (!map) return;

	const double time = GetWorld()->GetTimeSeconds();
	const FTransform transform = carMesh->GetComponentTransform();
	const float gravity = FMath::Abs(GetWorld()->GetGravityZ());
	const float pointCount = static_cast<float>(waterSamplePoints.Num());

	// 浮力：每个采样点代表一根竖柱，按柱子没入水中的比例给向上的力；N个点全没入时合力=重力*waterBuoyancyRatio。
	// 各点不同深度的差给出俯仰/横滚恢复力矩。阻尼项让车落水后不弹，水不往下拉车，所以每点的力不为负。
	float wetness = 0.f;
	for (const FVector& localPoint : waterSamplePoints) {
		const FVector world = transform.TransformPosition(localPoint);
		float surfaceZ = 0.f, bedZ = 0.f;
		if (!ForeverWater::QuerySurface(map, world, time, surfaceZ, bedZ)) continue;
		// 海底/河底隧道里的车：格子有水，但车在地面以下，不在水里(和玩家游泳同一条规则)。
		if (ForeverWater::IsBelowTerrain(map, world)) continue;
		const float submerged = FMath::Clamp((surfaceZ - world.Z) / waterColumnHeight, 0.f, 1.f);
		if (submerged <= 0.f) continue;
		wetness += submerged;
		const float verticalSpeed = carMesh->GetPhysicsLinearVelocityAtPoint(world).Z;
		const float force = FMath::Max(0.f, (mass * gravity * waterBuoyancyRatio * submerged - mass * waterVerticalDamping * verticalSpeed) / pointCount);
		carMesh->AddForceAtLocation(FVector(0.f, 0.f, force), world);
	}
	wetness /= pointCount;
	waterImmersion = wetness;
	if (wetness <= 0.f) return;

	// 水阻：各方向同性，按入水程度缩放(加速度制，乘质量)。
	const FVector velocity = carMesh->GetPhysicsLinearVelocity();
	const FVector decel = velocity * waterLinearDrag + velocity * (velocity.Size() * waterQuadDrag);
	carMesh->AddForce(-decel * (mass * wetness));
	// 角阻尼：角加速度制(bAccelChange)。
	carMesh->AddTorqueInRadians(-carMesh->GetPhysicsAngularVelocityInRadians() * (waterAngularDamping * wetness), NAME_None, true);
}

void AVehicleElement::BuildProximityBox()
{
	if (!vehicle || proximityBox) return;
	// 没有脚本、也没有任何选项就不挂弹选项的触发盒；之后选项出现时RefreshOptions会补建。
	if (!vehicle->GetScript() && vehicle->GetOptions().empty()) return;

	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	FVector boxExtent(250.f, 250.f, 120.f);
	FVector boxCenter = FVector::ZeroVector;
	if (meshOnlyBody || carMesh) {
		// 触发盒取车身自己的局部包围盒再外扩一圈，刚好比模型大一点；不按载具种类区分。没有网格才用上面的固定尺寸。
		// 只给网格的车(SetupMeshOnly)车身没有网格，取显示网格子组件在车身坐标系里的包围盒。
		const FBoxSphereBounds localBounds = meshOnlyBody ? meshOnlyBody->CalcBounds(meshOnlyBody->GetRelativeTransform())
			: carMesh->CalcBounds(FTransform::Identity);
		// 多节车厢的车(只给网格的，或者带蓝图的车头)沿车长方向外扩多少由mod填(transitBoxMarginX)：填负数，相邻两节的盒子才不重叠。
		const float marginX = (meshOnlyBody || !vehicle->GetTransitCars().empty()) ? vehicle->GetTransitBoxMarginX() : 150.f;
		boxExtent = localBounds.BoxExtent + FVector(marginX, 150.f, 50.f);
		boxExtent.X = FMath::Max(boxExtent.X, 10.f);
		boxCenter = localBounds.Origin;
	}
	box->SetBoxExtent(boxExtent);
	box->SetRelativeLocation(boxCenter);
	// 只和Pawn通道(人物胶囊)重叠：回调只认玩家操控的人物。Trigger预设对所有通道都是Overlap，车一边开，盒子一边扫过
	// 路面/轨道ISM的一个个实例、其他车的盒子，每帧几十上百次开始/结束重叠(2026-12-13 traffic 实测约130次/帧)。
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetCollisionResponseToAllChannels(ECR_Ignore);
	box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	box->SetupAttachment(RootComponent);
	box->OnComponentBeginOverlap.AddDynamic(this, &AVehicleElement::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &AVehicleElement::OnOverlapEnd);
	box->RegisterComponent();

	// 只烘焙一份快照，Overlap回调绝不解引用vehicle(同ACitizenElement)；之后脚本增删选项走RefreshOptions重新烘焙(开局的"构建载具"阶段早于game_start广播，靠的也是它)。
	vehicleNameOnly = UTF8_TO_TCHAR(vehicle->GetName().c_str());
	cachedOptions.Reset();
	for (const std::string& option : vehicle->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}

	proximityBox = box;
}

void AVehicleElement::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	CORE_BOUNDARY_GUARD_BEGIN("AVehicleElement::OnOverlapBegin")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	// 必须要求OtherActor是AForeverCharacter(人物)：否则开着车靠近另一辆停着的车也会弹"上车"选项。
	if (!pawn || OtherActor != pawn || OtherActor == this || !Cast<AForeverCharacter>(OtherActor)) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
				UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
			meetOption->RemoveName(vehicleNameOnly, this); // 先清再加，重复的Begin事件不会叠出两份
			for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
				meetOption->AddOption(frameworkActor, cachedOptions[idx], vehicleNameOnly, idx, this);
			}
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void AVehicleElement::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	CORE_BOUNDARY_GUARD_BEGIN("AVehicleElement::OnOverlapEnd")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	// 和OnOverlapBegin同一条过滤，见那边的注释。
	if (!pawn || OtherActor != pawn || OtherActor == this || !Cast<AForeverCharacter>(OtherActor)) return;

	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(vehicleNameOnly, this);
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void AVehicleElement::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 被销毁（流式离开/切回运动学）时把屏幕上这辆车名下的选项撤掉——组件销毁不一定补发End重叠事件。
	if (EndPlayReason == EEndPlayReason::Destroyed && !vehicleNameOnly.IsEmpty() && !bRideMode) HideOptions();
	if (EndPlayReason == EEndPlayReason::Destroyed) {
		for (AVehicleElement* car : trailingCars) if (IsValid(car)) car->Destroy();
	}
	trailingCars.Reset();
	vehicle = nullptr;
	Super::EndPlay(EndPlayReason);
}

bool AVehicleElement::ShouldStreamOut_Implementation(FVector cameraLocation) const
{
	return FVector::Dist(GetActorLocation(), cameraLocation) > streamOutDistance;
}

void AVehicleElement::SetDriveInput(float throttle, float brake, float steer)
{
	ControlDrive(throttle, brake, steer);
}

void AVehicleElement::SetHandbrake(bool bOn)
{
	ControlBrake(bOn);
}

void AVehicleElement::ApplyDriveInput(float throttle, float brake, float steer)
{
	if (!vehicleMovement) return;
	vehicleMovement->SetThrottleInput(throttle);
	vehicleMovement->SetBrakeInput(brake);
	SetParked(false);
	vehicleMovement->SetSteeringInput(steer);
}

void AVehicleElement::ApplyHandbrake(bool bOn)
{
	if (vehicleMovement) vehicleMovement->SetHandbrakeInput(bOn);
}

void AVehicleElement::ControlMove_Implementation(FVector2D axis)
{
	// 有轨载具(沿轨道走，见Core/traffic/rail.md)：W油门、S刹车(停稳后继续按就倒车)，A/D选遇到岔道时靠左/靠右。
	// 输入写进Core的RailState，Route::Update按它推进。
	if (RailState* rail = vehicle ? vehicle->GetRailState() : nullptr) {
		rail->throttle = FMath::Max(0.f, axis.Y);
		rail->brake = FMath::Max(0.f, -axis.Y);
		if (axis.X < -0.5f) rail->preference = -1;
		else if (axis.X > 0.5f) rail->preference = 1;
		return;
	}
	// W/S按正负分别转成油门/刹车(不能把S当负油门，否则无法倒车)，A/D转向。
	if (axis.Y >= 0.f) {
		ControlDrive(axis.Y, 0.f, axis.X);  // W + A/D
	} else {
		ControlDrive(0.f, -axis.Y, axis.X); // S + A/D
	}
}

void AVehicleElement::ControlDrive_Implementation(float throttle, float brake, float steer)
{
	ApplyDriveInput(throttle, brake, steer);
}

void AVehicleElement::ControlLook_Implementation(FVector2D axis)
{
	// 只转相机(cameraBoom的bUsePawnControlRotation)，不转车身。
	if (Controller != nullptr) {
		AddControllerYawInput(axis.X);
		AddControllerPitchInput(axis.Y);
	}
}

void AVehicleElement::ControlBrake_Implementation(bool bPressed)
{
	ApplyHandbrake(bPressed);
}

void AVehicleElement::DriveWheelsAtSpeed(const TArray<int32>& wheels, float targetSpeed, float gain, float maxTorque)
{
	if (!vehicleMovement || bKinematicMode) return;
	if (vehicleMovement->IsParked()) vehicleMovement->SetParked(false);
	bWheelOverride = true;
	// 有非零的目标速度=这一帧有人要车动：记下帧号，Tick里据此不让Chaos把车睡过去(见Tick里的说明)。
	if (FMath::Abs(targetSpeed) > 1.f) wheelDriveDemandFrame = GFrameCounter;
	const float limit = FMath::Max(maxTorque, 0.f);
	for (int32 wheel : wheels) {
		if (!vehicleMovement->WheelSetups.IsValidIndex(wheel)) continue;
		const float torque = FMath::Clamp(gain * (targetSpeed - GetWheelSpeed(wheel)), -limit, limit);
		vehicleMovement->SetTorqueCombineMethod(ETorqueCombineMethod::Override, wheel);
		vehicleMovement->SetBrakeTorque(0.f, wheel);
		vehicleMovement->SetDriveTorque(torque, wheel); // 内部会唤醒刚体
	}
}

void AVehicleElement::BrakeWheels(const TArray<int32>& wheels, float brakeTorque)
{
	if (!vehicleMovement || bKinematicMode) return;
	bWheelOverride = true;
	for (int32 wheel : wheels) {
		if (!vehicleMovement->WheelSetups.IsValidIndex(wheel)) continue;
		vehicleMovement->SetTorqueCombineMethod(ETorqueCombineMethod::Override, wheel);
		vehicleMovement->SetDriveTorque(0.f, wheel);
		vehicleMovement->SetBrakeTorque(FMath::Max(brakeTorque, 0.f), wheel);
	}
}

void AVehicleElement::ClearWheelOverride()
{
	if (!bWheelOverride || !vehicleMovement) return;
	bWheelOverride = false;
	if (bWheelKeepAwake) {
		bWheelKeepAwake = false;
		vehicleMovement->SetYawInput(0.f);
	}
	for (int32 wheel = 0; wheel < vehicleMovement->WheelSetups.Num(); wheel++) {
		vehicleMovement->SetDriveTorque(0.f, wheel);
		vehicleMovement->SetBrakeTorque(0.f, wheel);
		vehicleMovement->SetTorqueCombineMethod(ETorqueCombineMethod::None, wheel);
	}
}

float AVehicleElement::GetWheelSpeed(int32 wheel) const
{
	if (!vehicleMovement || bKinematicMode || !vehicleMovement->Wheels.IsValidIndex(wheel) || !vehicleMovement->Wheels[wheel]) return 0.f;
	if (!vehicleMovement->PhysicsVehicleOutput().IsValid() || !vehicleMovement->PhysicsVehicleOutput()->Wheels.IsValidIndex(wheel)) return 0.f;
	const UChaosVehicleWheel* chaosWheel = vehicleMovement->Wheels[wheel];
	return chaosWheel->GetWheelAngularVelocity() * chaosWheel->GetWheelRadius(); // 弧度/秒 × 厘米
}

FRotator AVehicleElement::GetLookRotationLocal() const
{
	// 只有玩家的控制器旋转才是"镜头朝向"；AI控制器(AVehicleCommandController)的控制旋转没有意义，当成没有镜头。
	if (!Cast<APlayerController>(Controller)) return FRotator::ZeroRotator;
	if (bFirstPersonView) return GetFirstPersonLook().GetNormalized();
	return GetActorTransform().InverseTransformRotation(Controller->GetControlRotation().Quaternion()).Rotator();
}

void AVehicleElement::SetBoneTransform(FName bone, FVector location, FRotator rotation, FVector scale)
{
	if (bone.IsNone()) return;
	boneTransforms.Add(bone, FTransform(rotation, location, scale));
}

void AVehicleElement::ClearBoneTransform(FName bone)
{
	boneTransforms.Remove(bone);
}

void AVehicleElement::SetBoneChainPhase(FName prefix, float phase, int32 stride)
{
	if (prefix.IsNone()) return;
	FBoneChainPhase& chain = boneChains.FindOrAdd(prefix);
	chain.phase = phase;
	chain.stride = FMath::Max(stride, 1);
}

void AVehicleElement::SendVehicleAction(FName action, FName socket)
{
	if (!vehicle || !carMesh || action.IsNone()) return;
	AForeverFrameworkActor* framework = cachedFramework.Get();
	if (!framework) {
		framework = Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
		cachedFramework = framework;
	}
	UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr;
	if (!story) return;
	// 插槽和骨骼都认(GetSocketTransform两种都查)；没有这个名字就退回车身原点。
	const FTransform transform = (!socket.IsNone() && carMesh->DoesSocketExist(socket))
		? carMesh->GetSocketTransform(socket) : carMesh->GetComponentTransform();
	story->NotifyVehicleAction(vehicle, this, TCHAR_TO_UTF8(*action.ToString()), transform.GetLocation(), transform.GetUnitAxis(EAxis::X));
}

void AVehicleElement::DisableWheelBodies()
{
	// SetSimulatePhysics(true)会把Chaos初始化时(FixupSkeletalMesh)特意关掉的轮子刚体也重新打开，
	// 它们会变成独立刚体留在原地；这里再关回去，由Chaos悬挂/动画驱动。
	if (!carMesh || !vehicleMovement) return;
	for (const FChaosWheelSetup& setup : vehicleMovement->WheelSetups) {
		if (setup.BoneName == NAME_None) continue;
		if (FBodyInstance* wheelBody = carMesh->GetBodyInstance(setup.BoneName)) {
			wheelBody->SetInstanceSimulatePhysics(false);
		}
	}
}

void AVehicleElement::SetKinematicMode(bool bKinematic)
{
	if (bKinematicMode == bKinematic || !carMesh) return;
	if (bKinematic) {
		// 先按"还在物理模式"把输入和轮子的扭矩覆盖清掉，再关物理。直接清Chaos的输入，不走ControlDrive事件：
		// 这里是在收场，不是一条驾驶指令。
		ClearWheelOverride();
		ApplyDriveInput(0.f, 0.f, 0.f);
		ApplyHandbrake(false);
		bKinematicMode = true;
		carMesh->SetSimulatePhysics(false);
		// SetSimulatePhysics(false)只关物理资产里类型为Default的碰撞体，类型是Simulated的(飞机的Root就是)照样在模拟：
		// 每帧被摆到时刻表位置后又被重力和地面挤动，搭乘时镜头一直抖。这里把还在模拟的逐个关掉，记下来ResumePhysics时再开。
		kinematicStoppedBodies.Reset();
		for (int32 i = 0; i < carMesh->Bodies.Num(); i++) {
			FBodyInstance* body = carMesh->Bodies[i];
			if (body && body->IsInstanceSimulatingPhysics()) {
				body->SetInstanceSimulatePhysics(false);
				kinematicStoppedBodies.Add(i);
			}
		}
		// 运动学时 Chaos 载具没事可做(远处几十辆线路车都是这样)：关掉它的 Tick，ResumePhysics 时再打开。
		// 原来就关着的(船)不碰，免得 ResumePhysics 把它打开。
		if (vehicleMovement && vehicleMovement->IsComponentTickEnabled()) {
			vehicleMovement->SetComponentTickEnabled(false);
			bMovementTickPaused = true;
		}
		// 线路车(远处跟时刻表走)每帧都在挪：车身的重叠每挪一次都要跟着更新、轮子动画没人看也照算。
		// 运动学期间关掉重叠事件、动画只在被看到时更新，打开物理时恢复。
		// 不要切车身碰撞开关(NoCollision<->原值)：试过，物理公交会满油门原地不动，见.md。
		// 有轨载具(存车线上的火车)和只做运动学的车也一样，它们也一直被直接摆位置(2026-12-21)。
		if (vehicle && (vehicle->GetRoute() || vehicle->IsRailBound() || bKinematicOnly) && !bRouteLiteMode) {
			carMesh->SetGenerateOverlapEvents(false);
			savedAnimTickOption = static_cast<uint8>(carMesh->VisibilityBasedAnimTickOption);
			carMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			bRouteLiteMode = true;
		}
	}
	else {
		bKinematicMode = false;
		LeaveRouteLiteMode();
	}
}

void AVehicleElement::LeaveRouteLiteMode()
{
	if (!bRouteLiteMode || !carMesh) return;
	bRouteLiteMode = false;
	carMesh->SetGenerateOverlapEvents(true); // 构造函数里就是开着的
	carMesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(savedAnimTickOption);
}

void AVehicleElement::ResumePhysics(const FVector& velocity)
{
	if (!carMesh || meshOnlyBody || bKinematicOnly) return; // 只给网格的车、只做运动学的车没有物理
	bKinematicMode = false;
	LeaveRouteLiteMode(); // 先恢复碰撞再开物理
	if (bMovementTickPaused) {
		vehicleMovement->SetComponentTickEnabled(true);
		bMovementTickPaused = false;
	}
	carMesh->SetSimulatePhysics(true);
	for (int32 index : kinematicStoppedBodies) {
		if (carMesh->Bodies.IsValidIndex(index) && carMesh->Bodies[index]) carMesh->Bodies[index]->SetInstanceSimulatePhysics(true);
	}
	kinematicStoppedBodies.Reset();
	DisableWheelBodies();
	carMesh->SetPhysicsLinearVelocity(velocity);
	carMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	carMesh->WakeAllRigidBodies();
}

float AVehicleElement::GetForwardSpeed() const
{
	if (!carMesh || bKinematicMode) return 0.f;
	return FVector::DotProduct(carMesh->GetPhysicsLinearVelocity(), GetActorForwardVector());
}

float AVehicleElement::ComputeWheelbase() const
{
	if (!carMesh || !vehicleMovement || vehicleMovement->WheelSetups.Num() < 4) return 0.f;
	// 约定：WheelSetups[0..1]前轮，[2..3]后轮(见构造函数)。
	auto boneLocal = [this](int32 index) {
		return GetActorTransform().InverseTransformPosition(carMesh->GetBoneLocation(vehicleMovement->WheelSetups[index].BoneName));
	};
	const FVector front = (boneLocal(0) + boneLocal(1)) * 0.5f;
	const FVector rear = (boneLocal(2) + boneLocal(3)) * 0.5f;
	return FMath::Abs(front.X - rear.X);
}

FVector AVehicleElement::GetFrontAxleLocation() const
{
	if (carMesh && vehicleMovement && vehicleMovement->WheelSetups.Num() >= 2 &&
		vehicleMovement->WheelSetups[0].BoneName != NAME_None && vehicleMovement->WheelSetups[1].BoneName != NAME_None) {
		return (carMesh->GetBoneLocation(vehicleMovement->WheelSetups[0].BoneName) +
			carMesh->GetBoneLocation(vehicleMovement->WheelSetups[1].BoneName)) * 0.5f;
	}
	return GetActorLocation() + GetActorForwardVector() * (ComputeWheelbase() * 0.5f);
}

float AVehicleElement::GetMaxSteerAngleDegrees() const
{
	if (!vehicleMovement || vehicleMovement->WheelSetups.Num() == 0) return 0.f;
	if (maxSteerAngle > 0.f) return maxSteerAngle; // 蓝图按车型填的覆盖值(BeginPlay写进前轮)
	TSubclassOf<UChaosVehicleWheel> wheelClass = vehicleMovement->WheelSetups[0].WheelClass;
	if (const UChaosVehicleWheel* wheel = wheelClass ? wheelClass->GetDefaultObject<UChaosVehicleWheel>() : nullptr) {
		return wheel->MaxSteerAngle;
	}
	return 0.f;
}

void AVehicleElement::ShowOptions()
{
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (!playerController) return;
	UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget();
	if (!meetOption) return;

	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	meetOption->RemoveName(vehicleNameOnly, this);
	for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
		meetOption->AddOption(frameworkActor, cachedOptions[idx], vehicleNameOnly, idx, this);
	}
}

void AVehicleElement::HideOptions()
{
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(vehicleNameOnly, this);
		}
	}
}

void AVehicleElement::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	CORE_BOUNDARY_GUARD_BEGIN("AVehicleElement::PossessedBy")
	SetPlayerCameraActive(Cast<APlayerController>(NewController) != nullptr);
	bExitKeyHeld = false; // 上一次下车时的松开事件不一定送到了这辆车

	// 动态按键Context由AForeverPlayerController::BeginPlay常驻加载；这里只加跟本Pawn绑定的移动/视角Context。
	if (APlayerController* playerController = Cast<APlayerController>(NewController)) {
		streamFade->ShowNow(); // 正在渐显/渐隐的车被玩家开走：立刻完全显示
		if (UEnhancedInputLocalPlayerSubsystem* subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(playerController->GetLocalPlayer())) {
			if (!bRideMode) subsystem->AddMappingContext(inputMapping, 0);
			subsystem->AddMappingContext(inputLookMapping, 0);
		}
		if (bRideMode) {
			// 搭乘：车由AI Controller继续开，这里只显示选项(比如停站时的"下车")。
			if (cachedOptions.Num() == 0 && vehicle) RefreshOptions();
			ShowOptions();
		}
		else {
			// 玩家接手驾驶：松开AI可能留下的手刹。有轨载具在Core里记"有人在开"(没人开时Core一直刹车、挡路满2小时送回车位)。
			if (RailState* rail = vehicle ? vehicle->GetRailState() : nullptr) {
				rail->driven = true;
				rail->blockingSeconds = 0.f;
				bRailHudHasLast = false;
			}
			SetParked(false);
			SetHandbrake(false);
			if (hudWidgetClass) {
				if (AForeverPlayerController* foreverController = Cast<AForeverPlayerController>(playerController)) {
					foreverController->ShowModWidget(this, hudWidgetClass, false);
				}
			}
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void AVehicleElement::PawnClientRestart()
{
	Super::PawnClientRestart();

	// APlayerController::OnPossess在PossessedBy之后才SetControlRotation(车身姿态)，所以只能在这里(其后的ClientRestart)改：
	// 车歪着视角就一直歪，翻着则上下颠倒。只保留朝向(yaw)，roll强制归零、pitch放平；之后Look只改yaw/pitch。
	// 第一视角(玩家选了、在驾驶、这辆车有)：控制器旋转改存相对车身的朝向，从正前方开始看；车翻着相机也跟着翻着。
	if (APlayerController* playerController = Cast<APlayerController>(GetController())) {
		const AForeverPlayerController* foreverController = Cast<AForeverPlayerController>(playerController);
		if (!bRideMode && foreverController && foreverController->IsFirstPersonView() && HasFirstPersonView()) {
			SetFirstPersonView(true);
			playerController->SetControlRotation(FRotator::ZeroRotator);
			UpdateFirstPersonCamera();
		}
		else {
			playerController->SetControlRotation(FRotator(-15.f, GetActorRotation().Yaw, 0.f));
		}
	}
}

void AVehicleElement::UnPossessed()
{
	CORE_BOUNDARY_GUARD_BEGIN("AVehicleElement::UnPossessed")
	// 下车/换手：相机换回第三视角(不换算控制器旋转，下车时交通组件会给人摆朝向)。玩家控制器上记的选择不变。
	if (bFirstPersonView) {
		bFirstPersonView = false;
		followCamera->SetActive(true);
		firstPersonCamera->SetActive(false);
	}
	SetPlayerCameraActive(false);
	APlayerController* playerController = Cast<APlayerController>(GetController());
	bExitKeyHeld = false;

	// 油门/刹车/转向是持久状态，玩家失去控制后没人再调Move()，车会按最后的油门一直冲，
	// 所以这里清零油门/转向并拉满刹车。AI Controller换手(以及搭乘模式的玩家)不做：AI每帧自己写输入。
	if (vehicleMovement && playerController && !bRideMode) {
		ClearWheelOverride();
		vehicleMovement->SetThrottleInput(0.f);
		vehicleMovement->SetSteeringInput(0.f);
		vehicleMovement->SetBrakeInput(1.f);
		vehicleMovement->SetParked(true); // 没人开了就驻车，不然刹车输入在低速是倒挡油门，且无Controller时输入不处理
	}

	if (playerController && !bRideMode) {
		if (RailState* rail = vehicle ? vehicle->GetRailState() : nullptr) {
			rail->driven = false;
			rail->throttle = 0.f;
			rail->brake = 0.f;
		}
	}
	if (playerController) {
		if (UEnhancedInputLocalPlayerSubsystem* subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(playerController->GetLocalPlayer())) {
			subsystem->RemoveMappingContext(inputMapping);
			subsystem->RemoveMappingContext(inputLookMapping);
		}
		if (bRideMode) {
			HideOptions();
			bRideMode = false;
		}
		// 这辆车打开的界面(HUD，以及载具蓝图自己ShowWidget的)全部关掉。
		if (AForeverPlayerController* foreverController = Cast<AForeverPlayerController>(playerController)) {
			foreverController->HideModWidgetsOwnedBy(this);
		}
	}
	CORE_BOUNDARY_GUARD_END

	Super::UnPossessed();
}

void AVehicleElement::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 所有载具(车/船/飞机/mod蓝图)的按键都只在这里注册，各种载具通过重写ControlXxx事件决定怎么用，见VehicleElement.md"统一操控"。
	UEnhancedInputComponent* enhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!enhancedInput) return;
	enhancedInput->BindAction(moveAction, ETriggerEvent::Triggered, this, &AVehicleElement::InputMove);
	enhancedInput->BindAction(moveAction, ETriggerEvent::Completed, this, &AVehicleElement::InputMoveStop);
	enhancedInput->BindAction(moveAction, ETriggerEvent::Canceled, this, &AVehicleElement::InputMoveStop);
	enhancedInput->BindAction(lookAction, ETriggerEvent::Triggered, this, &AVehicleElement::InputLook);
	enhancedInput->BindAction(mouseLookAction, ETriggerEvent::Triggered, this, &AVehicleElement::InputMouseLook);
	BindExitInput(enhancedInput); // Q：短按下车，被挡住时长按强制下车

	UGameInstance* gameInstance = GetGameInstance();
	UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (!keyBindings) return;
	// 两态按键：Started=按下，Completed/Canceled=松开。
	auto bindPressRelease = [&](const TCHAR* name, void (AVehicleElement::*pressed)(), void (AVehicleElement::*released)()) {
		UInputAction* action = keyBindings->GetAction(name);
		enhancedInput->BindAction(action, ETriggerEvent::Started, this, pressed);
		enhancedInput->BindAction(action, ETriggerEvent::Completed, this, released);
		enhancedInput->BindAction(action, ETriggerEvent::Canceled, this, released);
	};
	bindPressRelease(TEXT("Handbrake"), &AVehicleElement::InputBrakePressed, &AVehicleElement::InputBrakeReleased);
	bindPressRelease(TEXT("VehiclePrimary"), &AVehicleElement::InputPrimaryPressed, &AVehicleElement::InputPrimaryReleased);
	bindPressRelease(TEXT("VehicleSecondary"), &AVehicleElement::InputSecondaryPressed, &AVehicleElement::InputSecondaryReleased);
	bindPressRelease(TEXT("FreeLook"), &AVehicleElement::InputFreeLookPressed, &AVehicleElement::InputFreeLookReleased);
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("ToggleView")), ETriggerEvent::Started, this, &AVehicleElement::InputToggleView);
	// 滚轮用Triggered而不是Started：连续滚动时按键值每帧都不为0，动作一直处于激活状态，Started只在第一格触发一次，
	// 后面的格都被吞掉(飞机上实测过)；Triggered每个有滚动的帧都触发。
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("ThrottleUp")), ETriggerEvent::Triggered, this, &AVehicleElement::InputWheelUp);
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("ThrottleDown")), ETriggerEvent::Triggered, this, &AVehicleElement::InputWheelDown);
	// 搭乘模式下选项列表的上下/确认(滚轮/F)。
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("MeetOptionUp")), ETriggerEvent::Started, this, &AVehicleElement::MeetOptionFocusUp);
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("MeetOptionDown")), ETriggerEvent::Started, this, &AVehicleElement::MeetOptionFocusDown);
	enhancedInput->BindAction(keyBindings->GetAction(TEXT("MeetOptionSelect")), ETriggerEvent::Started, this, &AVehicleElement::MeetOptionSelect);
}

void AVehicleElement::InputMove(const FInputActionValue& value)
{
	if (!bRideMode) ControlMove(value.Get<FVector2D>());
}

void AVehicleElement::InputMoveStop(const FInputActionValue& value)
{
	if (!bRideMode) ControlMove(FVector2D::ZeroVector);
}

void AVehicleElement::InputLook(const FInputActionValue& value)
{
	ControlLook(value.Get<FVector2D>());
}

void AVehicleElement::InputMouseLook(const FInputActionValue& value)
{
	InputLook(FInputActionValue(UForeverGameUserSettings::ApplyMouseLook(value.Get<FVector2D>())));
}

void AVehicleElement::InputBrakePressed() { if (!bRideMode) ControlBrake(true); }
void AVehicleElement::InputBrakeReleased() { if (!bRideMode) ControlBrake(false); }
void AVehicleElement::InputPrimaryPressed() { if (!bRideMode) ControlPrimary(true); }
void AVehicleElement::InputPrimaryReleased() { if (!bRideMode) ControlPrimary(false); }
void AVehicleElement::InputSecondaryPressed() { if (!bRideMode) ControlSecondary(true); }
void AVehicleElement::InputSecondaryReleased() { if (!bRideMode) ControlSecondary(false); }
void AVehicleElement::InputWheelUp() { if (!bRideMode) ControlWheel(1.f); }
void AVehicleElement::InputWheelDown() { if (!bRideMode) ControlWheel(-1.f); }
void AVehicleElement::InputFreeLookPressed() { ControlFreeLook(true); }
void AVehicleElement::InputFreeLookReleased() { ControlFreeLook(false); }

void AVehicleElement::InputToggleView()
{
	// 搭乘固定第三视角；没有第一视角的车按V也不动(玩家的选择保留，下车后步行照旧)。
	AForeverPlayerController* foreverController = Cast<AForeverPlayerController>(Controller);
	if (bRideMode || !foreverController || !HasFirstPersonView()) return;
	SetFirstPersonView(!bFirstPersonView);
	foreverController->SetFirstPersonView(bFirstPersonView);
}

void AVehicleElement::MeetOptionFocusUp()
{
	if (AForeverPlayerController* pc = Cast<AForeverPlayerController>(GetController())) {
		if (UMeetOptionWidget* meetOption = pc->GetMeetOptionWidget()) meetOption->FocusUp();
	}
}

void AVehicleElement::MeetOptionFocusDown()
{
	if (AForeverPlayerController* pc = Cast<AForeverPlayerController>(GetController())) {
		if (UMeetOptionWidget* meetOption = pc->GetMeetOptionWidget()) meetOption->FocusDown();
	}
}

void AVehicleElement::MeetOptionSelect()
{
	if (AForeverPlayerController* pc = Cast<AForeverPlayerController>(GetController())) {
		if (UMeetOptionWidget* meetOption = pc->GetMeetOptionWidget()) meetOption->ClickFocus();
	}
}

void AVehicleElement::ExitVehicle()
{
	// 搭乘模式下车走公交自己的"下车"选项(脚本alight)，Q键不处理。
	if (bRideMode) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	if (framework && framework->GetTrafficFramework()) {
		framework->GetTrafficFramework()->ExitVehicle(Cast<APlayerController>(GetController()));
	}
}

void AVehicleElement::ForceExitVehicle()
{
	if (bRideMode) return;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	if (framework && framework->GetTrafficFramework()) {
		framework->GetTrafficFramework()->ExitVehicle(Cast<APlayerController>(GetController()), true);
	}
}

void AVehicleElement::BindExitInput(UEnhancedInputComponent* enhancedInput)
{
	UGameInstance* gameInstance = GetGameInstance();
	UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (!enhancedInput || !keyBindings) return;
	UInputAction* exitAction = keyBindings->GetAction(TEXT("ExitVehicle"));
	enhancedInput->BindAction(exitAction, ETriggerEvent::Started, this, &AVehicleElement::ExitKeyPressed);
	enhancedInput->BindAction(exitAction, ETriggerEvent::Completed, this, &AVehicleElement::ExitKeyReleased);
	enhancedInput->BindAction(exitAction, ETriggerEvent::Canceled, this, &AVehicleElement::ExitKeyReleased);
}

void AVehicleElement::ExitKeyPressed()
{
	// 搭乘模式下车走公交自己的"下车"选项，Q键(短按/长按)都不处理。
	if (bRideMode) return;
	bExitKeyHeld = true;
	exitKeyPressTime = GetWorld()->GetRealTimeSeconds();
	// 短按照旧：能下就立刻下车(下车后这辆车不再被玩家控制，UpdateExitHold自然停掉)；被挡住就继续按住等强制下车。
	ExitVehicle();
}

void AVehicleElement::ExitKeyReleased()
{
	bExitKeyHeld = false;
}

void AVehicleElement::UpdateExitHold()
{
	if (!bExitKeyHeld) return;
	if (bRideMode || !IsPlayerControlled()) {
		bExitKeyHeld = false;
		return;
	}
	// 现实时间：和投掷物长按(AForeverCharacter)一样，不受游戏时间倍率影响。
	const double held = GetWorld()->GetRealTimeSeconds() - exitKeyPressTime;
	const float duration = FMath::Max(forceExitHoldSeconds, 0.1f);
	constexpr int32 kForceExitHudKey = 212; // AddOnScreenDebugMessage的key，211是船速HUD(见BoatElement.cpp)
	if (held < duration) {
		if (GEngine) {
			GEngine->AddOnScreenDebugMessage(kForceExitHudKey, 0.1f, FColor::Yellow,
				FString::Printf(TEXT("继续按住Q强制下车 %.0f%%"), held / duration * 100.0));
		}
		return;
	}
	bExitKeyHeld = false;
	if (GEngine) GEngine->RemoveOnScreenDebugMessage(kForceExitHudKey);
	ForceExitVehicle();
}

void AVehicleElement::PushNearbyCharacters()
{
	UWorld* world = GetWorld();
	if (!world || !carMesh || !carMesh->IsCollisionEnabled()) return;

	// 车的包围盒内所有Pawn胶囊。人的胶囊对Vehicle通道是Overlap（ForeverCharacter构造里设的），两边都不产生阻挡/物理接触，
	// 车完全不受人影响；"人被车推着走"在这里手动做：把和车身重叠的人沿最小穿透方向挪出车身，
	// 车往前开时每帧都会穿进去一点再被挪出来，效果就是被车头推着走，不弹开。
	const FBoxSphereBounds bounds = carMesh->Bounds;
	// 先按人物位置粗筛(车身包围盒外扩1.5米，胶囊半径+余量)：附近没人就不发物理查询。停着的车路口常有几十辆，原来每辆每帧查一次。
	if (!AnyCharacterNear(world, bounds.GetBox().ExpandBy(150.f))) return;
	FCollisionQueryParams params(SCENE_QUERY_STAT(VehiclePushCharacters), false, this);
	TArray<FOverlapResult> overlaps;
	if (!world->OverlapMultiByObjectType(overlaps, bounds.Origin, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(bounds.BoxExtent), params)) return;

	TSet<ACharacter*> handled;
	for (const FOverlapResult& overlap : overlaps) {
		UCapsuleComponent* capsule = Cast<UCapsuleComponent>(overlap.GetComponent());
		ACharacter* character = capsule ? Cast<ACharacter>(capsule->GetOwner()) : nullptr;
		if (!character || character->GetRootComponent() != capsule || handled.Contains(character)) continue;
		// 隐藏上车的玩家pawn关了碰撞（SetActorEnableCollision(false)），不能被挪。
		if (!character->GetActorEnableCollision() || !capsule->IsCollisionEnabled()) continue;
		handled.Add(character);

		// 逐个碰撞体查，取穿透最深的：车体之外还可能有跟随动画的碰撞体(SetBoneTransform驱动的骨骼上的，比如炮塔)，
		// carMesh->ComputePenetration只查根骨那一个。
		FMTDResult mtd;
		bool bPenetrating = false;
		for (FBodyInstance* body : carMesh->Bodies) {
			if (!body || !body->IsValidBodyInstance()) continue;
			FMTDResult bodyMtd;
			if (body->OverlapTest(capsule->GetComponentLocation(), capsule->GetComponentQuat(), capsule->GetCollisionShape(), &bodyMtd)
				&& (!bPenetrating || bodyMtd.Distance > mtd.Distance)) {
				mtd = bodyMtd;
				bPenetrating = true;
			}
		}
		if (!bPenetrating) continue;
		FVector adjust = mtd.Direction * (mtd.Distance + 1.f);
		adjust.Z = 0.f; // 只水平推：站在车顶/车边时别把人往上弹
		if (adjust.IsNearlyZero()) continue;
		character->AddActorWorldOffset(adjust, true); // 带扫掠：不会被车推进墙里
	}
}

void AVehicleElement::UpdateFarShadow(float deltaTime) {
	if (farShadowTimer < 0.f) farShadowTimer = 0.25f * static_cast<float>(GetUniqueID() % 16) / 16.f; // 第一次按编号错开
	farShadowTimer -= deltaTime;
	if (farShadowTimer > 0.f) return;
	farShadowTimer = 0.25f;

	const APlayerCameraManager* camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	if (!camera) return;
	const double distSq = FVector::DistSquared(camera->GetCameraLocation(), GetActorLocation());
	if (!bFarShadowOff && distSq > FMath::Square(static_cast<double>(farShadowDistance))) {
		// 只关当前确实在投影的(灯罩等本来就不投影)，回来时只恢复这些。火车每节车厢是单独的Actor，各算各的。
		bFarShadowOff = true;
		TInlineComponentArray<UPrimitiveComponent*> primitives(this);
		for (UPrimitiveComponent* primitive : primitives) {
			if (!primitive || !primitive->CastShadow) continue;
			primitive->SetCastShadow(false);
			farShadowDisabled.Add(primitive);
		}
	}
	else if (bFarShadowOff && distSq < FMath::Square(static_cast<double>(farShadowReturnDistance))) {
		bFarShadowOff = false;
		for (const TWeakObjectPtr<UPrimitiveComponent>& primitive : farShadowDisabled) {
			if (primitive.IsValid()) primitive->SetCastShadow(true);
		}
		farShadowDisabled.Reset();
	}
}

void AVehicleElement::TickActor(float DeltaTime, ELevelTick TickType, FActorTickFunction& ThisTickFunction)
{
	Super::TickActor(DeltaTime, TickType, ThisTickFunction); // 里面调最底层子类的Tick，整串(含蓝图Event Tick)跑完才回来
	if (bPostTickImplemented && IsValid(this)) ReceivePostTick(DeltaTime);
}

void AVehicleElement::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	CORE_BOUNDARY_GUARD_BEGIN("AVehicleElement::Tick")

	ApplyWaterForces(); // 放在!vehicle判断前：关卡里直接摆的车(没有Core Vehicle)也受水

	// 按轮覆盖扭矩时的防睡眠：Chaos载具在"没有控制输入且速度很低"时会主动让整车睡眠，睡着后整套轮子模拟都跳过，
	// 而它只认油门/刹车/转向变化/俯仰/滚转/偏航这几个输入，不认我们按轮覆盖的扭矩——结果是车一停下就再也驱动不了
	// (SetDriveTorque里的唤醒会在同一帧被它的睡眠判定盖掉)。所以这一帧(或上一帧)DriveWheelsAtSpeed给过非零目标速度时，
	// 给一个偏航输入充当"有输入"。偏航输入只对机翼/推进器/扭矩控制起作用，轮式载具都没开，没有别的副作用。
	// 目标速度为0时不给，让停稳的车照常睡眠。只有带控制器(玩家或AI)的车输入才会被处理，按轮驱动本来也只在有人开时用。
	if (vehicleMovement && bWheelOverride) {
		const bool bDemand = GFrameCounter - wheelDriveDemandFrame <= 1;
		if (bDemand != bWheelKeepAwake) {
			bWheelKeepAwake = bDemand;
			vehicleMovement->SetYawInput(bDemand ? 1.f : 0.f);
		}
	}
	UpdateExitHold();
	UpdateLights();
	UpdateFarShadow(DeltaTime);
	if (bFirstPersonView) UpdateFirstPersonCamera();

	if (!vehicle) return;

	if (IsFollowingRoute()) {
		// 远处的线路车降频摆位(2026-12-19)：没被看到、也不是玩家坐着的，每4帧摆一次(按Actor编号错开)。摆位次数少了，
		// 车身刚体位置、子组件变换、重叠都跟着少；转回视野那一帧照常对齐。
		const bool bPlayerRiding = Cast<APlayerController>(GetController()) != nullptr;
		if (!bPlayerRiding && !WasRecentlyRendered(0.2f) && (GFrameCounter + GetUniqueID()) % 4 != 0) {
			if (IsPlayerCharacterNear()) PushNearbyCharacters();
			return;
		}
		// 远处的线路车：Route::Update用地图单位写transform，这里乘1000换成UE单位(同交通组件的TRAFFIC_WORLD_SCALE)。
		// 后面的车厢用Core沿线路往后量好的位姿(Vehicle::GetCarPoses，同一套单位)。
		Vehicle::CarPose pose;
		if (carIndex == 0) {
			vehicle->GetTransform(pose.x, pose.y, pose.z, pose.yaw);
			pose.pitch = vehicle->GetPitch();
		}
		else {
			const std::vector<Vehicle::CarPose>& poses = vehicle->GetCarPoses();
			if (carIndex > static_cast<int32>(poses.size())) return; // 时刻表还没推进过
			pose = poses[carIndex - 1];
		}
				SetActorLocationAndRotation(FVector(pose.x, pose.y, pose.z) * MapGeometry::kMapUnitCm, FRotator(pose.pitch, pose.yaw, 0.f),
			false, nullptr, ETeleportType::TeleportPhysics);
		// 玩家在开的有轨载具：左上角显示速度、道岔选择、前方占用(同飞机/船的HUD做法，key 212)。
		if (carIndex == 0 && bPlayerRiding && !bRideMode && GEngine) {
			if (const RailState* rail = vehicle->GetRailState()) {
				const FVector location = GetActorLocation();
				const float kmh = (bRailHudHasLast && DeltaTime > 0.f) ? FVector::Dist(location, railHudLastLocation) / DeltaTime * 0.036f : 0.f;
				railHudLastLocation = location;
				bRailHudHasLast = true;
				GEngine->AddOnScreenDebugMessage(212, 0.1f, FColor::White, FString::Printf(TEXT("速度 %d km/h  %s  道岔：%s%s"),
					FMath::RoundToInt(kmh), rail->speed < -1e-6f ? TEXT("倒车") : TEXT("前进"),
					rail->preference < 0 ? TEXT("靠左") : TEXT("靠右"), rail->blockedAhead ? TEXT("  前方占用") : TEXT("")));
			}
		}
		// 人物胶囊对载具是重叠不是阻挡，挡人全靠PushNearbyCharacters。远处几十辆线路车每帧都做一次重叠查询太贵，
		// 只在玩家步行的人物靠近时推(不推的话停站的飞机/火车人能直接穿过去)。
		if (IsPlayerCharacterNear()) PushNearbyCharacters();
		return;
	}

	if (carIndex > 0) return; // 写回Core的位姿是车头的
	PushNearbyCharacters();

	FVector location = GetActorLocation();
	// 线路公交的Core位姿用地图单位（Route::Update的约定，和停车场车辆的UE单位不同）；物理段由这里写回，
	// 切回时刻表时Route::Update会直接覆盖。
	const float scale = vehicle->GetRoute() ? 0.001f : 1.f;
	vehicle->SetTransform(location.X * scale, location.Y * scale, location.Z * scale, GetActorRotation().Yaw);
	CORE_BOUNDARY_GUARD_END
}

bool AVehicleElement::IsPlayerCharacterNear() const
{
	const ACharacter* character = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!character || !carMesh) return false;
	// 车身包围盒外扩一个余量：人贴上来之前就开始推，推的时候顺带把附近的市民也挪出车身。
	constexpr float kNearMargin = 500.f;
	return carMesh->Bounds.GetBox().ExpandBy(kNearMargin).IsInsideOrOn(character->GetActorLocation());
}

bool AVehicleElement::IsFollowingRoute() const
{
	// 有轨载具(Core沿轨道推进，见Core/traffic/rail.md)和线路车一样读Core位姿。
	return bKinematicMode && vehicle && ((vehicle->GetRoute() && !vehicle->IsPhysicsDriven()) || vehicle->IsRailBound());
}

bool AVehicleElement::IsRoadVehicle() const
{
	if (!bRoadVehicle) return false;
	const Route* route = vehicle ? vehicle->GetRoute() : nullptr;
	return !route || route->UsesRoadnet();
}

bool AVehicleElement::IsInUse() const
{
	if (IsPlayerControlled()) return true;
	if (vehicle && vehicle->GetRoute()) return true;
	if (!GetController()) return false;
	return !vehicle || vehicle->GetParkState() != Vehicle::ParkState::Parked; // 关卡里直接摆的车(没有Core车)有控制器就算在用
}

void AVehicleElement::UpdateLights()
{
	AForeverFrameworkActor* framework = cachedFramework.Get();
	if (!framework) {
		framework = Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
		cachedFramework = framework;
	}
	UForeverLampFrameworkComponent* lamps = framework ? framework->GetLampFramework() : nullptr;
	const float night = lamps ? lamps->GetBrightness() : 0.f; // 和路灯同一个时间段
	const float brightness = IsInUse() ? night : 0.f;
	if (brightness == lightBrightness && bKinematicMode == bLightKinematic) return;
	lightBrightness = brightness;
	bLightKinematic = bKinematicMode;
	SetLightBrightness(brightness, bKinematicMode);
}

void AVehicleElement::EnsureOptionsForPlayer(APawn* player) {
	if (!vehicle || !proximityBox || !player || !proximityBox->IsOverlappingActor(player)) return;
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	UMeetOptionWidget* meetOption = playerController ? playerController->GetMeetOptionWidget() : nullptr;
	if (!meetOption) return;
	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	meetOption->RemoveName(vehicleNameOnly, this);
	for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
		meetOption->AddOption(frameworkActor, cachedOptions[idx], vehicleNameOnly, idx, this);
	}
}

void AVehicleElement::RefreshOptions() {
	if (!vehicle) return;
	for (AVehicleElement* car : trailingCars) if (IsValid(car)) car->RefreshOptions(); // 每节车厢各自显示
	cachedOptions.Reset();
	for (const std::string& option : vehicle->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
	const bool bNewBox = !proximityBox;
	if (bNewBox) BuildProximityBox(); // 之前没有脚本/选项没建盒，现在有选项了
	if (bRideMode) {
		// 搭乘中：ReplaceOptions 在名下没有按钮时是空操作（上车被撤掉后列表为空，再加"下车"就丢了），
		// 所以直接先清再加。
		ShowOptions();
		return;
	}
	if (!proximityBox) return;
	// 新注册的盒子不会对已经站在里面的玩家发Begin(要等有人动)：静默刷新一次重叠记录，下面按"在盒内"补弹。
	if (bNewBox) proximityBox->UpdateOverlaps(nullptr, /*bDoNotifies=*/false);
	// 玩家(步行人物，同OnOverlapBegin的过滤)正压着触发盒：直接整组弹出。不能只靠ReplaceOptions——玩家进盒时
	// 这辆车还没有选项的话屏幕上没有这个名字，ReplaceOptions是空操作，要走出去再回来才会出现。
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (pawn && pawn != this && Cast<AForeverCharacter>(pawn) && proximityBox->IsOverlappingActor(pawn)) {
		EnsureOptionsForPlayer(pawn);
		return;
	}
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
				UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
			meetOption->ReplaceOptions(frameworkActor, vehicleNameOnly, cachedOptions, this);
		}
	}
}
