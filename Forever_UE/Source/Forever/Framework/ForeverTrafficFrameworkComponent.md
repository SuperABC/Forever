# ForeverTrafficFrameworkComponent

## 职责

- **私家车/卡车**：`GenerateVehicles`把线路以外的车登记进`carEntries`，`TickComponent`按玩家距离流式生成/销毁`AVehicleElement`(或停车替身)；玩家走近用MeetOption选"上车"(`UForeverStoryFrameworkComponent::ApplyEnterVehicle`→`ApplyEnterVehicle`)，驾驶时按Q下车(`AVehicleElement::ExitVehicle`→`ExitVehicle`)。
- **线路车(公交/火车/飞机)和有轨载具**：`GenerateVehicles`为它们生成常驻的`AVehicleElement`(`SpawnRouteVehicle`)，远处运动学按Core时刻表/轨道走；载具蓝图指定了线路控制器的线路车在玩家附近打开物理(同一个Actor)交给控制器；`BuildRouteDebugMesh`/`BuildTracks`/`BuildPiers`/`BuildStationSigns`是线路调试画线和静态设施。
- 车辆导航、车位占用、上下车、跳时间虚拟时钟、有序通行(路口/跟车)、停车替身等见下。

## 关键设计

### 生成与流式

- `GenerateVehicles(Map*, Traffic*)`在`traffic->Init`之后调用一次：记下`mapRef`/`trafficRef`，清掉上一局/读档遗留的`lineVehicleStates`/`stationByNodeId`/`carDrivers`/`navTargets`/缓存等，然后遍历`traffic->GetVehicles()`：
  - `vehicle->IsRailBound()`(见`Core/traffic/rail.md`)：`SpawnRouteVehicle`常驻、一直运动学，位姿由Core沿轨道算好，不进`carEntries`、不流式、不用停车替身。玩家驾驶时由`AVehicleElement`把输入写进Core的`RailState`。
  - 有`Route`：`SpawnRouteVehicle`生成常驻车辆。载具蓝图有`lineControllerClass`时登记`FLineVehicleState`(`bRouteVehicle=true`、`element`、`vehicle`)；没有控制器(并且不是只给网格的车)按蓝图类打一条"一直是运动学"的日志。
  - 其他车：`AddCarEntry`只登记，不生成。
- `SpawnRouteVehicle(Vehicle*)`：载具蓝图存在并加载成功就用蓝图类；否则用`AVehicleElement`本身，在生成参数的`CustomPreSpawnInitalization`里`SetupMeshOnly(vehicle)`。生成位姿取Core的`GetTransform`(乘1000)和`GetPitch`；`Init`后`SetKinematicMode(true)`，存进`routeVehicles`(按`Vehicle::GetName()`)。若`GetTransitCars()`非空，车头之后每节车厢各生成一个只给网格的`AVehicleElement`(`SetupMeshOnly(vehicle, index)`，共用同一个Core `Vehicle`)，`Init`+运动学，由车头的`AddTrailingCar`记着；`routeVehicles`里只有车头，`FindRouteElement`按名字查车头。
- `AddCarEntry`：从房间/车位算世界位姿(`GetParkedPose`：房间中心+车位局部偏移，Z=楼层世界高度×1000+`TRAFFIC_HEIGHT_EPSILON`，朝向=建筑朝向+车位朝向)；若`Vehicle::GetTransform`记录过非零位姿(读过档/上次生成过)就按记录位置和yaw。`RegisterParkedVehicle`在开局`game_start`之后补登记新建的车(还没`GenerateVehicles`时什么都不做)。
- **离城者车辆移除**：`HandlePendingVehicleRemovals()`在Core真正delete前处理`Traffic::GetPendingVehicleRemovalNames()`：玩家若在车内先`ApplyLeaveVehicle(bForce=true)`；销毁普通车的`AVehicleElement`/停车替身/`carDrivers`、线路状态和对应`activeVehicles`/`routeVehicles`，清掉`navTargets`/`randomTargets`/`skipDrives`/`pendingNavigations`/`pendingNavResults`/`routeWatches`等仍会按车名或原始指针取车的状态；随后由`WorldStep`统一flush Core。`AForeverFrameworkActor`的`onDeparted`和`remove_npc`也调用它。
- **流式生成**：`TickComponent`的流式扫描只遍历`carEntries`，用`TrafficStreamingDistance`(Z差×5)比较玩家位置和`entry.location`：
  - 静止的车：距离<`vehicleSpawnDistance`(12=120米)生成；能使用替身且距离≥`parkedProxyPromoteDistance`(20米)时先生成替身。
  - 行进中的车(Core在推演)：还有`minSpawnDistanceFromPlayer`(8=80米，近了不生成，避免在眼前冒出来)、`maxMovingVehicles`(32，只数已生成、有AI控制器在开、非运动学的非线路物理车)、每帧`maxVehicleSpawnsPerFrame`(1，生成Costly的Chaos载具)；`SpawnCar(bCheckSpace=true)`还检查：离`Map`的路口中心2D距离小于`minSpawnDistanceFromJunction`(4=40米)不生成；车头朝向远离玩家(玩家→车方向与车头同向)不生成；与已有Vehicle通道物体的车身盒重叠不生成。
  - 没有Actor且在Core里`IsDriving()`的车每帧`AdvanceDrive(GetWorld()->GetTimeSeconds())`推进位置并写回`entry.location/yaw`；走完把到达结果入队。`skipDrives`里的车不生成。`pendingRestoreVehicleSpawns`(存档时有Actor的车)在流式扫描之前每帧最多`maxVehicleSpawnsPerFrame`个强制生成，不看距离。
- `SpawnCar(FCarEntry&, bCheckSpace)`：`LoadClassOf`取蓝图，失败打警告、标`entry.bBroken`并不再重试。若当前是替身先拆掉(`bFromProxy`)。行进中的车按剩余路径第一段有长度的线段定yaw(倒车段+180°)和pitch(倒车段取反)；否则停着的车用已停稳的`settledRotation`，或流式销毁前记下的`rotation`(`bKeepRotation`)，否则用`entry.yaw`水平生成。`bCheckSpace`时做上面的路口/朝向/车身重叠检测。用`AlwaysSpawn`，`Init(vehicle,nullptr)`，写`activeVehicles`/`entry.element`/`spawnedAt`；有替身则真车`ShowNow`直接显示，否则`Appear`渐显。
- **流式销毁**：每辆车自己`ShouldStreamOut(cameraLocation)`判定，默认离相机>160米(`streamOutDistance`可蓝图像改)。`TickComponent`算`bWantOut = (entry.bRecycling || (存活≥minVehicleLifetime(2秒) && ShouldStreamOut)) && (!bDriven || CanHandBackDrive(entry))`：不收回就`FadeIn`；收回先`FadeOut`，淡完才处理。玩家操控中的车直接跳过。`bDriven`(有AI/线路控制器在发指令)且能交还的回Core推算：`HandBackDriveToCore`；不能交还(跑线路的)不淡出/保留。其它(没人开)直接销毁Actor。`entry.bRecycling`是脱困渐隐；它淡完并成功交还后`respawnBlockedUntil=now+30`。
- 车位被玩家占了/消失的车(`ParkState::Vanished`)不生成，等下次导航瞬移。`FindOrSpawnVehicle`按名字查`activeVehicles`，否则对`carEntries`无条件`SpawnCar`(不看距离，为了剧情`enter_vehicle`/读档恢复)，再查可切物理的线路车(`EnsureLinePhysicsElement`)和有轨载具(`FindRouteElement`)；`FindVehicleElement`只返回`activeVehicles`里的活Actor。`activeVehicles`包含生成着的私家车和**物理段**线路车；运动学线路车与有轨车在`routeVehicles`里。
- `minSpawnDistanceFromJunction`/`SpawnCar`的朝向判断等只作用于行进中的车；停着的车只看`vehicleSpawnDistance`和占位检测。
- 高度余量`TRAFFIC_HEIGHT_EPSILON`=20：车身是模拟刚体，生成点哪怕嵌进地板也要靠Chaos冲量弹飞，所以略抬高让重力落地；`AlwaysSpawn`跳过默认的生成碰撞拒绝。流式销毁前`entry.rotation`记完整姿态(`bKeepRotation`)，位置换成车位或Core推算时清掉，停稳换替身的`bSettled/settledRotation`优先。加载蓝图失败的登记项标`bBroken`。

### 停车替身

停在车位上、没人用的车离玩家远时用`AParkedVehicleProxy`(只有外观和碰撞盒，见`Element/ParkedVehicleProxy.md`)代替真车。

- **能用替身的车**(`CanUseParkedProxy`)：`ParkState::Parked`、没在开(`!IsDriving`)、没有`Route`、不在`navTargets`、不在`lineVehicleStates`、没有AI司机(`carDrivers`无效)，并且蓝图默认值`bRoadVehicle`开着(替身没有物理、会贴地摆到水底，飞机/船/直升机/潜水艇这类不用；只读蓝图默认值，不认识具体车型)。
- **生成**：流式扫描里静止车在`vehicleSpawnDistance`(120米)内、离玩家≥`parkedProxyPromoteDistance`(20米)时先生成替身，每帧最多`maxProxySpawnsPerFrame`=4个、渐显。已停稳过的按`settledRotation`摆，流式销毁过的真车按`rotation`摆；从没停稳过(`!bSettled && !bKeepRotation`)的从车位+掉落高度向下对`WorldStatic`打射线贴地，没击中就减`TRAFFIC_HEIGHT_EPSILON`。外观快照来自`WarmVehicleClasses`(`proxyLooks`)；没预热过的类第一次用时`GetProxyLook`现场生成一辆临时车记。
- **替身→真车**：玩家进入`parkedProxyPromoteDistance`(20米)以内、`ConsumeHit()`(被`AVehicleElement`撞到)、`StartVehicleNavigation`开头发现是替身、`FindOrSpawnVehicle`等强制生成时都走`SpawnCar`：先拆替身，真车生成在原位置、`ShowNow`直接完全显示(不渐显)；停稳过的车按`settledRotation`生成，不再掉落。
- **真车→替身**(`DemoteToParkedProxy`)：Tick里对`carEntries`中生成着的车检查：能使用替身、没有活跃的指令控制器(`!bDriven`、没在回收渐隐、`element->GetController()`为空)、存活≥`minVehicleLifetime`、离玩家>`parkedProxyDemoteDistance`(40米)、车身刚体睡着了(`!RigidBodyIsAwake`)、`streamFade`完全显示时，记下`settledRotation`+`bSettled`、同一帧销毁真车并生成替身(不渐变)。
- **替身收回**：离相机超过`parkedProxyStreamOutDistance`(160米，同`AVehicleElement::streamOutDistance`默认)先渐隐、淡完销毁；不再满足"能用替身"直接拆掉。换车位(`TeleportVehicleToSlot`)、消失、销毁Actor等也先拆替身。存档不受影响：Core车辆状态一样，替身只是显示方式。

### 上车/搭乘/下车

- `ApplyEnterVehicle(name, controller, bSilent)`：找不到车辆或当前没有Pawn就返回；**当前Pawn已经是载具(`AVehicleElement`)时直接拒绝并打警告**，不寻车、不改原载具或玩家状态。否则`FindOrSpawnVehicle`。若这辆线路车已有线路控制器，先`ForcePhysicsMode`切回物理。然后`ReleaseSlot`、`ClearReservation`、`SetCurrentRoom(nullptr)`，清掉该车的脚本导航指令和`navTargets`，通知市民域`OnTaskVehicleTaken`取消任务。原Pawn若是`ACitizenElement`标`SetDespawnExempt(true)`(否则隐藏后会被人口流式销毁，`previousPawn`悬空、下车时人出不来)；隐藏+关碰撞，`SetPreviousPawn`，`Possess`；非静默时发`enter_vehicle`(`mode="drive"`)给这辆车自己的脚本。
- `ApplyBoardVehicle(name, controller, bSilent, carIndex)`(搭乘)：**当前Pawn已经是载具时同样先拒绝**，不会为搭乘请求切线路车物理或隐藏原载具；当前没有Pawn也返回。否则`IsSwitchableRouteVehicle`则先`EnsureLinePhysicsElement`(不看距离切物理)，否则`FindRouteElement`；要求`Vehicle::IsBoardable()`。多节车按`carIndex`(读档恢复，越界退回车头)或`FindNearestCar`选一节；撤掉整列车的选项；隐藏/关碰撞/despawn豁免原Pawn，`SetPreviousPawn`、`SetRideMode(true)`、`Possess`，非静默发`enter_vehicle`(`mode="ride"`)。
- `ApplyLeaveVehicle(name, controller, bForce)`：`name`非空时只在玩家正在这辆里才执行(公交收班不能把坐在别的车里的玩家踢下来)，否则就是`ExitVehicle`。
- `ExitVehicle(controller, bForce)`：驾驶和搭乘共用。搭乘者(`IsRideMode`)不做遮挡判定；驾驶者除非`bForce`才判定。下车点=`VehicleMod`的`exitOffsetX/Y/Z`经车身完整transform变换。`bForce`的驾驶者改用`FindForceExitLocation`：只取车身yaw，在车身局部包围盒(X/Y半长)外扩胶囊半径+30cm取8个候选(下车点那侧、另一侧、车尾、车头、四角)，中心/高度用世界包围盒；每点向下`ECC_Visibility`线(600cm内)贴地，胶囊`OverlapBlockingTestByChannel(ECC_Pawn)`要空(不忽略车本身)；第一轮还要求从车身中心扫过去不被挡(`IsExitPathBlocked`，不隔墙)，第二轮只要空着，再不行站到车顶，都不行退回原下车点并打警告。普通下车用`ECC_Pawn`胶囊(42x96) sweep 从车身中心(Z对齐下车点、抬高`kExitSweepLift`=40避开路面)到下车点，忽略载具自己；不能用`ECC_Visibility`(Pawn预设忽略它)，也不能用Overlap类查询(建筑/房间/园区/市民/车辆边界盒是Trigger，会误判)；被挡住时同时写红字和`LogTemp` Warning。成功后解除despawn豁免，恢复显示/碰撞并重新`Possess`，最后才移动位置(顺序不能反：否则碰撞disabled不触发`UpdateOverlaps`，且`OnOverlapBegin`用`GetPlayerPawn(0)`会判不通过)；只取车身Yaw站直并设`ControlRotation`。发`leave_vehicle`(`mode=drive/ride`)给这辆车的脚本；非搭乘且非`RailBound`才`ParkPlayerVehicle`。下一帧`EnsureOptionsForPlayer`补弹选项。车辆本身不销毁。
- `FireVehicleEvent`：`enter_vehicle`/`leave_vehicle`只发给**这辆车自己的**script；`bSilent`用于读档恢复(变量/选项已存档恢复，不重发)。
- 已知小瑕疵：上车后要走远一步才能再上车(`SetActorEnableCollision(false)`不保证同步清掉陈旧重叠记录)。`UpdateOverlaps()`强制清无效；先挪到远处再隐藏会触发离开房间/建筑边界盒的误报提示，都不采用。

### 线路车的 Controller 驱动与远近切换

- **切不切物理只看载具蓝图**：`VehicleMod::blueprintPath`对应的`AVehicleElement::lineControllerClass`(蓝图`Line Controller Class`)非空，才在玩家附近打开物理交给该控制器；本组件不认识具体控制器类/载具种类。只给网格的线路车没有蓝图，永远运动学。`SpawnLineController`按`element->lineControllerClass`生成控制器。
- **交给控制器的时刻表内容**：`Route::GetLineStopNodeIds`给出"一圈站点的路网节点id"，`HandoffToPhysics`拼成`FVehicleCommand::MakeLoop`。站点没接路网的线路给不出环线：即使蓝图指定了控制器也保持运动学(`HandoffToPhysics`里打警告并标`state.bNoPhysics=true`)。
- `FLineVehicleState`：`vehicle`、`name`、`bRouteVehicle`(有Core时刻表)、`bDetached`(已退出时刻表，由Controller持有)、`bNoPhysics`(永远运动学)、弱引用`element`/`controller`。线路车和跑过"测试运行"的普通车共用`lineVehicleStates`(按车名)。
- **远近切换**(`UpdatePhysicsHandoff`)：`GenerateVehicles`之后、`IsInitialGenerationDone`之后才执行，每帧最多切换一辆。对`bRouteVehicle && !bDetached && !bNoPhysics`的状态：
  - `element`失效(Actor被意外销毁，例如物理段掉出世界)：销毁Controller、移出`activeVehicles`、`SetPhysicsDriven(false)`、`Route::ResetStopState`，`SpawnRouteVehicle`重建运动学车；生成失败记`bNoPhysics`。
  - `bPhysics=Vehicle::IsPhysicsDriven()`(交给了控制器，不看当前是物理还是控制器自己的运动学)。用`IsWithinLinePhysicsRange(position, bPhysics)`按玩家Pawn的水平距离判断(不拿相机；没有Pawn保持原状态)：已物理时阈值为`linePhysicsExitDistance`(16000=160米)，未物理时`linePhysicsEnterDistance`(14000=140米)，滞回。范围内且未交给控制器→`HandoffToPhysics`；范围外且已交给控制器且不是玩家操控→`HandoffToKinematic`。玩家在开/搭乘的不收回。
  - `SpawnLineController`创建后将`SetPhysicsRangeQuery`注入同一个范围判断；私家车AI司机(`GetOrCreateCarDriver`)不注入，一直是物理(它们只在160米内存在)。
- **运动学→物理**(`HandoffToPhysics`)：`Route::QueryVehicleState`取线路/腿/是否停靠/剩余停靠(传入当前实际游戏秒/真实秒倍率：`60 * kTimeFlowRatio`，默认1)；同一个Actor摆到Core位姿(抬高`TRAFFIC_HEIGHT_EPSILON`，`TeleportPhysics`)，`SetPhysicsDriven(true)`，`ResumePhysics(forward * schedule.speedMapPerRealSecond * 1000)`，加进`activeVehicles`，生成并接管控制器，下发`MakeLoop`：停靠中带`bStartAtStop/startDwellSeconds/bStopAlreadyEntered`，行驶中带`legFromNode`让这一腿走Core原路线。
- **物理→运动学**(`HandoffToKinematic(state, bSyncProgress=true)`)：先用`QueryLoopProgress`+`Route::SyncVehicleProgress`把时刻表进度对齐到实车位置(物理车比名义速度慢，不对齐会瞬移)，再`ClearCommands`(停站补`leave_stop`)、销毁Controller、移出`activeVehicles`、`SetKinematicMode(true)`、`SetPhysicsDriven(false)`、`Route::ResetStopState`(下一次Update当第一次观察，正好停着就补发`enter_stop`)。跳时间等场合传`bSyncProgress=false`，以时刻表为准。
- `enter_stop/leave_stop`同一时刻只有一个发出方：运动学段=Core时刻表(`AForeverFrameworkActor`转发)，物理段=线路控制器(如`ABusController::FireStopEvent`，用`stationByNodeId`把辅助导航节点id反查车站)。
- **测试运行/停止运行**(`StartVehicleLineRun`/`StopVehicleLineRun`，由`vehicle_command` Change驱动)：`run` = 找可切物理的线路车先`EnsureLinePhysicsElement`，否则`FindOrSpawnVehicle`；要求蓝图有`lineControllerClass`；`FindOrAddLineVehicleState`(普通车首次被驱动时登记，`bNoPhysics=true`、没有时刻表)；`CollectLineLoops`收集`Route::GetVehicleType()==车辆类型`且站点接上路网的环线；随机一条环线、随机一个站，先`NavigateToNode`，到站后接`LoopNodes`(带`bStartAtStop`、停靠时长取`GetStopDwellSeconds`、`bFireEnterAtStart`)。线路车开始测试运行即`bDetached=true`、`SetPhysicsDriven(true)`退出时刻表，之后由Controller持有(LOD外靠Controller自带运动学模式)。`stop` = 对已有状态的控制器`StopNow`；若原来是线路车则先确保物理表示、`SetPhysicsDriven(true)`、`bDetached=true`。没登记状态或没控制器的车`stop`不做。
- 不保存测试运行状态：读档后线路车回时刻表，普通车回停车位/默认状态；脚本变量`running`随脚本存档，读档后可能与实际不一致。
- 玩家上下线路车的搭乘/驾驶见上；读档`controlledVehicle`是线路车时走`ApplyBoardVehicle`。下车后线路控制器下一帧自动重新Possess/由远近切换收回。

### 脚本驱动的车辆导航与车位

- `NavigateVehicle(name, destination)`只入队；`ProcessPendingNavigations`在`TickComponent`里按毫秒预算处理：`mapRef`/`trafficRef`没设就不处理；每帧至少1个，之后超过8ms就停，最多64个，单帧>30ms打Warning。`NavigateVehicleToSlot(name, room, slot)`是调用方已预订车位的请求(通勤)，`StartVehicleNavigation`保留该预订、不重新挑车位；预设请求任何失败都会产生`bArrived=false`结果，保证`OnVehicleNavigationFinished`被调用。
- `StartVehicleNavigation`：线路车(有`bRouteVehicle`状态)直接拒绝；按名字在`carEntries`找车；当前是替身先`SpawnCar`换成真车；玩家在开就拒绝。非预设请求先`ClearReservation`。如果车停在房间且车位节点/房间节点不在车行图里，跳过并拒绝(没有路可规划)。目的地：预设的room/slot，或`"random"`=`PickRandomVehicleRoom`，或`Map::LocateRoom(地址)`；目标必须有允许该车种类的空闲车位并`ReserveSlot`成功，否则排队失败结果(随机目的地换一个重试，最多5次)。拿到目的车位的`navigationNode`后写`navTargets`/`randomTargets`。
  - `PickRandomVehicleRoom`：房间要有车位节点在车行图里、该车位允许车种类且空闲；优先只用有地下车位(`layer<0`)的房间(有地下室就只从地下室挑，否则全部)；车在车位/房间时只挑从该起点沿车行图可达的车位(懒算`reachableCache`)；排除车当前房间。
  - 已`Vanished`的车：直接`ArriveAtReservedSlot`、按车位`GetParkedPose`写`Vehicle::SetTransform`和登记项，记到达。
  - 有Actor：跳时间期间先把位姿写回Core、`TeardownVehicleActor`，之后走无Actor的Core规划+虚拟时钟；否则`GetOrCreateCarDriver`(通用`AVehicleCommandController`)+`MakeNavigate(nodeId)`。
  - 无Actor：`GetParkingSlot`时`PlanVehicleRouteFromSlot`(先倒出到与车位相连的connection另一端再远一个车长)，否则`PlanVehicleRouteToNode`；>20ms打Warning。路径点乘1000、Z加`TRAFFIC_HEIGHT_EPSILON`，`reverseFirstSegment`写进`path[0].reverse`。成功后`ReleaseSlot`、`SetCurrentRoom(nullptr)`；跳时间→`RegisterSkipDrive`；否则`BeginDrive(path, dest, now, GetDefault<AVehicleCommandController>()->maxSpeed * kUnspawnedDriveSpeedScale)`，若立刻不算在行驶就当作到达。
- **Core推算期间**(无Actor)：`kUnspawnedDriveSpeedScale=10`，速度和市民无Actor一致。进入生成距离才`SpawnCar`并`HandOffDriveToActor`：`EndDrive`后把剩余路径原样交给Controller(倒车阶段用`MakeFollowPath`保留倒车；普通用`MakeNavigate`重新规划即可)；走远超过销毁距离`HandBackDriveToCore`把Controller剩余路径写回Core并销毁Actor。Core推算不经过路口管理；推算状态不进存档(但存档快照会转成`BeginDrive`)。
- `OnCarNavigateFinished`只把结果入队，下一次Tick的`ProcessNavResults`处理：到达时`OnVehicleNavigationFinished(vehicle,room,true)`后在车位`ArriveAtReservedSlot`(没有预订就`SetCurrentRoom(room)`)，有story时给这辆车自己的脚本发`VehicleArriveEvent`；失败(规划/预订失败)清预订、随机最多重试5次，否则打Warning并`OnVehicleNavigationFinished(...,false)`(不重试)。回调不直接发事件，避免`vehicle_arrive`→`vehicle_navigate`的递归。
- **收回没活干的司机**(`ReleaseIdleCarDriver`)：每帧对`carEntries`里生成着、有`carDrivers`司机、没在玩家操控的车检查：司机`IsIdle()`且仍占着这辆车、没有`navTargets`和待处理的导航请求、`|GetForwardSpeed()|<20`，连续满2秒(世界时间，`driverIdleSince`)就销毁司机、从`carDrivers`去掉，输入清零并`SetParked(true)`(没有Controller时手刹不生效，驻车走Chaos ParkingEnabled)。不收回的话这辆车换不回替身、多一个每帧Tick的Controller；等2秒是因为到达后脚本常马上派下一趟。
- `IsDrivenByController`=`FindActiveDriver`(有指令的`carDrivers`或`lineVehicleStates`里的线路控制器)非空。`CanHandBackDrive`要求`navTargets`有目的房间、`carDrivers`有有效司机、且`GetRemainingWaypoints`剩余路径≥2点；`HandBackDriveToCore`按同样条件把剩余路径(保留`bReverseFirst`)交给`Vehicle::BeginDrive`，清`carDrivers`/`activeVehicles`并销毁Actor。`HandOffDriveToActor`见上。
- **车位占用**：寻路开始就在目的房间`ReserveSlot`，没有空闲车位就拒绝；到达时`ArriveAtReservedSlot`转停靠。出库由`PlanAndFollow`(Controller)或Core规划用`PlanVehicleRouteFromSlot`，规划成功才`ReleaseSlot`。玩家上车`ReleaseSlot+ClearReservation+SetCurrentRoom(nullptr)`并取消脚本导航/任务；玩家下车`ParkPlayerVehicle`：按`Player::GetCurrentRoom()`取房间，把车位姿换建筑局部坐标后`Room::FindSlotContaining`，且车位`Accepts(车的类别)`就`BindSlot`。被占车位上原本被在途车预定的，`RerouteOrVanishVehicle`：同房间另找空车位重新导航(有Actor→Controller重规划；Core推算→重新`BeginDrive`)，找不到就`SetVanished`(销毁Actor；刚生成未到`minVehicleLifetime`的先隐藏、到点再销毁，避免Chaos物理代理未建好就销毁崩溃)，视为到达、补发结果。
- **预设车位导航与存档**：`NavigateVehicleToSlot(name, room, slot)`用于市民开车通勤；成功/失败都经`OnVehicleNavigationFinished(vehicle, room, bArrived)`，`AForeverFrameworkActor`把它接到市民域。`SyncDrivesToCore`(存档前)：先处理完所有`pendingNavigations`并落完结果(不限预算)，再给每辆非线路车写`Vehicle::SetWasSpawned(element!=nullptr)`和`DriveSnapshot`——Core在行驶的记录目的地/速度/`GetRemainingDrive`；有Actor且正在被Controller导航的记录目的地、速度和剩余路径(没有剩余路径就是空路径，读档后从预订车位重新规划)；玩家在开的跳过。`ClearDriveSnapshots`存档后清掉。`GenerateVehicles`读档恢复：有`HasDriveSnapshot`且路径≥2→`BeginDrive`并恢复`navTargets`/`randomTargets`(路径为空但有预订房间→`NavigateVehicleToSlot`重新规划)；`WasSpawned`的车进`pendingRestoreVehicleSpawns`。`TeleportVehicleToSlot(vehicle,room,slot)`：销毁替身/Actor/司机、结束行驶和导航，`ReserveSlot`+`ArriveAtReservedSlot`后按车位写位姿(被别的车占了就`SetVanished`)。

### 玩家导航线

- **以Core的`Player::GetNavigationTarget()`为准**(地址+generation)：脚本`visualize_navigation`、M地图点/清除、手机导航app、T键测试都只改它。`SyncNavigationTarget()`在`TickComponent`开头(和各入口改完之后立刻)比对generation：变了就`StartGuideToAddress`，地址空`ClearGuide`；地址找不到对象打警告并清Core目标。世界还没生成完(`IsInitialGenerationDone`为假)不比。到达时`FinishGuide`连Core目标一起清。目标随存档，读档后生成完重新规划。
- `StartGuideToAddress`：依次试`LocateRoom`→`LocateGreen`(圆序号省略/越界=随机圆，终点圆内随机一点)→`LocateBuilding`→`LocateZone`；建筑/园区用`GetOutsideNodes()`/`Zone::GetPedestrianAccessNodes()`作出入口候选，第一次`RefreshGuide`时逐个规划取最短的`guide.entrance`，以后换乘载具重规划也一直用它。步行到出入口`guideArriveDistance`以内算到达；开车画到出入口最近的车道(`bEndsAtOutside`，车到线尾不算到达，下车后`OnPossess`刷新成步行线)。
- `RefreshGuide`：没有`map`/Pawn就隐藏。建筑/园区目标：步行`PlanPedestrianRouteFromNode`从当前房间节点/脚底位置到出入口；驾驶`PlanVehicleRouteToPoint`从车当前位置到出入口最近车道点(非乘客模式)，只重画线不规划。房间目标：步行`Map::PlanPedestrianRoute`(房间的目的地)；驾驶先试目标房间名下能停这辆车的车位节点(优先最近的空车位，否则最近可停车位，`PlanVehicleRouteToNode`)，失败再`PlanVehicleRoute`到房间；还不行就从建筑`GetOutsideNodes()`取离车最近且`PlanVehicleRouteToPoint`可达的，线终止在外部车道(`bEndsAtOutside`)。绿化区：步行`PlanPedestrianRouteToGreen`到终点；驾驶`PlanVehicleRouteToPoint`到圆心最近车道点并标`bEndsAtOutside`。乘客模式/其他Pawn只清线。`UpdateGuide`每次把玩家投影到折线，裁掉已走前缀；偏离超过`guideReplanDistance`(2=20米)重新规划；房间目标`!bEndsAtOutside && Player::GetCurrentRoom()==target`到达；出入口按水平距离`guideArriveDistance`；绿化终点按和终点的水平距离。`FinishGuide`清线和目标；`GetGuidePath/GetGuideRevision`给M地图。
- `TrackTestNavigationLine(source, interval=0.1)`跟踪显示一条路线(同一时刻只显示最后一条)：每interval调source取路径重画，source返回false就清线并停；没有计时器不会自己消失。`ClearTestNavigationLine`清线。`guideRefreshInterval`默认0.5。
- **绿化区目标**：`StartGuideToGreen(green, circleIndex, endX, endY)`把`guide.green/greenCircle/greenEndX/greenEndY`填上(`target`为空)，`HasGuide`两者任一非空即真。步行`PlanPedestrianRouteToGreen`(图上到圆心，末尾追加圆内终点)；驾驶`PlanVehicleRouteToPoint`到圆心最近车道点并标`bEndsAtOutside`；到达按玩家和终点的水平距离(`guideArriveDistance`)，不依赖房间。

### 调试可视化与静态设施

- `bShowRouteDebug`(默认false)为true时`BuildRouteDebugMesh(Traffic*)`遍历`route->GetLines()`的`runs→pieces`，按`TrackPath`采样(`ROUTE_DEBUG_SAMPLE_STEP`=0.25地图单位，每个Connection至少16段，`TSet<const TrackPath*>`去重)，连成双面ribbon(半宽8)，中点画箭头，站点的inlet/outlet/stop画小方块；按地图上实际出现的`stationType`分组，每种一个`UProceduralMeshComponent`+MID，颜色按类型名`FCrc::StrCrc32`取色相，不认识具体类型。`bShowRouteDebug=false`时清空已有section；上次画过这次没有的类型也清掉。
- `BuildTracks(Traffic*)`：开头清空`trackMeshInstances`里每个ISM的实例。对`route->ShouldInstantiate()`的线路遍历`route->GetTrackPaths()`(站内+站间，去重)，每段用自己的`mesh`/`meshUnit`(空mesh/meshUnit<=0不铺)，每种mesh一个`RF_Transient` ISM(`GetOrCreateTrackISM`)。每个Connection按和路网`BuildRoadInstances`同样的块数`n`夹在`[0.75,1.5]*unit`、按实际`tileLength`拉伸；`meshOffset`不为0时每个分块点沿水平切线右手侧挪，再重算长度/朝向；弯道补缝：每块两端各沿自身轴向外伸`半宽×tan(chord与曲线端点切线夹角)`，夹角最多0.6弧度、伸出不超过块长一半，半宽取mesh包围盒Y；内侧重叠每块头抬尾压`TRACK_TILE_TILT`(0.01cm)。块放中点、朝向取3D起点→终点(含坡度)。`GetOrCreateTrackISM`按mesh路径缓存一个ISM，`LoadStaticMesh`，关闭GenerateOverlapEvents并把ISM挂在owner上。
- `BuildPiers(Map*, Traffic*)`：画`Route::GetPiers()`选好的桥墩；空mesh=`/Game/Asset/Core/Roadnet/Pier/Cylinder`。和轨道、站牌共用`trackMeshInstances`，所以必须在`BuildTracks`(清实例)之后调。墩底=`PierPlacer::BaseZ(map, pier)`(`Core/map/pier.h`，取墩一周8个点和中心里最低的地形，再往下埋1米)，墩顶=`pier.topZ`，高度=(topZ-base)×1000；按mesh`GetBounds()`适配(水平直径=2×radius，竖直撑满墩高，包围盒中心对齐墩中心)，太矮/退化跳过。
- `BuildStationSigns(Map*, Traffic*)`：贴路站点(`GetAttachedRoad()`非空、有stop、`signAssetPath`非空)按`signAssetPath`/`signAnimPath`加载`UModAssetSubsystem::Load`，位置/朝向用`Map::GetSidewalkEdge(road, stop.x,stop.y,stop.dirX,stop.dirY, ...)`取行驶方向右侧人行道边缘，乘1000；静态网格进`GetOrCreateTrackISM`的ISM，骨骼网格/Actor交给`UForeverPropFrameworkComponent::AddProp`按相机距离生成。同样必须在`BuildTracks`之后调。
- `ToggleRouteWatch(name)`(show_route Change)：按名字在`Traffic::FindVehicleByName`或`Populace::FindCitizenByName`找对象，建一个`FRouteWatch`(ProceduralMesh+独立颜色MID，载具橙色、市民绿色)，再点一次销毁。`UpdateRouteWatches`每0.2秒刷新：载具路径来自`GetVehicleRoutePath`(跳时间腿/Actor的Controller剩余路径/Core推算)，市民来自`Populace::GetRoutePath`；没路径就清section。和玩家导航线(`testNavMesh`)是两套，互不覆盖。

### 有序通行的基础设施

- `RegisterDriver/GetDrivers`：`AVehicleCommandController::Setup`时把控制器登记进本组件(弱引用)，每帧清失效项；所有控制器驱动的车都在表里，跟车判断遍历它。
- `WarmVehicleClasses()`：先`UStreamFadeMaterials::WarmUp()`加载渐变模板；对`carEntries`每种未预热蓝图`LoadClassOf`并保存到`warmedVehicleClasses`防GC，然后在车位上方5000米临时生成一辆、`AParkedVehicleProxy::CaptureLook`记下外观快照进`proxyLooks`、按需`PrecacheOn`渐变材质、同帧销毁。没调`Init`，`vehicle`指针为空。`AForeverFrameworkActor`在加载界面"预热车辆"阶段和`game_start`之后各调一次(第二次只处理新登记的蓝图)。
- `GetJunctionTraffic()`：第一次用到时按`mapRef`的路口`BuildFromMap`建`JunctionTraffic`(读档/新开局都走这条，不依赖`Traffic::Init`)；`GenerateVehicles`换地图时重置。没有Map返回nullptr。
- `GetTrafficClock()`：`TickComponent`最开头(`CORE_GUARD_BEGIN`之后、所有早返回之前)累加`min(DeltaTime,0.25)`；暂停时`DeltaTime=0`。路口请求的0.1秒间隔、1秒租约和跟车障碍扫描都按它计，不随游戏时间加速。`ACitizenController::GateCrosswalk`也用它。

### 跳时间

- `BeginTimeSkip()`把脚本/通勤/任务导航中的车(有`navTargets`、无`Route`)交回Core：遍历`carEntries`，玩家操控的跳过；有Actor的`HandBackDriveToCore`，`core->IsDriving()`的取目的地和`GetRemainingDrive`，`EndDrive`、`SetCurrentRoom(nullptr)`，再`RegisterSkipDrive(剩余路径)`。腿上的车不进流式生成。
- `RegisterSkipDrive`按`路径长/(GetDefault<AVehicleCommandController>()->maxSpeed×10)×60×timeFlowRatio`算总秒数，`remainingSeconds=total-GetSkipCreditSeconds()`。`DecrementSkipLegs(step)`扣所有腿；`CompleteSkipLegs`依次处理到时的腿：记录多出来的秒数给下一条，`ArriveAtReservedSlot`(没预订就`SetCurrentRoom(目的地)`)，按`GetParkedPose`把车摆到车位并清`bKeepRotation`，移除`navTargets`并入队到达结果；随后当场最多32轮处理由此发起的下一段导航/到达，把多出来的时间延续下去。
- 跳时间期间`StartVehicleNavigation`有Actor时先写回位姿并拆掉Actor，走Core规划+`RegisterSkipDrive`，不再`BeginDrive`；无Actor也走`RegisterSkipDrive`。
- `EndTimeSkip()`关`bTimeSkipping`，对没走完的腿按`1 - remaining/total`在折线上插值出当前位置，连同剩余点`core->BeginDrive`续跑(速度仍是Controller默认maxSpeed×10)；如果剩余不足2点或没在行驶，就`ArriveAtReservedSlot`/`SetCurrentRoom`并入队到达结果。`AForeverFrameworkActor`在跳时间结束后调`ResyncLineVehiclesAfterTimeSkip`：`bRouteVehicle`、没脱离时刻表、没`bNoPhysics`、不是玩家操控的物理线路车全部`HandoffToKinematic(state, false)`(以时刻表为准，不对齐实车进度)，回到范围内再按时刻表重新切物理。
- `ProcessNavResults`触发的`OnVehicleNavigationFinished`+`vehicle_arrive`；`TeleportVehicleToSlot`是兜底瞬移(见车位)，会同时清掉该车的`pendingNavigations`、`skipDrives`(跳时间虚拟时钟腿)、`pendingNavResults`和`navTargets`，瞬移后不会再有旧腿/旧到达结果把它摆回旧目的地。

### 脱困

- 对`carEntries`里已生成、非玩家操控、`IsDrivenByController(element)`(控制器有指令)的车：在`stuckTimeoutSeconds`(默认60，**现实时间**，`FPlatformTime::Seconds`，暂停/DeltaTime<=0不计)内离`stuckAnchor`没有超过`stuckMoveThreshold`(100UE单位)就判定卡住。若`FindActiveDriver(element)->IsTrafficStopping()`(被前车/路口/红灯挡着要停)时限放宽到`stuckTimeoutSeconds×max(1,trafficWaitStuckFactor)`(默认5倍=300秒)；`stuckSinceReal`在重新锚定或交还时重置。
- 到时的处理：`CanHandBackDrive(entry)`为真→`entry.bRecycling=true`，先渐隐(玩家靠近不会把它淡回来，除非玩家亲自操控)，淡完`HandBackDriveToCore`销毁Actor、把剩余路径交回Core推算，并设`respawnBlockedUntil=now+30`(游戏秒)不在原地重新生成；交不回去的条目只重新开始计时，每个周期重试，不销毁。
- `carEntries`以外的物理线路车在`lineVehicleStates`里单独计时：同样要求`bRouteVehicle`、未脱离时刻表、`IsPhysicsDriven()`、非玩家操控且有控制器指令，用各自的`stuckAnchor`/`stuckSinceReal`。正常停站或`QueryLoopProgress`取不到进度时清零不计；`IsTrafficStopping()`时也放宽到`trafficWaitStuckFactor`倍。到时调用`TeleportLineVehicleToNextStop`把这一腿推进到下一站并收回运动学表示；传送失败(如刚好停站)再等一个周期。日志`脱困：线路车 ...`。

### Tick 与依赖关系

- 组件Tick在`TG_PostPhysics`：默认`TG_DuringPhysics`会和Chaos载具异步模拟并行，而这里会销毁/生成载具Actor，物理线程可能正在读悬挂约束；放到物理之后tick避开。`traffic`测试套件(`Source/Test`)带玩家反复传到行驶中的车旁边来复现这类生成/销毁竞争。
- 依赖：`ForeverFrameworkActor`(`GetOwner()`取Story/Populace/Player等)、`ForeverStoryFrameworkComponent`(`BroadcastToVehicle`)、`ForeverPopulaceFrameworkComponent`(上车时取消任务/跳时间时更新乘客行程)、`ForeverPropFrameworkComponent`(骨骼/蓝图站牌按距离生成)、`Source/Core`的`traffic/traffic.h`/`vehicle.h`/`route.h`/`station.h`、`map/map.h`/`building.h`/`room.h`、`Element/VehicleElement.h`、`Controller/VehicleCommandController.h`、`Element/CitizenElement.h`、`Element/ParkedVehicleProxy.h`。
- 被依赖：`AForeverFrameworkActor::BeginPlay`在`EnsureTrafficGenerated()`→`EnsureStoryGenerated()`之后依次调用`GenerateVehicles`/`BuildRouteDebugMesh`/`BuildTracks`/`BuildPiers`/`BuildStationSigns`(必须在`EnsureStoryGenerated()`之后：车辆脚本的`game_start`要先广播完，生成`AVehicleElement`时建触发盒烘焙的选项快照才不空)；`AForeverFrameworkActor`还调用`StartVehicleLineRun`/`StopVehicleLineRun`/`ResyncLineVehiclesAfterTimeSkip`/`WarmVehicleClasses`；`UForeverStoryFrameworkComponent`调用`ApplyEnterVehicle`/`ApplyBoardVehicle`/`ApplyLeaveVehicle`；`AVehicleElement::ExitVehicle`调用`ExitVehicle`；`AForeverFrameworkActor`的`visualize_navigation`和`AForeverPlayerController`(`TestNavigate`/`OnPossess`)调用`StartGuide`/`RefreshGuide`；`ABusController`调用`FireStopEvent`；`ACitizenController`读`GetTrafficClock`/`GetJunctionTraffic`。
