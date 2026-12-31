#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "VehicleElement.generated.h"

class Vehicle;
class Room;
class Map;
class AForeverFrameworkActor;
class AVehicleCommandController;
class UModWidget;
class UForeverTrafficFrameworkComponent;
class USkeletalMeshComponent;
class UChaosWheeledVehicleMovementComponent;
class USpringArmComponent;
class UCameraComponent;
class UBoxComponent;
class UPrimitiveComponent;
class UStreamFadeComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
struct FHitResult;

// 一辆车在场景里对应的Actor：Chaos真实物理驾驶/相机/输入，所有车型公用，不写死外观。
// 每种车型的外观(骨骼网格、轮子骨骼名)是继承本类的蓝图子类，VehicleMod::blueprintPath指向它，
// 原因和流程见VehicleElement.md。
UCLASS(Blueprintable)
class FOREVER_API AVehicleElement : public APawn
{
	GENERATED_BODY()

public:
	AVehicleElement();

	// 由UForeverTrafficFrameworkComponent生成车辆时调用一次：绑定对应的Vehicle，预置车辆没人上车时
	// inPreviousPawn传nullptr。外观由蓝图子类决定，与这里无关。会建好proximity box(靠近弹"上车"选项)。
	void Init(Vehicle* inVehicle, APawn* inPreviousPawn);

	// mod 没给载具蓝图、只给了 transitMeshPath(或什么都没给)的线路车：交通组件用本类本身生成，在生成参数的
	// CustomPreSpawnInitalization 里(组件注册之前)调这个。不要轮子和 Chaos(载具移动组件不注册)、车身不模拟物理，
	// 按 transitMeshPath/meshTransform 挂一个只显示的网格子组件(没有网格就是按 sizeX/Y/Z 缩放的立方体)。之后一直是运动学。
	// 多节车厢(VehicleMod::transitCars)每节各是一个这样的Actor，共用同一个Vehicle：inCarIndex=0是车头，k是后面第k节。
	void SetupMeshOnly(Vehicle* inVehicle, int32 inCarIndex = 0);
	bool IsMeshOnly() const { return meshOnlyBody != nullptr; }

	// ---- 多节车厢(见VehicleElement.md"多节车厢") ----
	// 第几节：0=车头(单节的车都是0)。
	int32 GetCarIndex() const { return carIndex; }
	// 车头记着后面的车厢(从前往后)：车头刷新选项时一起刷，车头被销毁时一起销毁。只对车头调。
	void AddTrailingCar(AVehicleElement* car) { trailingCars.Add(car); }
	// 整列车里的某一节(0=自己)，没有返回nullptr。只对车头调。
	AVehicleElement* GetCar(int32 index);
	// 整列车里车身离location最近的一节(单节的车就是自己)。只对车头调。
	AVehicleElement* FindNearestCar(const FVector& location);
	// 撤掉屏幕上这个Actor名下的选项(不影响别的车厢)。
	void HideOptions();

	// 由UForeverTrafficFrameworkComponent::ApplyEnterVehicle在真正上车那一刻调用：记住
	// 上车前被占有的pawn，下车时(ExitVehicle)要恢复谁。
	void SetPreviousPawn(APawn* inPreviousPawn) { previousPawn = inPreviousPawn; }

	// 置空vehicle指针(Vehicle所有权在Traffic身上，这里不delete，同ACitizenElement::EndPlay)。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PossessedBy(AController* NewController) override;
	virtual void PawnClientRestart() override; // 上车后摆正视角(见cpp)
	virtual void UnPossessed() override;
	// 弹簧臂只在玩家坐着/开着、并且是第三视角时跑(PossessedBy/UnPossessed/BeginPlay/切视角时按控制器调)。
	void SetPlayerCameraActive(bool bActive);

	// ---- 第一视角(2026-12-20，见VehicleElement.md"第一视角") ----
	// 驾驶时第一视角相机的位置：车身网格(CarMesh)上的插槽或骨骼名，再加firstPersonOffset。载具蓝图按车型填。
	// 留空(或网格上没有这个名字)=这辆车没有第一视角，驾驶时一律第三视角；搭乘(乘客)不管有没有都是第三视角。
	// 只给网格的车(SetupMeshOnly，比如火车)没有蓝图可填：车头网格上有seat_driver插槽就默认用它(2026-12-21)，相机挂在车身子组件上。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera")
	FName firstPersonSocket;
	// 相机离插槽的偏移(UE单位)，按车身坐标(+X车头、+Y右、+Z上)算，不随插槽自己的朝向转。座位骨骼在坐垫上，眼睛大约再高70多。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera")
	FVector firstPersonOffset = FVector::ZeroVector;
	// 现在是不是第一视角(玩家在开、选了第一视角、这辆车有第一视角)。蓝图用它区分两种视角下镜头怎么处理。
	UFUNCTION(BlueprintPure, Category = "Camera")
	bool IsFirstPersonView() const { return bFirstPersonView; }
	// 这辆车有没有第一视角(firstPersonSocket填了并且网格上有)。
	bool HasFirstPersonView() const;
	// 玩家视角的世界朝向(只有Yaw/Pitch，Roll=0)和反过来设置它。第一视角时控制器旋转存的是相对车身的朝向，存档读写走这两个。
	FRotator GetViewRotationWorld() const;
	void SetViewRotationWorld(const FRotator& rotation);
	// 本帧有没有人物(玩家/市民Actor)的位置在box内(只看位置，粗筛用)。
	static bool AnyCharacterNear(UWorld* world, const FBox& box);

	Vehicle* GetVehicle() const { return vehicle; }
	USkeletalMeshComponent* GetCarMesh() const { return carMesh; }
	UChaosWheeledVehicleMovementComponent* GetVehicleMovement() const { return vehicleMovement; }

	// 油门/刹车/转向/手刹的统一入口：玩家WASD(ControlMove的默认实现)和AI Controller(AVehicleCommandController)
	// 走同一条路。它们只是转发给可重写的ControlDrive/ControlBrake事件(见下面"统一操控")，所以蓝图或C++子类
	// 重写这两个事件之后，AI开这辆车和玩家开走的是同一套逻辑。
	void SetDriveInput(float throttle, float brake, float steer);
	void SetHandbrake(bool bOn);

	// ---- 流式销毁(2026-12-15，见VehicleElement.md"流式销毁") ----
	// 现在可不可以把这辆车从场景里收回。交通组件每帧问(玩家在开的、线路车不问)，返回true就渐隐后销毁，
	// 渐隐途中变回false就淡回来。cameraLocation=玩家相机的世界坐标。默认：离相机超过streamOutDistance。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Streaming")
	bool ShouldStreamOut(FVector cameraLocation) const;
	// 默认判断用的距离(UE单位，直线距离)。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vehicle|Streaming")
	float streamOutDistance = 16000.f;
	// 生成/销毁时的渐显渐隐。
	UStreamFadeComponent* GetStreamFade() const { return streamFade; }

	// ---- 统一操控(2026-12-10，见VehicleElement.md"统一操控") ----
	// 所有按键只在本类的SetupPlayerInputComponent里注册一次；每种输入对应下面一个事件，蓝图子类和C++子类
	// (C++里重写XXX_Implementation)按需重写，不重写的就是默认行为。本类不认识任何具体车型。
	// 搭乘模式(bRideMode)下除ControlLook/ControlFreeLook外都不触发。

	// WASD(IA_Move)：axis.X=右(D)为正，axis.Y=前(W)为正；松开时会再触发一次(0,0)。
	// 默认：Y>=0 -> ControlDrive(Y, 0, X)；Y<0 -> ControlDrive(0, -Y, X)。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlMove(FVector2D axis);
	// 抽象驾驶指令(油门0~1、刹车0~1、转向-1~1)：玩家(ControlMove的默认实现)和AI(SetDriveInput)都走这里。
	// 默认：ApplyDriveInput(原样交给Chaos的油门/刹车/转向，刹车在低速时是倒挡)。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlDrive(float throttle, float brake, float steer);
	// 鼠标/手柄视角。默认：只转相机(控制器旋转)，不转车身。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlLook(FVector2D axis);
	// 空格(Handbrake)按下/松开；AI的SetHandbrake也走这里。默认：ApplyHandbrake。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlBrake(bool bPressed);
	// 鼠标左键(VehiclePrimary)/右键(VehicleSecondary)按下/松开。默认什么都不做。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlPrimary(bool bPressed);
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlSecondary(bool bPressed);
	// 滚轮(ThrottleUp/ThrottleDown)：每个有滚动的帧触发一次，direction=+1上/-1下。默认什么都不做。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlWheel(float direction);
	// C键(FreeLook)按下/松开。默认什么都不做。
	UFUNCTION(BlueprintNativeEvent, Category = "Vehicle|Control")
	void ControlFreeLook(bool bPressed);

	// ---- 给蓝图/子类调用的通用接口(不含任何车型判断) ----

	// 把油门/刹车/转向原样交给Chaos(ControlDrive的默认实现)，并解除驻车。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void ApplyDriveInput(float throttle, float brake, float steer);
	// Chaos手刹(ControlBrake的默认实现)。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void ApplyHandbrake(bool bOn);
	// 让一组轮子(WheelSetups下标)按目标线速度转(UE单位/秒，正=前进)：每个轮子的驱动扭矩=gain*(目标-当前轮缘线速度)，
	// 限幅到±maxTorque(牛·米)，覆盖引擎给这个轮子的扭矩，并清掉这个轮子的刹车覆盖、解除驻车。要每帧(或每次指令变化)调。
	// 两组轮子给不同的目标速度就是差速转向。只在有控制器(玩家或AI)时可靠：目标速度非零的帧会顺带阻止Chaos让整车睡眠(见Tick)。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void DriveWheelsAtSpeed(const TArray<int32>& wheels, float targetSpeed, float gain, float maxTorque);
	// 给一组轮子刹车扭矩(牛·米)，驱动扭矩覆盖成0。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void BrakeWheels(const TArray<int32>& wheels, float brakeTorque);
	// 取消所有轮子的扭矩覆盖，回到Chaos自己的引擎/刹车。没人开(驻车/UnPossessed)和切运动学时本类会自己调。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void ClearWheelOverride();
	// 某个轮子的轮缘线速度(UE单位/秒，正=前进)；下标无效或物理还没起来返回0。
	UFUNCTION(BlueprintPure, Category = "Vehicle|Actuator")
	float GetWheelSpeed(int32 wheel) const;
	// 镜头(玩家控制器的旋转)相对车身的朝向；不是玩家在开(没人开/AI在开)返回0。Yaw正=镜头朝车头右侧，Pitch正=朝上。
	// 第一视角时就是第一视角相机相对车身的朝向(GetFirstPersonLook)。
	UFUNCTION(BlueprintPure, Category = "Vehicle|Actuator")
	FRotator GetLookRotationLocal() const;

	// 给任意骨骼叠加一个局部变换(在骨骼自己的参考姿势坐标系里：先缩放、再旋转、再平移)，一直保持到再次设置或ClearBoneTransform。
	// 由UVehicleWheelAnimInstance每帧应用。物理资产里设成"跟随动画"(Kinematic)的碰撞体会跟着骨骼一起动。
	// 通用的骨骼驱动：炮塔、机械臂、车门、液压杆都用它，本类不区分是什么。轮子骨骼(WheelSetups里的)不要用它，轮子由物理驱动。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void SetBoneTransform(FName bone, FVector location, FRotator rotation, FVector scale);
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void ClearBoneTransform(FName bone);
	// 骨骼链位移：名字以prefix开头的骨骼按名字排序成一圈(必须同一个父骨骼)，每根向后数第stride根的参考姿势插值，
	// 插值比例=phase的小数部分。phase每走过1，每根骨骼正好到了第stride根的位置，画面和phase=0相同，所以phase可以一直累加。
	// 履带板、传送带、链条用：stride=同型的板隔几块重复一次。SetBoneTransform的批量版(一条链几十上百根，逐根调太慢)。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void SetBoneChainPhase(FName prefix, float phase, int32 stride = 1);
	// 给这辆车自己的脚本发actor_event事件(见Dependence/story/event.md)：$$local.name=action，
	// position/direction=socket(插槽或骨骼名，NAME_None=车身原点)的世界位置和朝向(+X)，vehicle=载具名。脚本再执行Change。
	UFUNCTION(BlueprintCallable, Category = "Vehicle|Actuator")
	void SendVehicleAction(FName action, FName socket);

	// 动画实例每帧读(游戏线程)。
	const TMap<FName, FTransform>& GetBoneTransforms() const { return boneTransforms; }
	struct FBoneChainPhase { float phase = 0.f; int32 stride = 1; };
	const TMap<FName, FBoneChainPhase>& GetBoneChains() const { return boneChains; }
	// 驻车(Chaos ParkingEnabled)：不需要Controller、一直保持。没人开的车必须开着，SetDriveInput会自动解除。
	void SetParked(bool bParked);

	// 搭乘模式(公交：玩家当乘客)：Possess之前设置。PossessedBy只加视角Context(WASD无效)，常驻显示
	// 这辆车的选项(停站时的"下车")；Move/手刹/Q键全部忽略；换手时不刹车(AI Controller继续按弱引用开)。
	void SetRideMode(bool bRide) { bRideMode = bRide; }
	bool IsRideMode() const { return bRideMode; }

	// 运动学/物理切换(见Controller/VehicleCommandController)：运动学时关掉物理模拟，位姿由Controller
	// 直接写；切回物理时重新开启并恢复轮子刚体状态，velocity是世界坐标线速度(UE单位/秒)。
	// 线路车(Vehicle有Route)运动学时、又没被线路控制器接管(Vehicle::IsPhysicsDriven为false)，Tick按Core时刻表的位姿摆放自己。
	void SetKinematicMode(bool bKinematic);
	bool IsKinematicMode() const { return bKinematicMode; }
	void ResumePhysics(const FVector& velocity);
	// 当前沿车头方向的速度(UE单位/秒)，运动学模式下返回0。
	UFUNCTION(BlueprintPure, Category = "Vehicle|Actuator")
	float GetForwardSpeed() const;
	// 前后轮轴距(UE单位)，取不到轮子骨骼时返回0。
	float ComputeWheelbase() const;
	// 前轴中心的世界位置（前轮骨骼平均），取不到时用车头方向偏半个轴距。AI转向要用它判断离导航线多远。
	FVector GetFrontAxleLocation() const;
	// 前轮最大转向角(度)，取不到时返回0。
	float GetMaxSteerAngleDegrees() const;

	// 交互选项在运行中变了(add_option/remove_option，由AForeverFrameworkActor::RefreshInteractOptions
	// 在游戏线程上调用)：重新烘焙cachedOptions；玩家正站在旁边时同步替换MeetOption列表里的选项。
	void RefreshOptions();
	// 玩家刚下车站回车旁边时调用：如果玩家实际已经在触发盒里，但"进入"事件没把选项带出来
	// (下车瞬间的重叠事件时序不可靠，飞机实测过)，就补一次选项；已经显示的会先移除再加，不会重复。
	void EnsureOptionsForPlayer(APawn* player);
	TWeakObjectPtr<APawn> GetPreviousPawn() const { return previousPawn; }

	// ---- 车灯(同路灯ALampElement::SetBrightness：主程序只调这个事件，灯怎么亮全在载具蓝图里) ----
	// brightness：0=关，1=开(夜里并且车在用：有人开、有司机在开、或者是线路车)。bKinematic：这辆车现在是运动学的
	// (远处的线路车)，蓝图一般只亮灯罩、不开真实光源。两者有变化时(包括第一次)才调。
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle|Lights")
	void SetLightBrightness(float brightness, bool bKinematic);

	// 每帧最后调一次(2026-12-21)：这辆车这一帧的C++ Tick全部做完之后——包括本类按Core位姿摆线路车/有轨车、
	// 飞机/船等子类在Super::Tick之后的逻辑。蓝图的Event Tick在这些之前执行(它在AActor::Tick里被调)，
	// 想在"位置姿态已经摆好"之后再改点什么(比如线路飞机按弯道加翻滚)就写在这里。没实现的蓝图不调(BeginPlay时查一次)。
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle", meta = (DisplayName = "Post Tick"))
	void ReceivePostTick(float DeltaSeconds);
	// 位置由Core决定、UE只按Core摆(2026-12-21开放给蓝图)：线路车(没切物理，不管有没有人搭乘)、
	// 有轨载具(存车线上的火车，停着或玩家在开都算——开火车时按键只是交给Core当油门/刹车/道岔)。
	// 玩家自己开的物理车、近处切物理的公交返回false。
	UFUNCTION(BlueprintPure, Category = "Vehicle")
	bool IsFollowingRoute() const;
	// 最近一次传给SetLightBrightness的亮度，还没调过返回0。
	UFUNCTION(BlueprintPure, Category = "Vehicle|Lights")
	float GetLightBrightness() const { return FMath::Max(lightBrightness, 0.f); }
	// 车在不在用：玩家在开/搭乘、有控制器且没停在车位里、或者是线路车。
	bool IsInUse() const;
	// 是不是在车辆路网上行驶的载具(市民走路时只绕开这种，见Controller/CitizenController.md"绕开停着的车")：
	// bRoadVehicle关掉的一律不算；开着的再看线路：线路车看线路接不接路网(Route::UsesRoadnet，公交接，火车/飞机线路不接)，没有线路的都算。
	bool IsRoadVehicle() const;

	// 这种载具会不会在车辆路网上跑(蓝图Class Defaults里按车型设)：直升机、潜水艇这类不走路网的关掉，市民走路时就不绕它，
	// 停着时也不换成停车替身(ForeverTrafficFrameworkComponent.md"停车替身")。
	// 飞机和船的C++子类构造里已经关掉。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vehicle")
	bool bRoadVehicle = true;

	// 只做运动学的载具(蓝图Class Defaults里勾，2026-12-21)：永远按Core的位姿摆(线路时刻表/轨道)，不要载具物理。
	// 勾了就不注册Chaos载具组件(不建Chaos载具、不Tick)、清空轮子、车身不模拟物理、不受水，和只给网格的车一样(SetupMeshOnly)。
	// 火车蓝图勾这个；以后的有轨载具(磁悬浮、缆车)蓝图也勾。车身碰撞照旧(挡人、挡子弹)。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vehicle")
	bool bKinematicOnly = false;

	// 重心相对物理资产自带重心的偏移(车身本地坐标，UE单位)，在蓝图里按车型填；全0=不动。
	// Z取负=重心下移，防侧翻(公交又高又宽，要下移)。BeginPlay时应用。
	// 离相机超过这个距离(cm)的车不投影：移动的车每帧让它盖住的虚拟阴影页作废，远处的影子又看不清。回到Return以内再开(回差免得来回翻)。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Render")
	float farShadowDistance = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Render")
	float farShadowReturnDistance = 7000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mass")
	FVector centerOfMassOffset = FVector::ZeroVector;

	// 四个轮子的物理半径(UE单位)，在蓝图里按车型填，BeginPlay时用SetWheelRadius按轮位写入，
	// 不用为每种车型建轮子蓝图子类。填模型轮胎的实际半径(轮骨Z=半径)；<=0则沿用
	// UVehicleWheelFront/Rear的默认半径。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheels")
	float wheelRadius = 0.f;

	// 前轮最大转向角(度)，蓝图按车型填，BeginPlay时用SetWheelMaxSteerAngle写进两个前轮(这辆车自己的轮子状态，不影响别的车)；
	// <=0则沿用UVehicleWheelFront的默认值。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheels")
	float maxSteerAngle = 0.f;

	// 四个轮子的摩擦系数(抓地力)，蓝图按车型填，BeginPlay时用SetWheelFrictionMultiplier按轮位写入(同样只影响这辆车)；
	// <=0则沿用轮子类的默认值(3)。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wheels")
	float wheelFriction = 0.f;

	// 这种载具跑线路时用的控制器，每种载具用自己的(在载具蓝图里按车型选)。
	// 指定了：线路上的这种车在玩家附近会换成本蓝图的物理车，由这个控制器按线路开；停着的这种车也能"按线路运行"。
	// 留空：线路上的这种车一直是运动学的，不换物理。换不换只看这一项，和线路走不走路网、载具是什么种类都无关。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Line")
	TSubclassOf<AVehicleCommandController> lineControllerClass;

	// 这种载具自己的HUD(mod插件里的界面蓝图，父类UModWidget)。玩家开上这辆车时自动显示，下车自动关；
	// AI开车、没人开、玩家只是搭乘时不显示。留空=没有HUD。界面里GetOwnerActor()就是这辆车。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UModWidget> hudWidgetClass;

	// 轮子之外还要一直转的骨骼(比如螺旋桨)：有的话子类覆盖并返回true，给出骨骼名、绕骨骼自己哪根局部轴转、当前累计角度(度)。
	// UVehicleWheelAnimInstance每帧在游戏线程问一次，和车轮一起叠加到骨骼上，所以它只需要认识本类。基类没有这样的骨骼。
	virtual bool GetSpinningBone(FName& outBoneName, FVector& outAxis, float& outAngleDegrees) const { return false; }

	// ---- 通用水体受力(浮力+水阻)，见VehicleElement.md"水体受力"。蓝图Details的Water分类里按车型调 ----

	// 是否启用：船(ABoatElement)有自己的浮力/推进，构造函数里关掉。
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	bool bApplyWaterPhysics = true;

	// 整车(包围盒)全部没入水中时浮力/重力的比例。船以外的载具要<1(会慢慢沉底)。
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float waterBuoyancyRatio = 0.7f;

	// 采样点垂向速度阻尼(1/s，加速度制)，防止落水瞬间被浮力弹起来。
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float waterVerticalDamping = 1.5f;

	// 水阻：加速度=-(一次*v+二次*|v|*v)*入水程度，一次项1/s、二次项1/cm，各方向相同(水静止)。
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float waterLinearDrag = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float waterQuadDrag = 0.001f;

	// 入水时角速度阻尼(1/s)，免得在水里乱转。
	UPROPERTY(EditDefaultsOnly, Category = "Water")
	float waterAngularDamping = 2.f;

	// 这一帧的入水程度：各水体采样点没入比例的平均(0=不在水里，1=整车没入)，ApplyWaterForces每帧更新。
	// 给载具蓝图判断"在水上"用(比如水上推进)；bApplyWaterPhysics关掉的车(船)一直是0。
	UFUNCTION(BlueprintPure, Category = "Water")
	float GetWaterImmersion() const { return waterImmersion; }

protected:
	// 取Core地图(缓存框架Actor)；没有返回nullptr(此时没有水体受力)。船的浮力也用它。
	Map* GetCoreMap();
	virtual void BeginPlay() override;
	virtual void PreRegisterAllComponents() override;
	virtual void Tick(float DeltaTime) override;
	// 引擎每帧调Actor的入口：先跑完整串Tick(含子类和蓝图Event Tick)，再调蓝图的Post Tick。
	virtual void TickActor(float DeltaTime, ELevelTick TickType, FActorTickFunction& ThisTickFunction) override;

	// 把和车身重叠的人挪出车身（车不受人影响，人被车推着走），见实现处注释。
	void PushNearbyCharacters();
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 各事件的默认实现(C++子类重写这些)。
	virtual void ControlMove_Implementation(FVector2D axis);
	virtual void ControlDrive_Implementation(float throttle, float brake, float steer);
	virtual void ControlLook_Implementation(FVector2D axis);
	virtual void ControlBrake_Implementation(bool bPressed);
	virtual void ControlPrimary_Implementation(bool bPressed) {}
	virtual void ControlSecondary_Implementation(bool bPressed) {}
	virtual void ControlWheel_Implementation(float direction) {}
	virtual void ControlFreeLook_Implementation(bool bPressed) {}

	// Q键：转发给UForeverTrafficFrameworkComponent::ExitVehicle(带下车点碰撞检测)。
	void ExitVehicle();
	// 长按Q到forceExitHoldSeconds：强制下车(ExitVehicle(controller, true)，不做遮挡判定、在车周围找空位落脚)。
	void ForceExitVehicle();
	// 绑Q键(Started=按下即普通下车并开始计长按，Completed/Canceled=松开)。
	void BindExitInput(class UEnhancedInputComponent* enhancedInput);

	// 普通下车被挡住时继续按住Q多少秒(现实时间)强制下车。
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	float forceExitHoldSeconds = 1.0f;

	// 搭乘模式下选项列表的上下/确认(键位同市民对话选项)。
	void MeetOptionFocusUp();
	void MeetOptionFocusDown();
	void MeetOptionSelect();

	UPROPERTY()
	TObjectPtr<UStreamFadeComponent> streamFade;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> carMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UChaosWheeledVehicleMovementComponent> vehicleMovement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpringArmComponent> cameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> followCamera;

	// 第一视角相机：BeginPlay挂到firstPersonSocket上，平时不激活。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> firstPersonCamera;

	// 第一视角相机相对车身的朝向(Roll=0；车身怎么歪相机就跟着怎么歪)。默认=控制器旋转：第一视角时控制器旋转存的就是
	// 相对车身的朝向，鼠标照常AddControllerYaw/PitchInput。镜头不用控制器旋转的子类(飞机)重写。
	virtual FRotator GetFirstPersonLook() const;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> moveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> lookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> mouseLookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> inputMapping;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> inputLookMapping;

private:
	// 按键回调(只在SetupPlayerInputComponent里绑一次)：判断搭乘模式后转发给对应的ControlXxx事件。
	// IA_Move的Triggered在输入回到(0,0)后不再触发，所以松开(Completed/Canceled)时补发一次ControlMove(0,0)。
	void InputMove(const FInputActionValue& value);
	void InputMoveStop(const FInputActionValue& value);
	void InputLook(const FInputActionValue& value);
	// 鼠标视角：先按玩家设置的灵敏度/Y轴反转换算，再走InputLook。手柄视角不经过这里。
	void InputMouseLook(const FInputActionValue& value);
	void InputBrakePressed();
	void InputBrakeReleased();
	void InputPrimaryPressed();
	void InputPrimaryReleased();
	void InputSecondaryPressed();
	void InputSecondaryReleased();
	void InputWheelUp();
	void InputWheelDown();
	void InputFreeLookPressed();
	void InputFreeLookReleased();
	// V键(ToggleView)：驾驶并且有第一视角时切换，状态记在AForeverPlayerController上(和步行共用)。
	void InputToggleView();

	// 切第一/第三视角：换激活的相机，控制器旋转在"世界朝向"和"相对车身的朝向"之间换算(Roll都归零)。
	// 要切到第一视角但这辆车没有时不切。
	void SetFirstPersonView(bool bFirstPerson);
	// 第一视角时每帧(Tick)把相机摆到插槽+偏移、朝向=车身*GetFirstPersonLook()。
	void UpdateFirstPersonCamera();
	// 第一视角插槽所在的组件：只给网格的车是车身子组件(meshOnlyBody)，其余是CarMesh。
	USceneComponent* GetFirstPersonHost() const;
	bool bFirstPersonView = false;

	// SetBoneTransform/SetBoneChainPhase登记的数据，UVehicleWheelAnimInstance每帧在游戏线程拷走。
	TMap<FName, FTransform> boneTransforms;
	TMap<FName, FBoneChainPhase> boneChains;
	// DriveWheelsAtSpeed/BrakeWheels是否改过轮子的扭矩合成方式(ClearWheelOverride只在改过时才动物理)。
	bool bWheelOverride = false;
	// 按轮驱动的防睡眠(见Tick)：最近一次DriveWheelsAtSpeed给非零目标速度的帧号、当前是否正给着"保持清醒"的偏航输入。
	uint64 wheelDriveDemandFrame = 0;
	bool bWheelKeepAwake = false;

	// 玩家靠近检测，写法同ACitizenElement::BuildProximityBox，选项走同一个MeetOption UI/F键。
	void BuildProximityBox();

	// 搭乘期间常驻显示/撤掉选项(先RemoveName再AddOption，不重复)。
	void ShowOptions();
	// 重新打开物理后把轮子骨骼的刚体再关回去(SetSimulatePhysics(true)会把它们重新打开)。
	void DisableWheelBodies();

	void ExitKeyPressed();
	void ExitKeyReleased();
	// Tick里调：按住Q期间显示进度，到时间强制下车。
	void UpdateExitHold();
	bool bExitKeyHeld = false;
	double exitKeyPressTime = 0.0;

	// 每帧在Tick里调：算这一帧的车灯亮度，有变化才调SetLightBrightness。
	void UpdateLights();
	// 每帧在Tick里调(内部每0.25秒、按Actor编号错开)：离相机超过farShadowDistance就关掉自己会投影的组件，
	// 回到farShadowReturnDistance内再打开(见.md"远处不投影")。
	void UpdateFarShadow(float deltaTime);
	TArray<TWeakObjectPtr<UPrimitiveComponent>> farShadowDisabled; // 被关掉投影的组件，回来时只恢复这些
	bool bFarShadowOff = false;
	float farShadowTimer = -1.f;
	// 玩家正操控的是步行人物，并且在车身包围盒附近(跟时刻表走的线路车只在这时推人)。
	bool IsPlayerCharacterNear() const;

	// 通用水体受力：每帧在Tick里调(bApplyWaterPhysics、在模拟物理时)，按采样点算浮力/水阻/角阻尼。
	void ApplyWaterForces();

	TWeakObjectPtr<AForeverFrameworkActor> cachedFramework;
	// 水体受力采样点(车身局部坐标)：局部包围盒底面4角(0.8倍)+底面中心，BeginPlay生成；每点代表一根waterColumnHeight高的竖柱。
	TArray<FVector> waterSamplePoints;
	float waterColumnHeight = 150.f;
	// 见GetWaterImmersion。
	float waterImmersion = 0.f;

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	Vehicle* vehicle = nullptr;
	TWeakObjectPtr<APawn> previousPawn;
	bool bRideMode = false;
	bool bKinematicMode = false;
	// SetKinematicMode 关掉了载具移动组件的 Tick(ResumePhysics 时打开)。
	bool bMovementTickPaused = false;
	// SetKinematicMode 逐个关掉的碰撞体下标(物理资产里类型是 Simulated 的，SetSimulatePhysics(false) 关不掉)，ResumePhysics 时打开。
	TArray<int32> kinematicStoppedBodies;
	// 线路车运动学期间关了车身重叠事件、动画只在可见时更新(见 SetKinematicMode)，LeaveRouteLiteMode 恢复。
	bool bRouteLiteMode = false;
	// 有轨载具HUD的速度：按两帧之间车头实际挪动的距离算(UE单位)。
	FVector railHudLastLocation = FVector::ZeroVector;
	bool bRailHudHasLast = false;
	// 这个类(蓝图)实现了Post Tick没有，BeginPlay时查一次，没实现就不调。
	bool bPostTickImplemented = false;
	uint8 savedAnimTickOption = 0; // EVisibilityBasedAnimTickOption(头文件里不引 SkinnedMeshComponent.h)
	void LeaveRouteLiteMode();

	// SetupMeshOnly挂的显示网格(静态或骨骼网格)，正常的载具蓝图为空。
	UPROPERTY()
	TObjectPtr<UPrimitiveComponent> meshOnlyBody;
	// 多节车厢：自己是第几节；车头另外记着后面每节的Actor。
	int32 carIndex = 0;
	UPROPERTY()
	TArray<TObjectPtr<AVehicleElement>> trailingCars;

	// 上次传给SetLightBrightness的值；-1=还没调过。
	float lightBrightness = -1.f;
	bool bLightKinematic = false;

	UPROPERTY()
	TObjectPtr<UBoxComponent> proximityBox;

	// vehicle->GetName()/GetOptions()的快照，Overlap回调只读这份，不解引用vehicle(同ACitizenElement)。
	FString vehicleNameOnly;
	TArray<FString> cachedOptions;
};
