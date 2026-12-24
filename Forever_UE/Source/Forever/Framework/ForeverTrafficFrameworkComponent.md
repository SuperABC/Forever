# ForeverTrafficFrameworkComponent

## 职责

- **小汽车**：开局只登记停车位（`carEntries`），`TickComponent`按玩家距离流式生成/销毁`AVehicleElement`；
  玩家走近用MeetOption选"上车"（`UForeverStoryFrameworkComponent::ApplyEnterVehicle`→`ApplyEnterVehicle`），
  驾驶时按Q下车（`AVehicleElement::ExitVehicle`→`ExitVehicle`，带下车点碰撞检测）。
- **线路车（公交/火车/飞机）**：`GenerateVehicles`给`GetRoute()`非空的`Vehicle`生成`AVehicleElement`（`SpawnRouteVehicle`，全部常驻，
- **车头带蓝图也拖车厢**(2026-12-21)：`SpawnRouteVehicle`只要车型有`transitCars`就生成后面的车厢，车厢一律用`AVehicleElement`本身+`SetupMeshOnly`(不用车头的蓝图类)。原来只有只给网格的车头才拖。
- **有轨载具**(2026-12-21，`Vehicle::IsRailBound`，火车站存车线上能开的火车，见`Core/traffic/rail.md`)：`GenerateVehicles`里先于线路车判断，同样`SpawnRouteVehicle`(只给网格+后面的车厢)、常驻、一直运动学，不进`carEntries`/流式/停车替身；`FindOrSpawnVehicle`在`routeVehicles`里找到它。下车不走`ParkPlayerVehicle`(车位一直归它)。
  远处运动学、按Core时刻表走）；载具蓝图指定了线路控制器的线路车(目前只有公交)在玩家附近打开物理(同一个Actor)并交给那个控制器；
  `BuildRouteDebugMesh`/`BuildTracks`是线路调试画线/铺轨道。
- 搭乘、事件、导航测试、测试运行等入口见下。

## 关键设计

### 生成与流式

- `GenerateVehicles`按`vehicle->GetRoute()`是否为空分两条路径：
  - 非空（线路车，2026-12-13 起只用`AVehicleElement`，原来的`ATransitVehicleElement`删了）：`SpawnRouteVehicle`在Core位姿生成——
    mod给了`blueprintPath`就用这个载具蓝图(和停车位里的这种车同一个)；没给(或加载失败)就用`AVehicleElement`本身，在生成参数的`CustomPreSpawnInitalization`里`SetupMeshOnly`挂上`transitMeshPath`的网格(没有网格就是立方体，见`VehicleElement.md`"只给网格的线路车")。
    然后`Init`、`SetKinematicMode(true)`，存进`routeVehicles`(`FindRouteElement`按名字查，多节车厢的只有车头在里面)；之后`AVehicleElement::Tick`自己读`vehicle->GetTransform()`摆放(`IsFollowingRoute`)。
    蓝图指定了线路控制器(`AVehicleElement::lineControllerClass`)的，另登记`FLineVehicleState`（见下）；不看线路/站点/载具的种类名，也不看线路走不走路网。蓝图没指定控制器的不登记，每个蓝图打一条日志(拼出来的车不打)。
  - 为空（小汽车）：用`TrafficComputeWorldPosition`（同`BuildingElement.cpp`的room-local→世界公式）把停车位局部坐标换成世界坐标，
    读档后`Vehicle::GetTransform`记录非零（`AVehicleElement::Tick`每帧写回）就按记录位置，否则放车位（新开局记录全为0）。只登记`FCarEntry`，不生成。
- **流式生成**：离玩家`vehicleSpawnDistance`=12.0（地图单位=120米，2026-12-19 用户定，原来 80 米）以内生成，Z差放大5倍（`TRAFFIC_VERTICAL_DISTANCE_WEIGHT`，和市民同一个度量），
  每帧最多生成`maxVehicleSpawnsPerFrame`=1辆（车是物理骨骼网格+Chaos组件，成本比市民还高）。不全城常驻是因为约200辆预置车加上其它开销曾让游戏线程碰撞重叠更新占了约16ms。
  - 销毁前位置已由`AVehicleElement::Tick`每帧写进`Vehicle::SetTransform`，下次生成用登记项里最新的位置，存档不受影响。
- **流式销毁**(2026-12-15 起由每辆车自己判断)：每帧问`AVehicleElement::ShouldStreamOut(相机位置)`，默认离相机直线距离超过160米，载具蓝图可以重写(飞机另有条件，见`PlaneElement.md`)。以前统一80米，空中没人的飞机也被收回、停在半空，走近时零速度重新生成直着掉下来。
  - 返回true先`UStreamFadeComponent::FadeOut()`，渐隐期间照常行驶/滑翔，淡完(`IsFadedOut`)才收回；途中变回false就淡回来。没人开的直接销毁；在自己导航的把剩余路径交还Core(`HandBackDriveToCore`)，交不回去的(`CanHandBackDrive`为假，跑线路的)保留。
  - 正被玩家操控的不问；生成不到`minVehicleLifetime`(2秒)的不收回。车位被玩家占了、跳时间等别处的销毁仍是瞬间消失，不渐隐。
- **行进中的车只在 80~120 米之间生成**(`minSpawnDistanceFromPlayer`=8，2026-12-19 用户定，原来 40 米)：离玩家更近就继续由 Core 推算，免得在眼前凭空冒出来；停着的车不受这条限制。
- **行进中车辆上限**`maxMovingVehicles`=32：只数AI控制器正在开的非线路物理车；线路车、没人开的滑翔飞机不算。只拦新生成，已经有Actor的车开走不受限，所以可能略超。
  - `SpawnCar`用`ESpawnActorCollisionHandlingMethod::AlwaysSpawn`：车身有真实碰撞，停车位离墙/地板很近，默认碰撞检测会因"生成点被占用"拒绝生成；
    生成高度加`TRAFFIC_HEIGHT_EPSILON`(20，2026-12-21由50改小：50下落太明显)，让刚体靠重力落地——刚体生成时哪怕嵌进地板1个单位，Chaos也会用很大的冲量把车弹飞。
    **流式销毁保留姿态**(2026-12-21)：真车生成着时每帧把完整旋转记进`FCarEntry::rotation`(`bKeepRotation`)，流式销毁后再生成(真车、替身都是)在原位置按这个姿态出现，翻着的车/飞机走远再回来还是翻着的；
    location换成车位或Core推算的位置时(到达、换车位、`TeleportVehicleToSlot`、在Core里行驶)清掉，按那时的朝向摆正生成。停稳换替身的`bSettled`/`settledRotation`优先。加载蓝图失败的登记项标`bBroken`，不再重试。
    行进中(Core推算)的车生成朝向取剩余路径第一段有长度的线段：yaw对准它(倒车段+180)，pitch取它的坡度(倒车段取反)，占位重叠检测的盒子同样带pitch；平着生成在坡上会让车头/车尾插进路面卡住(2026-11-27)。停着的车仍水平。线路车`HandoffToPhysics`打开物理前摆的位姿pitch沿用Core `Vehicle::GetPitch()`，初速度方向同样带pitch。
  - `FindOrSpawnVehicle`：按名字找活着的Actor，没有就不看距离强制生成（剧情`enter_vehicle`/读档恢复"正在开的车"指定的车不一定在附近）；`FindVehicleElement`只返回活着的。
- 线路车不受流式影响，常驻(不在`carEntries`里)。`activeVehicles`只在物理段收录线路车(上车按名字反查用)，运动学的在`routeVehicles`里。

### 上车/搭乘/下车

- `ApplyEnterVehicle(name, controller, bSilent)`（驾驶）：隐藏原pawn并关碰撞，若是`ACitizenElement`标`SetDespawnExempt(true)`，`SetPreviousPawn`，`Possess`；`Vehicle::SetCurrentRoom(nullptr)`（不再算停在房间里）。
  线路车若有线路控制器先`ForcePhysicsMode`（运动学段车没有物理，先切回物理才能开）。
  **必须标despawn-exempt**：隐藏的pawn留在原地，玩家开车远离后会被Populace的距离流式销毁，`previousPawn`悬空，下车时人出不来；下车时对称解除。
  上车到下车期间他仍算"玩家正在操控"(`AForeverFrameworkActor::GetControlledCitizen`会取`previousPawn`，2026-12-15)：Job调度、瞬移、派任务、自然死亡、离城都不动他，清醒度照掉，发工资等指令也认得他。
- `ApplyBoardVehicle`（搭乘）：线路车的`AVehicleElement`(`Vehicle::IsBoardable()`才行)`SetRideMode(true)`后Possess；能切物理的先切(`EnsureLinePhysicsElement`不看距离强制切换)，其余(飞机、火车)在运动学状态下搭。搭乘者只有鼠标视角，车自己跑。
  多节车厢(火车)每节一个Actor，上离玩家最近的那节；`carIndex>=0`(读档)时上指定的一节。见`VehicleElement.md`"多节车厢"。
- `ApplyLeaveVehicle(name, controller, bForce)`（leave_vehicle / force_leave）：`name`非空时只在玩家正在这辆里才执行（公交收班不能把坐在别的车里的玩家踢下来）。
- `ExitVehicle(controller, bForce)`：驾驶/搭乘共用，搭乘者不做遮挡判定，驾驶者除非`bForce`才判定。下车点 = `VehicleMod`的`exitOffsetX/Y/Z`经车身完整transform变换。
  - `bForce`(长按Q / `force_leave`，2026-11-27)的驾驶者改用`FindForceExitLocation`：原下车点翻车时会滚到地下/车顶、贴墙时在墙里。只取车身yaw，在车身局部包围盒(X/Y半长)外扩胶囊半径+30cm取8个候选点(下车点那侧、另一侧、车尾、车头、四角)，中心/高度用世界包围盒；每点向下LineTrace(ECC_Visibility，600cm内)贴地，胶囊`OverlapBlockingTestByChannel(ECC_Pawn)`要空(不忽略车本身)。第一轮还要求从车身中心扫过去不被挡(`IsExitPathBlocked`，不隔墙)，第二轮只要空着，再不行站到车顶(世界包围盒顶上)；都不行退回原下车点并打警告。搭乘者不变。
  遮挡检测用`SweepSingleByChannel`+`ECC_Pawn`（胶囊42x96）从车身中心（Z对齐下车点，整体抬高`kExitSweepLift`避开路面ISM）扫到下车点，并忽略载具自己：
  - 不能用`ECC_Visibility`：这个项目的Pawn碰撞预设忽略它；
  - 不能用Overlap类查询：建筑/房间/园区/市民/车辆边界盒都是Trigger档案，会被误判成挡路；
  - 必须忽略载具自己：车身"Vehicle"档案对`ECC_Pawn`是Block，否则永远下不了车。
  被挡住时同时写屏幕红字和`LogTemp` Warning（含挡住的Actor/组件、起点终点、命中点）。
  **恢复顺序不能变**：先恢复显示/碰撞+重新`Possess`，最后才移动位置——否则移动时碰撞还是disabled不触发`UpdateOverlaps`，车辆触发盒感知不到人回来；
  且`OnOverlapBegin`用`GetPlayerPawn(0)`判断是不是玩家，`Possess`晚于移动会判不通过。只取车身Yaw让人站直。下车后下一帧调`AVehicleElement::EnsureOptionsForPlayer`补弹选项（触发盒的进入事件不一定能带出选项）。
  车辆本身不销毁，原地留着。
- `FireVehicleEvent`：进出载具时给**这辆车自己的**script发`enter_vehicle`/`leave_vehicle`（mode=drive/ride）；`bSilent`用于读档恢复（script变量/选项已随存档恢复，不重复发）。
- 已知小瑕疵：上车后要走远一步才能再上车（`SetActorEnableCollision(false)`不保证同步清掉陈旧重叠记录）。试过`UpdateOverlaps()`强制清（没用）、先挪到远处再隐藏（会触发离开房间/建筑边界盒的误报提示），都不要再试。

### 线路车的 Controller 驱动与远近切换

这套机制不限于公交(目前只有公交的蓝图指定了线路控制器)：
- **切不切物理只看载具蓝图**：载具蓝图(`VehicleMod::blueprintPath`)的`lineControllerClass`(蓝图里的`Line Controller Class`)非空，线路上的这种车才会在玩家附近打开物理，之后由那个控制器开。每种载具用自己的控制器(公交的`BP_BusElement`选`ABusController`)；本组件不认识任何具体的控制器类，也不认识`"bus"`之类的种类名。
- **目前的限制**：时刻表交给控制器的内容是"一圈站点的路网节点id+当前第几腿"(`Route::GetLineStopNodeIds`+`FVehicleCommand::MakeLoop`)，站点没接上路网的线路给不出来，这样的线路车即使蓝图指定了控制器也保持运动学(`HandoffToPhysics`里打一条警告)。要支持不走路网的物理线路车，需要把"怎么从时刻表接手"挪到控制器自己的虚函数里，等第一个这样的载具真要做时再抽。

线路车（`FLineVehicleState::bRouteVehicle`）和跑过"测试运行"的停着的车共用`lineVehicleStates`（按车名）。
- **远近切换**（`UpdatePhysicsHandoff`，每帧最多切一辆，2026-12-13 起不换Actor）：离玩家 pawn 的水平距离超过`linePhysicsExitDistance`(160 米) = 运动学 + Core时刻表；
  进到`linePhysicsEnterDistance`(140 米)以内 = 物理 + 蓝图指定的线路控制器按站序循环(`IsWithinLinePhysicsRange`，滞回)。2026-12-19 用户定；原来是地形 LOD4 的方框(128~480 米)，
  当时 LOD4 外地形碰撞粗，现在地形碰撞是开局全精度建好的，和 LOD 无关了。线路控制器(`SpawnLineController`)用同一个判断注入`SetPhysicsRangeQuery`；
  私家车/卡车的 AI 司机(`GetOrCreateCarDriver`)不注入，一直是物理(它们只在 160 米内存在)。
  "现在是物理段"看`Vehicle::IsPhysicsDriven()`(交给了控制器)，不看车是不是运动学：控制器自己在范围外也会把车切成运动学。
  - 运动学→物理（`HandoffToPhysics`）：`Route::QueryVehicleState`(传入当前实际的游戏秒/真实秒倍率)取线路/腿/是否停靠/剩余停靠，把同一个Actor摆到Core位姿(抬高`TRAFFIC_HEIGHT_EPSILON`，`TeleportPhysics`)，
    `Vehicle::SetPhysicsDriven(true)`（`Route::Update`跳过它，Actor也不再跟时刻表），`ResumePhysics(初速度)`，加进`activeVehicles`，生成控制器并下发`MakeLoop`指令（停靠中带`bStartAtStop/startDwellSeconds/bStopAlreadyEntered`）。
  - 物理→运动学（`HandoffToKinematic`）：先用控制器的`QueryLoopProgress`+`Route::SyncVehicleProgress`把时刻表进度对齐到实车位置（物理车比名义速度慢，不对齐会"瞬移"），再`ClearCommands`（停站补`leave_stop`）、销毁Controller、移出`activeVehicles`、`SetKinematicMode(true)`、`SetPhysicsDriven(false)`、`Route::ResetStopState`（下一次`Update`当第一次观察，正好停着就补发`enter_stop`）。玩家驾驶/搭乘中不收回。
  - Actor被意外销毁(比如物理段掉出世界)：交回时刻表，`SpawnRouteVehicle`重新生成一辆运动学的；生成失败就标`bNoPhysics`不再切。
  - `enter_stop/leave_stop`任何时刻只有一个发出方：运动学段 = Core时刻表（`AForeverFrameworkActor`转发），物理段 = 线路控制器（公交是`ABusController`，`FireStopEvent`，用`stationByNodeId`把辅助导航节点id反查回车站）。
- **测试运行 / 停止运行**（`StartVehicleLineRun/StopVehicleLineRun`，`vehicle_command` Change触发）：`run` = 在使用这种载具的线路里(`CollectLineLoops`按`Route::GetVehicleType()`等于这辆车的mod id筛，站点没接路网的线路给不出环线)随机一条环线的随机站，先`NavigateToNode`，到站后接`LoopNodes`；`stop` = `StopNow`。
  线路车被点过后`bDetached`（退出时刻表，`physicsDriven`锁定，之后由Controller持有，LOD外靠Controller自带的运动学模式）。停着的车第一次被驱动时`FindOrAddLineVehicleState`登记状态（没有时刻表）。控制器一律按这辆车蓝图的`lineControllerClass`生成(`SpawnLineController`)，蓝图没指定的车`run`会被拒绝并打警告；停靠时长问控制器(`GetStopDwellSeconds`)。
- 下车后Controller下一帧自动收回；读档`controlledVehicle`是线路车(`FindRouteElement`找得到)走`ApplyBoardVehicle`。
- 不保存：测试运行状态不进存档，读档后车回到停车位/默认状态（脚本变量`running`会随脚本存档，读档后可能与实际不一致）。

### 导航测试折线

## 停车替身(2026-12-19，OPTIMIZATION.md G3)

停在车位上没人用的车，离玩家远时用`AParkedVehicleProxy`(只有外观和碰撞盒，见`Element/ParkedVehicleProxy.md`)代替真车。
- **能用替身的车**(`CanUseParkedProxy`)：`ParkState::Parked`、没在开(`IsDriving`)、没有线路、没有导航目标(`navTargets`)、没在跑线路/测试运行、没有AI司机(开到地方停稳的会被收回，见"收回没活干的司机")，
  而且蓝图默认值`bRoadVehicle`开着(2026-12-21 由"不是飞机和船"改成看这个字段：不在路网上跑的飞机、船和 mod 的直升机/潜水艇有自己的收回规则或浮力，替身没有物理、还会贴地摆到水底；只看蓝图默认值，不认识具体车型)。
- **生成**：进生成距离(120 米)时，能用替身且离玩家不到`parkedProxyPromoteDistance`(20 米，用户定)之外的先生成替身(每帧最多`maxProxySpawnsPerFrame`=4 个，渐显)，
  否则照旧生成真车。从没停稳过的车(`bSettled`=false，位置是车位+掉落高度)往下打射线贴到地面/楼板。
- **替身换真车**：玩家进 20 米、替身被车撞了(`ConsumeHit`)、要出发(`StartVehicleNavigation`开头)、以及所有走`SpawnCar`的强制生成(上车`FindOrSpawnVehicle`、读档恢复等)。
  `SpawnCar`开头先拆掉替身，真车生成在原位置、**直接完全显示**(`ShowNow`，不走渐显：替身本来就看得见)；停稳过的车按停稳时的完整姿态生成，不再掉落。
- **真车换回替身**(`DemoteToParkedProxy`)：能用替身、没有控制器、存活超过`minVehicleLifetime`、刚体睡着了、没在渐变、离玩家超过`parkedProxyDemoteDistance`(40 米，用户定)：
  记下完整姿态(`bSettled`/`settledRotation`)，同一帧销毁真车、生成替身，不渐变。
- **替身的收回**：离相机超过`parkedProxyStreamOutDistance`(160 米，同真车默认)渐隐后销毁；不再满足"能用替身"(开走了、换车位了等)直接拆掉。
  换车位(`TeleportVehicleToSlot`)、消失(`RerouteOrVanishVehicle`)、`TeardownVehicleActor`都会先拆替身。
- **外观快照**`proxyLooks`：`WarmVehicleClasses`预热每种蓝图时顺手记下；没预热过的类第一次用时现场生成一辆临时车记(`GetProxyLook`)。
- 存档不受影响：Core 的车辆状态一样，替身只是显示方式。

## 玩家导航线（visualize_navigation / M地图 / 手机导航app / T键）

**以Core的导航目标为准**(2026-12-13)：`Player::GetNavigationTarget()`(地址+generation，见`Core/player/player.md`"导航目标")。脚本`visualize_navigation`(地址先按原文、不行再求值，房间/绿化区/建筑/园区都行)、M地图点建筑/清除按钮、手机导航app(`navigation start/stop`请求)、T键测试都只改它。`SyncNavigationTarget()`在`TickComponent`开头(和各入口改完之后立刻)比对generation：变了就`StartGuideToAddress`，地址为空就`ClearGuide`；地址找不到对象(读档后建筑被拆等)打警告并清掉目标。世界还没生成完(`IsInitialGenerationDone`为假)时不比对，免得读档后地址还查不到就被清掉。到达时`FinishGuide`连Core的目标一起清掉。导航目标随存档，读档后新建的组件发现generation不一样就按目标重新规划。
- `StartGuideToAddress`：依次试`LocateRoom`→`LocateGreen`(圆序号省略=随机圆，终点圆内随机一点)→`LocateBuilding`→`LocateZone`。
- **建筑/园区**：`FGuide.entrances`=候选行人出入口(建筑`GetOutsideNodes()`、园区`Zone::GetPedestrianAccessNodes()`)。第一次`RefreshGuide`时每个都规划一次，取路线最短的记进`FGuide.entrance`，之后一直用它(换乘载具重新规划时也是它)。步行：`Map::PlanPedestrianRouteFromNode(当前房间节点, 脚下位置, 出入口节点)`；开车：`PlanVehicleRouteToPoint`到出入口最近的车道(`bEndsAtOutside`，车开到线尾不算到达，下车后`OnPossess`刷新成步行线)。步行时离出入口`guideArriveDistance`以内算到达。
- `GetGuidePath()`/`GetGuideRevision()`：M地图画路线用，路线每次重新规划、裁剪、清掉时版本号加一。



`StartGuide(Room* target)`保存目标并`RefreshGuide()`：按玩家当前Pawn分三种——`ACharacter`（步行，含占有的市民）→`Map::PlanPedestrianRoute`终点是目标房间；非乘客模式的`AVehicleElement`→目标房间名下有能停这辆车的车位(`Room::GetParkingSlots()`里`Accepts(车的类别)`，比如停车场)时先`Map::PlanVehicleRouteToNode`到车位节点(优先离车最近的空车位，没有空位取最近的能停的；房间自己的导航节点一般不在车行图里，直接规划到房间会失败，2026-11-29)，不行再`Map::PlanVehicleRoute`到房间，规划不出来（车到不了）就在`target->GetParentBuilding()->GetOutsideNodes()`（建筑init时记下、进存档的1楼行人外部连接点）里取离车最近且`Map::PlanVehicleRouteToPoint`可达的一个，线终止在那条车道上的垂足（`bEndsAtOutside`）；乘客模式/其它Pawn→只清线，目标保留。线复用`TrackTestNavigationLine`（间隔`guideRefreshInterval`=0.5s），`UpdateGuide`每次把玩家投影到折线上，裁掉已走前缀，偏离折线超过`guideReplanDistance`(2=20m)重新规划；`!bEndsAtOutside`且`Player::GetCurrentRoom()==target`时销毁；终止在外部的线永远不因靠近终点销毁（下车→`AForeverPlayerController::OnPossess`触发`RefreshGuide`→变成步行线）。`TrackTestNavigationLine`每次调用前拷贝`testNavSource`，所以source里可以安全地重新规划。T键入口见`ForeverPlayerController.md`。

**绿化区目标**：`StartGuideToGreen(Green*, circleIndex, endX, endY)`把`FGuide.green/greenCircle/greenEndX/Y`填上(`target`为空)，`HasGuide`两者任一非空即真。步行→`Map::PlanPedestrianRouteToGreen`(人行道走到圆心节点，末尾追加圆内终点)；开车→`PlanVehicleRouteToPoint`到圆心，线终止在车道上(`bEndsAtOutside`，车进不了绿化区，下车后刷新成步行线)。到达判定不看房间：`!bEndsAtOutside`且玩家和终点水平距离<`guideArriveDistance`(0.3=3m)就销毁导航。`visualize_navigation`对地址先试`LocateRoom`，找不到再试`LocateGreen`(圆序号省略=随机一个圆，终点圆内随机)。

### 线路调试画线与铺轨

- **弯道补缝**(2026-12-21，同路网`BuildRoadInstances`)：`BuildTracks`每块是刚性直段，弯道外侧会张开楔形缝。每块两端各沿自身轴向多伸`半宽×tan(块的弦和曲线在这一端切线的夹角)`(夹角最多0.6弧度、伸出不超过块长一半)，半宽取网格包围盒Y；段和段、路径和路径交界处也按切线算，两边各伸一半。内侧重叠处每块头抬尾压`TRACK_TILE_TILT`(0.01cm)免得共面闪烁。块长改按实际弦长(原来没偏移的段用弧长平均值)。

- **`BuildRouteDebugMesh`**：每种`stationType`一个`UProceduralMeshComponent`+MID（`routeDebugMeshes`/`routeDebugMaterials`两个`TMap`，按地图上实际出现的类型现建，颜色按类型名`FCrc::StrCrc32`哈希取色相，不认识任何具体类型），
  遍历`route->GetLines()`的`runs`→`pieces`，按每个`TrackPath`几何采样（`SampleRouteEdge(const TrackPath&)`，每`ROUTE_DEBUG_SAMPLE_STEP`地图单位一个采样点，至少16段，`TSet<const TrackPath*>`去重）连成ribbon，
  路径中点画箭头指示方向，站点的inlet/outlet/stop画小方块。`bShowRouteDebug`（默认false）为false时`ClearMeshSection`而不是跳过，避免旧可视化残留。`stationByNodeId`遍历`RouteLine::runs`。
- **`BuildPiers(Map*, Traffic*)`**：画 `Route::GetPiers()`(Core 选好的桥墩)。mesh 空串=`/Game/Asset/Roadnet/Pier/Cylinder`，用 `GetOrCreateTrackISM` 同一套 ISM 缓存，所以必须在 `BuildTracks`(开头统一清实例)之后调。墩底=`Map::SampleHeight(x,y)`(水面不管，取到的就是水底)，墩顶=`topZ`；缩放读 mesh `GetBounds()`(不假设资产原尺寸和轴心)：水平直径=2×radius，竖直撑满墩高，包围盒中心对齐墩中心。
- **`BuildStationSigns(Map*, Traffic*)`**（2026-12-20）：贴路站点里 station mod 给了 `signAssetPath` 的，每站一个站牌实例，位置和朝向取 `Map::GetSidewalkEdge`（行驶方向右侧人行道的内侧边缘）。和桥墩一样用 `GetOrCreateTrackISM` 的缓存，必须在 `BuildTracks` 之后调。位置不进存档，读档时由站点和所在道路现算。静态网格合并成ISM，骨骼网格和Actor(2026-12-20)交给`ForeverPropFrameworkComponent`按相机距离生成。
- **`BuildTracks`**：对`ShouldInstantiate()`的线路（火车），遍历`route->GetTrackPaths()`（站内连线+站间连线，已去重），**每段用自己的`mesh`/`meshUnit`**（空mesh的段不铺），每个`Connection`段按`BuildRoadInstances`同样的平铺（块数夹在`[0.75,1.5]*unit`，`scaleAlong`拉伸， `meshOffset`不为0时，先把分块点按各自的水平切线往右手侧挪，再按挪过的点重算每块的长度和朝向(弯道内外侧不留缝)。
  `GetOrCreateTrackISM`每种mesh一个`RF_Transient`的ISM，重铺前先`ClearInstances`；不产生重叠事件，同路面ISM）。区别：轨道mesh轴心在中心（沿+X延伸），所以每块摆在自己的**中点**，朝向取起点→终点的3D方向（含坡度）。隧道没有专用标志，由mod直接把段的`mesh`换成隧道资产。读档时同样重铺（几何从存档来）。
- `GenerateVehicles`每个组件实例只调用一次：新开局/读档都经`LoadMap`重建`AForeverFrameworkActor`及其组件，所以不需要清`carEntries`/`activeVehicles`/`routeVehicles`。

## 脚本驱动的车辆导航（vehicle_navigate / vehicle_arrive）

`NavigateVehicle(name, destination)`（`ForeverFrameworkActor::ApplyChange`转发`VehicleNavigateChange`）只入队，`TickComponent`每帧最多处理`maxVehicleSpawnsPerFrame`个：`FindOrSpawnVehicle`（必要时生成车辆Actor，线路车/玩家正在开的车跳过）→ 选目的地（`"random"`=`PickRandomVehicleRoom`：车行导航图里有节点的房间，地下室优先，排除车当前房间；否则`Map::LocateRoom(地址)`）→ `GetOrCreateCarDriver`（通用`AVehicleCommandController`，经`SpawnDriver`，和公交共用）→ `ClearCommands`+`PushCommand(MakeNavigate(房间导航节点id))`。Controller的`SetNavigateFinishedCallback`回调只把结果入队，下一次Tick的`ProcessNavResults`里：到达则`SetCurrentRoom(目的房间)`并给这辆车自己的script发`VehicleArriveEvent`（规划失败只打警告，不重试）；回调不直接发事件，避免`vehicle_arrive`→`vehicle_navigate`→立刻到达的递归。`IsDrivenByController`也认`carDrivers`，所以导航中的车不会被流式销毁。**没有Actor的车和市民一样由Core推算**：`StartVehicleNavigation`对没有Actor的车直接同步规划（`PlanVehicleRouteToNode`），路线（UE单位）交给`Vehicle::BeginDrive`（速度=Controller的`maxSpeed`×`kUnspawnedDriveSpeedScale`(10)，和市民一致），`TickComponent`每帧`AdvanceDrive`推进并写回Transform（`entry.location/yaw`同步），走完发抵达；进入生成距离才`SpawnCar`并`HandOffDriveToActor`（`EndDrive`+Controller重新规划导航到目的房间）；走远（超过销毁距离）`HandBackDriveToCore`把Controller的剩余路径交还Core并销毁Actor。开局不会批量生成Actor。Core推算期间不经过路口管理；推算状态不进存档。
- **收回没活干的司机**(`ReleaseIdleCarDriver`)：每帧对生成着、没人在开(没有指令)、不是玩家在操控的私家车检查：司机空闲(`IsIdle`)且正占着这辆车、没有导航目标和待处理的导航请求、车速低于 20 厘米/秒，持续满 2 秒(世界时间，记在`FCarEntry::driverIdleSince`)就销毁司机(从`carDrivers`去掉)，输入清零并驻车(`SetParked(true)`：没有Controller的车输入不处理、拉手刹也不生效)。下次导航时`GetOrCreateCarDriver`再建。
  不收回的话这辆车因为有司机一直换不回停车替身，还多一个每帧Tick的Controller；等 2 秒是因为到达后脚本常常马上派下一趟(`vehicle_arrive`→`vehicle_navigate`)，立刻收回只会白白销毁再重建。
`GenerateVehicles`不清请求队列（`game_start`比它先发生），`mapRef`没设时`ProcessPendingNavigations`不处理。注意：停在没有车行节点的房间里的车规划不出路线（只有工厂有车行节点）。

## 有序通行的基础设施

- `RegisterDriver/GetDrivers`：被 `AVehicleCommandController` 驱动的车辆登记表（`Setup` 时登记，弱引用，每帧清理失效项），跟车判断遍历它。
- `WarmVehicleClasses()`(2026-11-22)：加载界面"预热车辆"阶段(`AForeverFrameworkActor`)调用，先`UStreamFadeMaterials::WarmUp()`加载渐变模板；对`carEntries`里每种蓝图路径`LoadClass`(存进`warmedVehicleClasses`防GC)并在高空临时生成销毁一次，免得玩家第一次走近时`SpawnCar`同步加载+建物理卡2-3秒(拖网渔船实测)。
- `GetJunctionTraffic()`：第一次用到时按 `mapRef` 的路口建 `JunctionTraffic`（`BuildFromMap`），`GenerateVehicles` 换地图时重置；不依赖 `Traffic::Init`（读档不会重跑它）。
- `GetTrafficClock()`：交通时钟，`TickComponent` 开头（所有早返回之前）累加 `min(DeltaTime, 0.25)`；暂停时 time dilation=0 所以不走。路口的 0.1s 请求间隔和 1s 租约都按它。
- 市民（`ACitizenController::GateCrosswalk`）也通过它拿路口管理器和时钟。

## 依赖关系

- 依赖：`ForeverFrameworkActor`（`GetOwner()`拿`GetStoryFramework()`/`GetTerrainFramework()`）、`ForeverStoryFrameworkComponent`（`BroadcastToVehicle`）、
  `Source/Core`的`traffic/traffic.h`/`vehicle.h`/`route.h`/`station.h`、`map/map.h`/`building.h`/`room.h`（停车位世界坐标）、
  `Element/VehicleElement.h`、`Controller/VehicleCommandController.h`、`Element/CitizenElement.h`（despawn豁免）。
- 被依赖：`AForeverFrameworkActor::BeginPlay()`在`EnsureTrafficGenerated()`→`EnsureStoryGenerated()`之后依次调用`GenerateVehicles`/`BuildRouteDebugMesh`/`BuildTracks`
  （必须排在`EnsureStoryGenerated()`之后——车辆script的`game_start`要先广播完，生成`AVehicleElement`时建触发盒烘焙的选项快照才不会是空的）；
  `UForeverStoryFrameworkComponent`调用`ApplyEnterVehicle`/`ApplyBoardVehicle`/`ApplyLeaveVehicle`；`AForeverFrameworkActor`调用`StartVehicleLineRun`/`StopVehicleLineRun`（以及读档恢复时的`ApplyBoardVehicle`）；
  `AVehicleElement::ExitVehicle`调用`ExitVehicle`；`AForeverFrameworkActor`的`visualize_navigation`和`AForeverPlayerController`（`TestNavigate`/`OnPossess`）调用`StartGuide`/`RefreshGuide`；`ABusController`调用`FireStopEvent`。

## 跳时间后的线路车
`ResyncLineVehiclesAfterTimeSkip()`：线路车的物理车(实车位置)已跟时刻表脱节，全部`HandoffToKinematic(state, false)`(不对齐实车进度)，
靠近玩家的之后由`UpdatePhysicsHandoff`按时刻表位置重新切物理。玩家在开/搭乘的不动。

## 车位占用、进出库、玩家停车

- **寻路预定**：`StartVehicleNavigation`先`ClearReservation`，再在目的房间`FindFreeSlot(车的种类)`(`random`目的地由`PickRandomVehicleRoom`
  挑有空闲且沿车行图走得到的车位的房间)，`ReserveSlot`成功才继续，**没有空闲车位=拒绝**(记一次失败结果，随机目的地会换一个重试)。目标节点=车位的导航节点。
  到达(`ProcessNavResults`)时`ArriveAtReservedSlot`转成停靠；失败时`ClearReservation`。
- **出库**：车停在车位里时，Controller的`PlanAndFollow`/Core推算分支都走`Map::PlanVehicleRouteFromSlot`(倒车到与车位相连的connection另一端再远1个`VehicleMod::sizeX`)，规划成功才`ReleaseSlot`。
  Core推算(无Actor)的路径点`DrivePoint.reverse`标倒车段；`HandOffDriveToActor`遇到还在倒车就用`FVehicleCommand::MakeFollowPath`把剩余路径原样交给Controller
  (重新规划会丢倒车段)，`HandBackDriveToCore`把`GetRemainingWaypoints`返回的`bReverseFirst`写回`path[0].reverse`。
- **消失的车**(`Vehicle::ParkState::Vanished`)：`TickComponent`不为它生成Actor；下次`StartVehicleNavigation`直接瞬移：预定转停靠、`SetTransform`/登记项位姿=车位位姿、记一次到达。
- **玩家上车**(`ApplyEnterVehicle`)：`ReleaseSlot`+`ClearReservation`，清掉它的脚本导航指令。
- **玩家下车**(`ExitVehicle`→`ParkPlayerVehicle`)：取`Player::GetCurrentRoom()`，车位姿换建筑局部后`Room::FindSlotContaining`，且车位允许这辆车的种类，则`BindSlot`占上。
  该车位原本被在途车预定的，`RerouteOrVanishVehicle`：同房间另找空车位重新导航(有Actor→Controller重规划；Core推算→重新`BeginDrive`)，找不到就从地图消失(`SetVanished`，销毁Actor，视为已到达，补发到达事件；
  未到`minVehicleLifetime`的先隐藏、到点再销毁，避免Chaos物理代理未建好就销毁崩溃)。

## 预设车位导航与存档行驶状态
`NavigateVehicleToSlot(name, room, slot)`：目标车位已预订，直接规划；导航成功/失败都经`OnVehicleNavigationFinished(vehicle, room, bArrived)`回调(由ForeverFrameworkActor接到市民域)。`SyncDrivesToCore/ClearDriveSnapshots`在存档前后写/清行驶快照；`GenerateVehicles`尾部恢复快照并强制生成`wasSpawned`的车。

## 组织任务与跳时间虚拟时钟（2026-11-16）

- `TeleportVehicleToSlot(车,房间,车位)`：兜底瞬移停车(销毁Actor/Controller、结束推算、停靠)，组织任务的车开不回去时用。
- 跳时间：`BeginTimeSkip`把脚本/通勤/任务导航中的车(有navTargets、无路线)交回Core后按剩余路径转成`FSkipDrive`腿；
  跳期间`StartVehicleNavigation`改走Core规划+`RegisterSkipDrive`(先拆Actor)，不再`BeginDrive`；`CompleteSkipLegs`停靠到预订车位、
  `ProcessNavResults`触发`OnVehicleNavigationFinished`+`vehicle_arrive`，并当场处理由此发起的下一段导航(带多出来的时间)；
  `EndTimeSkip`把没走完的腿按进度插值后`BeginDrive`续跑。腿上的车不参与流式生成。

## 路线调试 show_route（2026-11-17）

`ToggleRouteWatch(name)`建一条`FRouteWatch`(ProceduralMesh+独立颜色MID)，`UpdateRouteWatches`在Tick里每0.2秒刷新；载具路径`GetVehicleRoutePath`(跳时间腿/Actor的VehicleCommandController/Core推算)，
市民路径`UForeverPopulaceFrameworkComponent::GetRoutePath`。和玩家导航线(`testNavMesh`)是两套，互不覆盖。

## 导航请求按毫秒预算(2026-11-16)

`ProcessPendingNavigations`不再按`maxVehicleSpawnsPerFrame`个数限制，改为每帧至少处理1个、之后用满8ms预算(最多64个)；超过30ms会打Warning。`StartVehicleNavigation`里单次路线规划超过20ms也会打Warning，用来定位瓶颈。

## 脱困(2026-11-16)

被Controller驱动的物理车(`IsDrivenByController`，非玩家)位置超过`stuckTimeoutSeconds`(默认60，**现实时间**，暂停不计)没离开锚点`stuckMoveThreshold`(100UE单位)，就先渐隐(`FCarEntry::bRecycling`，玩家靠近也不取消)，淡完`HandBackDriveToCore`销毁Actor、剩余路径交回Core推算，并在`respawnBlockedUntil`(30游戏秒)内不在原地重新生成。车正被前车/路口(含红灯)挡着(`FindActiveDriver(element)->IsTrafficStopping()`)时时限放宽到`stuckTimeoutSeconds×trafficWaitStuckFactor`(默认5倍=300秒)：排队等灯不该被交还Core(交回去就不守红绿灯了)，真堵死的路口还是能解开。公交等交不回去的失败后再等一个周期。日志`脱困：车辆 ...`。

脱困补充：线路车(`bRouteVehicle`、没脱离时刻表)交不回Core导航，卡住后走`TeleportLineVehicleToNextStop`：读控制器`QueryLoopProgress`，`Route::SyncVehicleProgress(leg, 1.0)`把时刻表进度推到这一腿终点(下一站)，再`HandoffToKinematic(state, false)`收回物理Actor，之后`UpdatePhysicsHandoff`按时刻表位置重新切物理。停靠中/玩家在开的不处理。日志`脱困：公交 ...`。

- **Tick组 = `TG_PostPhysics`**：组件默认`TG_DuringPhysics`，和Chaos(含载具异步模拟线程)并行；本组件的`TickComponent`会销毁载具Actor，悬挂约束随之释放，物理线程可能正在`ApplySuspensionForces`里读它，打包版崩溃(访问`0xffffffffffffffff`)即此；放到物理之后tick避开。`traffic`测试套件(`Source/Test`)带玩家反复传到行驶中的车旁边来复现这类生成/销毁竞争。
