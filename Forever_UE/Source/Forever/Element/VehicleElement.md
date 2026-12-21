# VehicleElement

> **新增一种载具**（静态网格模型 -> 骨骼网格体 -> 蓝图 -> Basic 注册）的完整流程见 `Forever_UE/Tools/Internal/VehicleRig/README.md`，脚本也在那个目录。

## 职责

`AVehicleElement`：一辆车在场景里对应的 Pawn，提供所有车型公用的驾驶(Chaos 真实悬挂/轮胎/引擎物理)、相机、输入、靠近弹选项逻辑，不写死任何具体车型的外观。不直接继承 `AWheeledVehiclePawn`(它把 `USkeletalMeshComponent` 存在私有字段里，子类没法覆盖)，而是自己组合 `USkeletalMeshComponent` + `UChaosWheeledVehicleMovementComponent` + 相机/输入，效果等价。

**不要改成自研简化物理(`UStaticMeshComponent` + 手写 `AddForce`)来摆脱 Chaos 依赖**——试过，转弯/摩擦手感明显不如真实悬挂/轮胎模拟。代价是车身必须是带骨骼的资产。

## 关键设计

- **车身必须是骨骼网格**：`CanCreateVehicle()` 要求每个轮子绑定真实存在的骨骼名(`BoneName==NAME_None` 直接拒绝创建)，悬挂靠骨骼在 T-pose 上查弹簧安装点。
- **骨骼网格必须在构造函数阶段绑好，不能在 `Init()` 里动态 `LoadObject`**：`SpawnActor` 在 `Init()` 之前就已 `RegisterAllComponents()`，`UChaosWheeledVehicleMovementComponent` 创建物理车辆只有这一次机会，那时 `GetSkinnedAsset()` 为空会触发 ensure("Expected skinned asset when locating bone offset")+"Spring configuration is invalid"，事后补 `SetSkeletalMesh`+`RecreatePhysicsState()` 也无效。`SpawnActor<T>` 又不能给构造函数传参，所以**具体车型是继承本类的蓝图子类**：蓝图保存时骨骼网格(`CarMesh`)和 `VehicleMovement` 的 `WheelSetups[i].BoneName` 烘焙进子类 CDO，早于任何运行时 `SpawnActor`。本类构造函数只配 `WheelClass`(前/前/后/后)等共用部分。
- **`VehicleMod::blueprintPath`** 指向某个蓝图子类(形如 `/Game/.../BP_X.BP_X_C`，生成类名固定带 `_C`)；`UForeverTrafficFrameworkComponent` 在 `SpawnActor` 之前用 `LoadClass<AVehicleElement>()` 取类，失败只打警告并销毁 `Vehicle`，不崩溃；生成用 `AlwaysSpawn`(车碰撞体与当前 pawn 必然重叠，默认碰撞检测会拒绝生成)。新增车型不需要改 `Forever` 模块，只需蓝图 + 在 `Basic.dll`/mod dll 里注册新的 `VehicleMod`。
- **`bSimulatePhysics` 偏离原版**：构造函数里**直接写** `carMesh->BodyInstance.bSimulatePhysics = true`，不调 `SetSimulatePhysics()`(后者查物理材质，CDO 构造时 `GEngine` 未初始化会报错)。必须 true：底盘骨骼在物理资产里不一定是 Simulated，留 false 车能创建但不响应油门、不受重力(Chaos 发现刚体非 Dynamic 就跳过整个模拟)。
- **预置车辆生成后 `Init()` 里 `WakeAllRigidBodies()`**：无人操控时刚体睡眠，会悬在半空直到第一次踩油门。
- **统一操控**(2026-12-10)：所有载具(车/船/飞机/mod 蓝图)的按键**只在本类的 `SetupPlayerInputComponent` 注册一次**，子类不再自己绑键。每种输入对应一个 `BlueprintNativeEvent`，蓝图子类在事件图里重写、C++ 子类重写 `XXX_Implementation`，不重写就是默认行为。本类不认识任何具体车型。
  | 输入 | 事件 | 默认行为 |
  |---|---|---|
  | WASD(`IA_Move`) | `ControlMove(axis)`，松开时补发一次 (0,0) | `axis.Y>=0` → `ControlDrive(Y, 0, X)`，否则 `ControlDrive(0, -Y, X)`。**不能把 S 当负油门**：`bReverseAsBrake=true` 下油门/刹车是两个独立踏板，车速高时 S 是刹车，刹停后继续按才挂倒挡 |
  | (抽象驾驶指令) | `ControlDrive(throttle, brake, steer)` | `ApplyDriveInput`：原样交给 Chaos 并解除驻车 |
  | 鼠标/手柄视角 | `ControlLook(axis)` | 只转相机(控制器旋转) |
  | 空格(`Handbrake`) | `ControlBrake(bPressed)` | `ApplyHandbrake`；四个轮子只有后轮 `bAffectedByHandbrake` |
  | 鼠标左键/右键(`VehiclePrimary`/`VehicleSecondary`) | `ControlPrimary(bPressed)`/`ControlSecondary(bPressed)` | 无 |
  | 滚轮(`ThrottleUp`/`ThrottleDown`，绑 `Triggered`) | `ControlWheel(±1)` | 无 |
  | C(`FreeLook`) | `ControlFreeLook(bPressed)` | 无 |
  - 搭乘模式(`bRideMode`)下只有 `ControlLook`/`ControlFreeLook` 会触发。Q(下车)和 `MeetOption*`(搭乘时的选项列表)不是可重写事件，仍由本类直接处理。
  - **AI 和玩家同一条路**：`SetDriveInput`/`SetHandbrake`(AI Controller 调)只是转发给 `ControlDrive`/`ControlBrake`，所以重写了这两个事件的载具(比如差速转向的履带车)被 AI 开时走的是同一套逻辑。本类自己收场(切运动学、没人开)时直接调 `ApplyDriveInput`/`ApplyHandbrake`，不走事件。
  - **给蓝图/子类调用的通用接口**(`BlueprintCallable`，`Vehicle|Actuator` 分类)：
    - `ApplyDriveInput`/`ApplyHandbrake`：Chaos 的油门/刹车/转向/手刹。
    - `DriveWheelsAtSpeed(wheels, targetSpeed, gain, maxTorque)`：让一组轮子按目标线速度转。每个轮子的驱动扭矩 = `gain`×(目标−当前轮缘线速度)，限幅 ±`maxTorque`，用 Chaos 的按轮扭矩覆盖(`SetTorqueCombineMethod(Override)`+`SetDriveTorque`，后者会唤醒刚体)，并解除驻车。两组轮子给不同目标速度就是差速转向。要每帧或每次指令变化时调。`BrakeWheels(wheels, brakeTorque)` 给一组轮子刹车扭矩。`ClearWheelOverride()` 取消覆盖；`SetParked(true)`、`UnPossessed`、切运动学时本类会自己调(驻车靠 Chaos 自己的刹车，覆盖还在会盖掉它)。
    - `GetWheelSpeed(wheel)`：轮缘线速度(角速度×半径)。`GetForwardSpeed()`。`GetLookRotationLocal()`：镜头相对车身的朝向；**只有玩家在开时才有值**，没人开或 AI 在开返回 0(AI 控制器的控制旋转没有意义，2026-12-10 改，之前 AI 开的车会读到一个乱的朝向)；第一视角时就是第一视角相机相对车身的朝向(见"第一视角")。`IsFirstPersonView()`：现在是不是第一视角，蓝图用来区分两种视角下镜头怎么处理。
    - **按轮驱动时的防睡眠**(2026-12-10)：Chaos 载具在"没有控制输入且速度很低"时会主动让整车睡眠，睡着后整套轮子模拟都跳过；它只认油门/刹车/转向变化/俯仰/滚转/偏航这几个输入，不认按轮覆盖的扭矩，`SetDriveTorque` 里的唤醒会在同一帧被它的睡眠判定盖掉——结果是只用 `DriveWheelsAtSpeed` 驱动的车**一停下就再也开不动**。所以 `Tick` 里：这一帧(或上一帧)`DriveWheelsAtSpeed` 给过非零目标速度时，给一个偏航输入(`SetYawInput(1)`)充当"有输入"，没有时撤掉(停稳的车照常睡眠)。偏航输入只对机翼/推进器/扭矩控制起作用，轮式载具都没开，没有别的副作用。只有带控制器(玩家或 AI)的车输入才会被 Chaos 处理，所以按轮驱动只在有人开时可靠。 **未解决**(2026-12-10)：刚生成、从没被唤醒过(还悬在生成高度)的车，这个防睡眠有时不生效——逐帧看是引擎每 5 帧把车重新判睡一次，直到轮速超过约 1 厘米/秒才真正醒；驱动扭矩大时一瞬间就过了看不出来，扭矩小(Sample 的坦克调缓加速后)要 0.7~1.8 秒。原因没查清。
    - `SetBoneTransform(bone, location, rotation, scale)`/`ClearBoneTransform`：给**任意骨骼**叠加一个局部变换，一直保持。通用的骨骼驱动(炮塔、机械臂、车门、液压杆)，由 `UVehicleWheelAnimInstance` 每帧应用。`SetBoneChainPhase(prefix, phase, stride)`：骨骼链位移(履带板、传送带)，见 `VehicleWheelAnimInstance.md`。
    - `SendVehicleAction(action, socket)`：给这辆车自己的脚本发 `actor_event`(`$$local.name`=动作名，`position`/`direction`=插槽或骨骼的世界位置和 +X 朝向，`vehicle`=载具名)，见 `Dependence/story/event.md`。
  - **碰撞体跟着骨骼动**：物理资产里把那根骨骼上的碰撞体设成 Kinematic(跟随动画)，并在物理资产里关掉它和其它碰撞体之间的碰撞，`SetBoneTransform` 转骨骼时碰撞体就跟着走，不用写代码(`USkeletalMeshComponent::SetSimulatePhysics` 只把 `PhysType_Default` 的碰撞体设成模拟，Kinematic 的每帧 `UpdateKinematicBonesToAnim`)。跟随动画的碰撞体挡得住射线/弹射物/物理物体，但不会被静态场景挡住(运动学刚体不和静态物体碰撞)。`PushNearbyCharacters` 逐个碰撞体查穿透，所以人也会被这些碰撞体推开。`Tools/ForeverTools` 的 `BuildBoxPhysicsAsset` 能建这种物理资产。
  - **长按Q强制下车**(2026-11-27)：Q由 `BindExitInput` 绑定(本类的 `SetupPlayerInputComponent` 里，所有载具共用)。Started 照旧立刻普通下车(`ExitKeyPressed`)，被挡住时继续按住，`Tick` 里 `UpdateExitHold` 按现实时间计时、屏幕显示进度，满 `forceExitHoldSeconds`(默认1秒，Input分类)调 `ForceExitVehicle` → `ExitVehicle(pc, true)`，在车周围找空位落脚(规则见 `ForeverTrafficFrameworkComponent.md`)。搭乘模式Q全部忽略；`PossessedBy`/`UnPossessed` 清掉按住状态。玩家 WASD 与 AI Controller(`AVehicleCommandController`)共用 `SetDriveInput`/`SetHandbrake`。
- **相机**：`cameraBoom` 相对原点抬高 50cm(骨骼原点通常在轮子接地点，不抬镜头会缩进底盘；过大则翻车时相机钻进地里)，个别车型可在蓝图子类覆盖。
- **下车姿态只继承 Yaw**：`ToggleVehicle` 下车分支用 `FRotator(0, yaw, 0)` 给 `previousPawn` 并显式 `SetControlRotation`(翻车后 Pitch/Roll 任意，人应站直；`ControlRotation` 存在 Controller 上，不随 Possess 清零)。
- **`UnPossessed`**：玩家驾驶(非搭乘)失去控制时清零油门/转向并拉满刹车(油门是持久状态，不清零会一直冲)；AI Controller 换手不做，以免打断 AI。
- **车轮动画**：`carMesh->SetAnimInstanceClass(UVehicleWheelAnimInstance)` 必须在构造函数里设，见 `VehicleWheelAnimInstance.md`。轮子类见 `VehicleWheelFront.md`/`VehicleWheelRear.md`(`bAffectedByEngine` 必须显式设置)。
- **引擎调参**：`DifferentialSetup`/`TransmissionSetup`/`SteeringSetup` 保持 `InitDefaults()`(后轮驱动+自动挡+速度相关转向)；`EngineSetup.TorqueCurve` 默认是空曲线(归一化时除 0 出 NaN)，构造函数手写了一条普通形状的曲线(0/1890/5730rpm 对应 400/500/400)，加速手感不满意先调这里。
- **交互选项**：`BuildProximityBox` 只在有脚本或有选项时建盒，之后选项出现由 `RefreshOptions` 补建；触发盒一律取 `carMesh` 局部包围盒外扩(XY150/Z50)，不按载具种类区分；没有网格才用固定的 250x250x120。盒子用 `Trigger` 预设但只对 `ECC_Pawn` 是 Overlap、其余通道全忽略：回调只认人物，Trigger 原样对所有通道重叠时，车一边开、盒子一边扫过路面/轨道 ISM 的一个个实例和别的车的盒子，traffic 实测每帧约 130 次开始/结束重叠、游戏线程多花 3~4ms(2026-12-13，线路车改成载具 Actor 后这类盒子变多才暴露)。Overlap 回调只读 `vehicleNameOnly`/`cachedOptions` 快照，不解引用 `Core` 对象；**只有玩家当前的 `AForeverCharacter` 走近才弹**(否则开车靠近另一辆车也会弹"上车")。`add_option`/`remove_option` 后 `AForeverFrameworkActor::RefreshInteractOptions` 调 `RefreshOptions()` 重新烘焙，玩家(步行人物)正压着盒子时走 `EnsureOptionsForPlayer` 先清再整组弹出——只靠 `ReplaceOptions` 的话，玩家进盒时还没选项就是空操作，要走出去再回来才出现(2026-11-30 修)；这时才补建的盒子先 `UpdateOverlaps(nullptr, false)` 静默刷新重叠记录再判断；不在盒内用 `UMeetOptionWidget::ReplaceOptions` 整组换掉(搭乘中改为先 `RemoveName` 再加，因为 `ReplaceOptions` 在名下无按钮时是空操作)。`EnsureOptionsForPlayer(player)`：`ExitVehicle` 下一帧调用，玩家已在盒内就补选项(下车瞬间 Begin 事件时序不可靠，飞机实测过)。`EndPlay` 被销毁时撤掉屏幕上这辆车名下的选项。
- **第三视角始终摆正**：`PawnClientRestart` 里(不能在 `PossessedBy`：`APlayerController::OnPossess` 随后会 `SetControlRotation(车身姿态)` 覆盖)把控制旋转重置为 `(pitch -15, 车身yaw, roll 0)`，避免车歪/翻着上车时视角继承车身姿态；Look 只改 yaw/pitch，所以 roll 不会再出现。（弹簧臂原点偏移 50cm 仍跟车身转，翻车时仅有这点偏移。）第一视角相反，跟着车身歪，见"第一视角"。
- **搭乘模式**(`SetRideMode(true)`，Possess 之前设置；玩家当线路车的乘客：公交先切到物理再搭，飞机/火车在运动学状态下搭)：`PossessedBy` 只加视角 Context，常驻显示选项(如停站的"下车")；`Move`/手刹/Q 忽略；`MeetOptionUp/Down/Select` 绑定；`UnPossessed` 撤选项并清标志。
- **运动学/物理切换**：`SetKinematicMode(true)` 清输入并关物理(位姿由 Controller 写)，并关掉载具移动组件的 Tick(原来就关着的不碰，`ResumePhysics` 时再打开)；线路车(有 `Route`)运动学期间还关掉车身重叠事件、动画只在被看到时更新(`OnlyTickPoseWhenRendered`)，打开物理时恢复。**不要切车身碰撞开关**(NoCollision↔原值)：2026-12-13 试过，物理公交时常满油门却原地不动或极慢(要玩家挡一下才恢复)，traffic 每轮 180s 统计"满油门、无前车无障碍却不动"的次数，切碰撞开关时 36~45 次，不切时 0~5 次(加不加动画项都一样)；线路车改成载具 Actor 后多出的耗时主要在触发盒，见上面"交互选项"。`ResumePhysics(velocity)` 重新开启并 `DisableWheelBodies()`(`SetSimulatePhysics(true)` 会把 Chaos 特意关掉的轮子刚体重新打开)。`ComputeWheelbase()`/`GetFrontAxleLocation()`/`GetMaxSteerAngleDegrees()`(读 `WheelSetups[0]` 轮子类 CDO)/`GetForwardSpeed()`(运动学下为 0)供 Controller 用；约定 `WheelSetups[0..1]` 前轮、`[2..3]` 后轮。
  - 运动学期间关重叠事件、骨骼姿势只在看得见时更新的那套省开销设置(原来只给线路车)，2026-12-21 起有轨载具和`bKinematicOnly`的车也用。火车车头改成蓝图前后做过 A/B(同一份程序，蓝图资产挪开让车头退回只给网格，各跑两轮 perform/night/commute/ride，史诗画质)：帧时间、游戏线程、GPU 的差别都在波动范围内(±0.4ms 以内，游戏线程蓝图版还略低)。
- **重心与轮子半径**(蓝图按车型填，在 `BeginPlay` 应用而不是 `Init`，因为直接摆在关卡里的车不走 `Init`)：`centerOfMassOffset`(车身局部坐标，非零才 `SetCenterOfMass`，Z 取负=下移防侧翻；公交的下移 60cm 在 `BP_BusElement` 里填 `(0,0,-60)`，基类没有车型特判)；`wheelRadius`(>0 时对每个轮位 `SetWheelRadius`，因为 Chaos 建物理读的是轮子类 CDO 的半径，没法按实例改；填模型轮胎实际半径，只改半径，悬挂行程等仍读类默认值)；`maxSteerAngle`(>0 时写进两个前轮，`GetMaxSteerAngleDegrees` 也返回它)、`wheelFriction`(>0 时写进四个轮子的摩擦系数，轮子类默认 3)，2026-12-19 加，给私家车按车型调手感。这几个都是写这辆车自己的轮子模拟状态(`SetWheelRadius`/`SetWheelMaxSteerAngle`/`SetWheelFrictionMultiplier` 改的是轮子模拟对象的成员)。**悬挂(弹簧、阻尼、行程)和驱动轮不能这样按车改**：Chaos 的 `SetSuspensionParams` 改的是 `AccessSetup()`，它指向轮子类 CDO 的配置，所有用同一个轮子类的车会一起变；驱动轮由轮子类的 `bAffectedByEngine` 决定(轮轴类型是 Undefined，差速器类型不起作用)，扭矩分配也在建车时按轮子类算好。要按车型区分就得给那种车建自己的轮子类。
- **线路控制器**(`lineControllerClass`，蓝图里的 `Line Controller Class`，按车型选，默认空)：这种载具跑线路时用的 `AVehicleCommandController` 子类，每种载具用自己的(公交的 `BP_BusElement` 选 `BusController`)。非空：线路上的这种车在玩家附近打开物理(同一个 Actor)并交给它开，停着的这种车也能"按线路运行"；空：线路车一直是运动学的。`UForeverTrafficFrameworkComponent` 只读这一项来决定，不看载具/线路的种类。注意它会被子蓝图继承：只在要跑线路的那个蓝图上设，不要设在被别的载具蓝图当父类的蓝图上。
- **一直转的骨骼**(`virtual GetSpinningBone`，基类返回 false)：轮子之外还要一直转的骨骼(螺旋桨之类)由子类覆盖给出骨骼名/局部轴/累计角度，`UVehicleWheelAnimInstance` 每帧问一次并叠加到骨骼上，所以动画实例只认识本类、不认识具体子类。
- **Core 位姿同步**：`Tick` 把位姿写回 `Vehicle::SetTransform`，有 `Route` 的车(线路车)用地图单位，除以 1000。
- **`IsRoadVehicle()`**(2026-12-15)：是不是在车辆路网上跑的载具，市民走路只绕开这种(`Controller/CitizenController.md`"绕开停着的车")。蓝图 Class Defaults 的 `bRoadVehicle`(2026-12-21 由虚函数改成字段，mod 的载具蓝图也能设)关掉的一律不算，`APlaneElement`/`ABoatElement` 构造里已关掉；开着的线路车看 `Route::UsesRoadnet()`(公交接路网，火车/飞机线路不接)，没有线路的都算。`bRoadVehicle` 关掉的载具停着时也不用停车替身(`ForeverTrafficFrameworkComponent.md`"停车替身")。
- **线路车跟时刻表**(2026-12-13)：线路车(有 `Route`)一直是同一个 Actor，远处运动学。`IsFollowingRoute()` = 运动学 && 有 `Route` && 没交给线路控制器(`Vehicle::IsPhysicsDriven` 为 false)时，`Tick` 反过来从 Core 读位姿(地图单位×1000，带俯仰，`TeleportPhysics`)摆放自己，不写回。
  - **运动学必须真的停住刚体**：`SetSimulatePhysics(false)` 只关物理资产里类型为 Default 的碰撞体，类型是 Simulated 的(飞机蓝图的 Root 就是)照样在模拟，每帧被摆到时刻表位置后又被重力和地面挤动，搭乘时镜头一直抖(2026-12-13 修)。所以 `SetKinematicMode(true)` 另外把还在模拟的碰撞体逐个 `SetInstanceSimulatePhysics(false)` 并记下下标(`kinematicStoppedBodies`)，`ResumePhysics` 时再打开；跟随动画(Kinematic)的和 Chaos 关掉的轮子碰撞体本来就不在模拟，不受影响。测试 ride 的 `stale_frames` 查的就是这个。
  - **推人**：人物胶囊对载具是重叠，挡人全靠 `PushNearbyCharacters`。跟时刻表走时只在 `IsPlayerCharacterNear()`(玩家操控步行人物、在车身包围盒外扩 5m 内)时推，远处几十辆线路车不做重叠查询；推的时候附近的市民也一起挪出车身。2026-12-13 以前完全不推，停站的飞机/火车人能直接穿过去。
  - **远处降频摆位**(2026-12-19)：没被看到(`WasRecentlyRendered(0.2)`为假)、也不是玩家坐着的，每 4 帧摆一次(按 Actor 编号错开)；转回视野那一帧照常对齐。ride 套件检查的"每帧都在时刻表位置上"只对玩家坐着的那辆，不受影响。

  交给控制器之后(物理段、或控制器自己的运动学段、脱离时刻表)照常写回。远近切换见 `Framework/ForeverTrafficFrameworkComponent.md`"线路车"。
- **有轨载具**(2026-12-21，`Vehicle::IsRailBound`，见`Core/traffic/rail.md`)：火车站存车线上能开的火车。和只给网格的线路车一样常驻、一直运动学，`IsFollowingRoute()`对它也成立(每帧读Core位姿，不写回)。
  `ControlMove`默认实现在有轨载具上改成：W油门、S刹车(停稳后继续按就倒车)，写进Core的`RailState`；A/D按下设成靠左/靠右(遇到岔道按它选)。`PossessedBy`(玩家驾驶)记`driven=true`并清阻塞计时，`UnPossessed`记`driven=false`、清输入(Core里没人开就刹停)。
  玩家驾驶时左上角HUD(key 212)显示速度(按两帧之间实际挪动的距离算)、前进/倒车、"道岔：靠左/靠右"、前方被占时"前方占用"。
- **只做运动学**(`bKinematicOnly`，蓝图Class Defaults勾，2026-12-21)：永远按Core位姿摆的载具(火车蓝图`BP_Train_Coach`)。`PreRegisterAllComponents`里(蓝图默认值已生效、组件还没注册)不注册Chaos载具组件、清空轮子、车身不模拟物理、不受水，和只给网格的车一样；`ResumePhysics`直接返回。车身碰撞照旧。带蓝图的车头也能有多节车厢：后面的车厢仍是只给网格的Actor，触发盒沿车长外扩用`transitBoxMarginX`，搭乘时找最近一节也算上车头(用车身网格包围盒)。
- **只给网格的线路车**(`SetupMeshOnly`，2026-12-13)：mod 没给载具蓝图、只给了 `transitMeshPath`(或什么都没给)时，交通组件用本类本身生成，在生成参数的 `CustomPreSpawnInitalization` 里(组件注册之前)调它：清空 `WheelSetups`、载具移动组件 `bAutoRegister=false`(不建 Chaos 载具：没有骨骼网格也没有轮子骨骼，建了只会报错)、车身不模拟物理、不受水；按 `transitMeshPath` 新建静态或骨骼网格子组件 `MeshOnlyBody` 挂在 `CarMesh` 下(`BlockAllDynamic`、只做查询碰撞：挡人、挡子弹，不参与物理模拟，2026-12-18 起；原来无碰撞，人能穿过停站的火车，`meshTransform` 的缩放和朝向修正加在子组件上，根组件朝向就是行驶方向)，没有网格就是按 `sizeX/Y/Z` 缩放的引擎立方体；相机臂挪到模型顶面中心、臂长按模型大小。触发盒取这个子组件在车身坐标系里的包围盒。之后一直是运动学(`ResumePhysics` 直接返回)。`IsMeshOnly()` 给测试和交通组件用。
- **多节车厢**(2026-12-18；2026-12-20 改成每节一个 Actor)：只给网格的线路车有`transitCars`时，每节车厢各是一个本类的 Actor，共用同一个 Core `Vehicle`，
  `GetCarIndex()`=第几节(0=车头)。交通组件的`SpawnRouteVehicle`先生成车头、再逐节生成，由车头的`trailingCars`记着(`routeVehicles`里只有车头，`GetCar`/`FindNearestCar`取某一节)；
  车头被销毁时一起销毁。触发盒、弹簧臂、下车点、远处不投影都是每个 Actor 本来就有的，所以坐哪节镜头就跟哪节，地形和建筑的精细度也以这一节为中心。
  - **位姿**：`Tick`里车头读`Vehicle::GetTransform`，后面的读`GetCarPoses`(Core沿线路往后量好的)。掉头摆的尾车只有网格转180度，Actor 朝向每节都是行驶方向，坡度和下车点不用另外取反。
  - **触发盒**：车长方向外扩多少由mod填(`transitBoxMarginX`，火车是负数，相邻两节隔开)。重叠了也不特殊处理：每节各自显隐自己的选项，连接处会有两个"上车"。
  - **选项**：车头的`RefreshOptions`顺带刷后面每节；选项按钮按(名字, Actor)归属(`MeetOptionWidget.md`)，点击仍然只按车的名字发事件。
  - **上车**：`ApplyBoardVehicle`上离玩家最近的一节(到车身盒子的距离)，并撤掉整列车的选项。坐在第几节存进存档`controlledVehicleCar`，旧存档没有就当车头。
- **车灯**(2026-12-13，同路灯 `ALampElement::SetBrightness`)：主程序只调蓝图事件 `SetLightBrightness(brightness, bKinematic)`，灯怎么亮全在每种载具自己的蓝图里。
  - `brightness` = 路灯组件当前的昼夜亮度(`UForeverLampFrameworkComponent::GetBrightness`，夜里 1、白天 0，和路灯同一个时间段) × 在用(`IsInUse()`：玩家在开/搭乘；或有 `Route`(线路车)；或有控制器且没停在车位里——关卡里直接摆的车(没有 Core 车)有控制器就算)。
  - `bKinematic` = 现在是不是运动学(远处的线路车)，蓝图一般据此只亮灯罩、不开真实光源。
  - `Tick` 里 `UpdateLights()` 每帧算，两者有变化(包括第一帧)才调事件；`GetLightBrightness()` 返回最近一次传的亮度(测试读)。只给网格的车(基类)没人实现这个事件，灯罩只能做在网格里常亮。
  - 现有载具蓝图的写法(`Tools/Internal/VehicleRig/set_vehicle_lights.py` 生成)：组件 `Lamps`(从原模型拆出的灯罩静态网格，材质 `/Game/Asset/Vehicle/Material/MI_VehicleLamp_*`，自发光读自定义图元数据第 0 位)和若干 `SpotLight`(默认隐藏、不投影)；事件里 `Lamps.SetCustomPrimitiveDataFloat(0, Brightness)`，每个 SpotLight `SetVisibility(Brightness>0 且 不是运动学)`。没有刹车灯。流程见 `Tools/Internal/VehicleRig/README.md`"车灯"。
- **飞机子类**：`APlaneElement` 继承本类(复用 Chaos 轮子/骨骼网格/近身选项/上下机/存档位置)，换成 3 个轮子，重写 `ControlMove`/`ControlLook`/`ControlWheel`/`ControlBrake`/`ControlFreeLook`，见 `PlaneElement.md`。船(`ABoatElement`)重写 `ControlMove`，并把 `ControlDrive`/`ControlBrake` 重写成空(船没有轮子)。
- **推人的粗筛**(2026-12-19)：`PushNearbyCharacters`先看本帧场景里的人物(`AnyCharacterNear`，每帧取一次全部`ACharacter`给所有车共用)有没有在车身包围盒外扩1.5米内，附近没人就不发物理重叠查询。路口停着的车常有几十辆，原来每辆每帧查一次。
- **弹簧臂只给玩家**(2026-12-19)：`SetPlayerCameraActive`，玩家坐着/开着时(`PossessedBy`玩家控制器)才打开载具上所有弹簧臂的 Tick(含蓝图里加的)，AI 开的车和停着的车不跑(每帧一次扫掠)。
- **水体受力**(`ApplyWaterForces`，2026-11-27)：所有模拟物理的载具(车、物理公交、飞机)入水都受浮力和水阻(刚体睡着时跳过，2026-12-19)；`Tick` 里在 `!vehicle` 早返回之前调用(关卡里直接摆的车也受水)。运动学模式/没在模拟物理时跳过。
  - 采样点：`BeginPlay` 取 `carMesh` 局部包围盒，底面4角(收到0.8倍)+底面中心共5点，每点代表一根高=包围盒高度的竖柱。
  - 每点 `ForeverWater::QuerySurface` 查水面(含波浪)，没水格子跳过；`ForeverWater::IsBelowTerrain` 为真也跳过——海底/河底隧道里的车格子有水但在地面以下。
  - 浮力：`没入比例=clamp((水面-点高)/柱高,0,1)`，每点向上力 `=max(0, 质量*g*waterBuoyancyRatio*没入比例 - 质量*waterVerticalDamping*点垂向速度)/N`，`AddForceAtLocation` 到该点(各点差异给俯仰/横滚恢复力矩)。全没入时合力=重力×`waterBuoyancyRatio`(默认0.7)，船以外的载具要<1，所以会慢慢沉底。
  - 水阻：`入水程度`=各点没入比例平均，加速度 `-(waterLinearDrag*v + waterQuadDrag*|v|*v)*入水程度`(各方向同性，水静止)；角速度阻尼 `waterAngularDamping*入水程度`。引擎/轮子不改：沉底后轮子着地还能开，但被水阻拖慢。
  - 参数都在蓝图 Details 的 Water 分类，按车型调。船(`ABoatElement`)有自己的浮力/推进，构造函数里把 `bApplyWaterPhysics` 关掉。
  - **入水程度给蓝图读**(`GetWaterImmersion()`，2026-12-10)：就是上面的"入水程度"(各点没入比例的平均，0~1)，每帧 `ApplyWaterForces` 开头清 0、算完写入。载具蓝图拿它判断"浮在水上"自己加推进(例子：Sample 的坦克，`waterBuoyancyRatio` 调到 4 浮起来，入水程度超过 0.1 时在蓝图里给车体加水平推力和偏航力矩)。

- **HUD**(`hudWidgetClass`，蓝图里的 `Hud Widget Class`，按车型选，默认空，2026-12-10)：这种载具自己的 HUD，是 mod 插件里父类为 `UModWidget` 的界面蓝图(`UI/ModWidget.md`)。`PossessedBy` 里玩家接手驾驶(不是搭乘)时 `AForeverPlayerController::ShowModWidget(this, hudWidgetClass, 不独占)`；`UnPossessed` 里 `HideModWidgetsOwnedBy(this)`，把这辆车名下的界面全部关掉——HUD，以及载具蓝图自己用 `UModWidgetLibrary::ShowWidget` 打开的(准星、面板)。AI 开车、没人开、玩家搭乘时都不显示。界面里 `GetOwnerActor()` 就是这辆车。主程序不认识具体的 HUD，显示什么由界面蓝图自己读。

- **流式销毁**(2026-12-15)：`ShouldStreamOut(cameraLocation)`是蓝图可重写的事件，交通组件每帧问这辆车现在能不能收回(玩家在开的、线路车不问)，参数直接给了玩家相机的世界坐标。默认：离相机的直线距离超过`streamOutDistance`(16000=160米，蓝图可改)。返回true后先渐隐再销毁，渐隐期间仍然每帧问，返回false就淡回来。生成的距离和条件不归载具管，见`ForeverTrafficFrameworkComponent.md`"流式生成"。
- **渐显渐隐**：`streamFade`(`UStreamFadeComponent`)，任何材质的载具都支持，蓝图不用配合，见`StreamFadeComponent.md`。

## Post Tick(2026-12-21)

蓝图事件`Post Tick(DeltaSeconds)`(`ReceivePostTick`，BlueprintImplementableEvent)：每帧在这辆车的C++ Tick全部做完之后调，是这一帧这辆车最后执行的逻辑。
- 为什么要它：蓝图的Event Tick是在`AActor::Tick`里被调的，排在`AVehicleElement::Tick`后半段(按Core位姿摆线路车/有轨车、写回Core等)和飞机、船等子类`Super::Tick`之后的逻辑前面；蓝图在Event Tick里改的位置姿态会被后面覆盖。想在"这一帧已经摆好"之后再改(比如线路飞机按弯道加翻滚)就写在Post Tick里。
- 怎么做的：重写`TickActor`(引擎每帧调Actor的入口，里面调最底层子类的Tick)，`Super::TickActor`返回后调这个事件。远处线路车隔帧摆位置的那几帧也照样调。
- 开销：`BeginPlay`时查一次这个蓝图有没有实现(`IsFunctionImplementedInScript`)，没实现的车每帧不调。
- 配合蓝图纯函数`IsFollowingRoute`(位置由Core决定、UE只按Core摆)用：线路车(不管有没有人搭乘)、存车线上的火车(停着或玩家在开)返回true；玩家自己开的物理车、近处切物理的公交返回false。
- 只是一个时机，主程序不管蓝图在里面做什么；改了物理车的位置会和物理打架，蓝图自己掂量。

## 第一视角(2026-12-20)

- **只给网格的车**(2026-12-21)：没有蓝图可填。车头网格上有`seat_driver`插槽(自制载具的约定)就默认用它，偏移(10,0,75)；相机挂在实际带插槽的组件上(`GetFirstPersonHost`：只给网格的车是`meshOnlyBody`，其余是`CarMesh`)，插槽按车身(Actor)坐标取，子组件的朝向修正和缩放一起算进去。蓝图车照旧。

- **位置由载具蓝图给**：`firstPersonSocket`(车身网格上的插槽或骨骼名)+`firstPersonOffset`(UE单位，按车身坐标 +X车头、+Y右、+Z上，不随插槽自己的朝向转)。留空或网格上没有这个名字=这辆车没有第一视角(`HasFirstPersonView()` 为 false)。主程序的载具都用座位骨骼 `seat_driver`(在坐垫上表面)，偏移在 `Tools/Internal/Props/make_vehicle_actors.py` 按车型填(眼睛比坐垫高 35~78cm，私家车往前 6cm、卡车往前 20cm，都没过挡风玻璃)，Sample 的坦克在 `make_tank_blueprints.py`(座位往上 1 米，探出舱盖)。
- **什么时候是第一视角**：玩家控制器上记着一个选择(`AForeverPlayerController::IsFirstPersonView`，步行和驾驶共用，见 `Player/ForeverCharacter.md`"V键")。`PawnClientRestart` 时：选了第一视角、在驾驶(不是搭乘)、这辆车有第一视角 → 第一视角，从正前方开始看；否则第三视角。驾驶时 V 键(`ToggleView`)切换并改那个选择；搭乘、或这辆车没有第一视角时 V 键不起作用，选择也不改(下车后步行仍按原来的选择)。
- **相机**：`firstPersonCamera`(C++ 组件，默认不激活)`BeginPlay` 挂到插槽上；切视角只换哪个相机激活，第一视角时弹簧臂不跑。
- **朝向跟车身歪**：第一视角时控制器旋转存的是**相对车身**的朝向(Roll=0)，鼠标照常 `AddControllerYaw/PitchInput`；每帧(Tick)把相机相对插槽的变换设成"插槽逆×(插槽+偏移, `GetFirstPersonLook()`)"，所以相机世界朝向=车身×视线，车翻了画面跟着翻，翻着的车一上去画面就是翻着的。用相对变换而不是每帧设世界朝向，车身被物理挪动时相机跟父组件一起动，不晚一帧。`GetFirstPersonLook()` 是虚函数，默认就是控制器旋转；飞机的环视不用控制器旋转，重写成自己的 `lookYaw/lookPitch`。
- **换算**：切第一视角时把控制器旋转从世界朝向换成相对车身的，切回第三视角时换回去，两边 Roll 都丢掉(第三视角永远正着)。下车由交通组件把控制器旋转设成 `(0, 车身yaw, 0)`，所以下车后 Roll 一定回正；`UnPossessed` 只把相机换回第三视角，不换算。存档写 `GetViewRotationWorld()`(世界朝向)，读档用 `SetViewRotationWorld()`(第一视角时换算成相对车身的)。
- **蓝图怎么配合**：需要区分两种视角的蓝图读 `IsFirstPersonView()`。坦克第一视角时右键瞄准只显示准星：它的瞄准镜头动的是弹簧臂，第一视角相机不在弹簧臂上，所以不用改蓝图。
- **已知限制**：车里不放司机模型，往后看是空座位；眼睛位置是按座位骨骼估的，个别车型挡视线就调 `firstPersonOffset`；车内暗、外面亮时自动曝光会让窗外偏亮。

## 车灯不参与间接光照(2026-12-19)

`BeginPlay`里把本Actor所有局部光源(`ULocalLightComponent`)的`IndirectLightingIntensity`设0：车灯不进Lumen全局光照，
不再把墙面、天花板打出反弹光，Lumen的屏幕探针和辐射度少算这些灯。对所有载具一律(包括mod作者的蓝图，属于引擎层的性能策略)；
半径、亮度这些设计值不动，主程序自己的车和路灯由`Tools/Internal/Props/set_vehicle_lights.py`把半径缩到18米。

## 远处不投影(2026-12-19)

移动的车每帧让它盖住的虚拟阴影页作废，路口几十辆车每辆二三十个材质段都要在阴影里再画一遍；远处的车影子又看不清。
`UpdateFarShadow`(Tick里每帧调，内部每0.25秒、第一次按Actor编号错开)看相机到车的距离：超过`farShadowDistance`(8000，80米)
就把自己当前在投影的组件(车身、火车车厢；灯罩本来不投影)`SetCastShadow(false)`并记下，回到`farShadowReturnDistance`(7000)以内只恢复记下的这些。
放在`if (!vehicle) return`之前，关卡里直接摆的车也适用。每次翻转会重建那个组件的渲染代理，有回差所以不会来回翻。

## 依赖关系

- 依赖：`Core/traffic/vehicle.h`(`Vehicle`，不持有所有权)、`ChaosVehicles` 模块、`VehicleWheelFront/Rear`、`VehicleWheelAnimInstance`、`Input/ForeverKeyBindingSubsystem`(`ExitVehicle`/`Handbrake`/`MeetOption*`)、`Content/Blueprint/Player/Input/{IA_Move,IA_Look,IA_MouseLook,IMC_Default,IMC_MouseLook}`(与 `AForeverCharacter` 共用)。不依赖任何具体车型的骨骼网格资产。
- 被谁依赖：`VehicleMod::blueprintPath`(指向蓝图子类)、`UForeverTrafficFrameworkComponent`(`LoadClass`+`SpawnActor`+`Init`+上下车)、`AVehicleCommandController`、`APlaneElement`/`ABoatElement` 子类。

## 鼠标视角(2026-12-17)

鼠标视角动作(`IA_MouseLook`)单独绑到`InputMouseLook`：先按玩家设置的灵敏度和Y轴反转换算(`UForeverGameUserSettings::ApplyMouseLook`)，再走原来的`InputLook`。手柄视角不经过它。见`Settings/ForeverGameUserSettings.md`。
