# traffic.h / traffic.cpp

## 职责

`Traffic`是交通域的聚合入口：按name持有全部当前存在的`Vehicle*`/`Station*`/`Route*`
（三张`unordered_map<string, ...>`），负责开局生成站点、线路、停放车辆和线路车辆，每帧驱动
线路车辆，并消费交通域的`Change`。

和`Source/Forever/Framework/ForeverTrafficFrameworkComponent`（UE层交通域组件，上下车的
Possess切换逻辑在那边）不是一回事——`Traffic`不知道UE Actor/Controller的存在，两者没有互相
持有关系。`Traffic`直接挂在`AForeverFrameworkActor`身上（`Traffic* traffic`成员），和
`Map`/`Populace`/`Story`的生命周期管理方式相同。

## 关键设计

### Init(Map*)的六步（顺序是硬约束）

必须在所有建筑落地之后调用——建筑的`Layout()`/导航图合并已经跑完，这里只读建筑缓存好的数据。
同时必须早于UE侧"生成地形模型"（instantiate线路的铺轨要烘焙进地形，见`route.md`）。

1. `InitStations`：遍历map所有building，对`BuildingMod::stationMod`非空的创建对应`Station`
   （调一次`StationMod::Layout()`）。
2. `InitRoadsideStations`：对每个已注册的`StationMod`类型调`StationFactory::AssignRoads`
   （静态方法，不需要实例）探测要贴哪些路/哪一侧，每条请求创建一个不挂建筑的`Station`，
   坐标取`Map::GetLaneSegmentAt`的真实车道坐标（目前只有公交站用）。站名取请求的`name`(非空)，否则`"Station"+stationCounter`。
   编辑器"路网路线"画了手动公交站(`Map::GetTransit().roadLines`)时：数据里 `stop.station==某mod` 且该mod登记了`RegisterManualAssign`，就改调它的`AssignManualRoads`(跳过自动`AssignRoads`)；指向没登记手动函数的id的站告警忽略；站名重复丢弃后到的并告警(不再`insert_or_assign`覆盖泄漏)。见`station_mod.md`。
3. `InitRoutes`：对每个已注册且启用的`RouteMod`类型创建`Route`，收集`stationType`匹配的
   **什么都没排出来的线路不留**：`Build`之后既没有线也没有轨道的`Route`直接丢掉(打一条Log)。不看是哪个mod——占位mod、找不到站点的mod、排线失败的mod都一样，线路表里不会有空壳。贴路站点同理：`InitRoadsideStations`对每个已启用的站点mod都问一遍"想贴哪些路"，答"不贴"的自然一个站都没有。Core不按名字跳过任何mod。
   `Station`(端口快照)交给`Route::Build()`；线路上的extern点由`Route`自己持有，不再创建额外的`Station`。
4. `InitStockedVehicles`：机场的飞机、港口的船这类没有"主人"的载具，由建筑mod把车位声明成stocked
   (`ParkingSlotSpec::stocked` -> `ParkingSlot::stocked`)，开局每个这样的车位停一辆（不挂资产）：从车位自己的`categories`随机选一个种类，再用
   `VehicleFactory::GetIdsByCategory(种类)`随机选车型，`BindSlot`停进车位。Core不写死任何具体种类。**只在新开局的`Init`里跑一次**，
   读档(`TrafficSaveCodec::Load`)不再调`Init`，所以不会补车：玩家开走的船读档后还是1艘、在存档时的位置。**普通停车位的车不在`Init`里生成**，由
   脚本的`grant_vehicle`按人分配（见下"载具分配"）。
5. `AttachRailVehicles`：按车名排序遍历停着且未绑定线路的车，对每条已建好的`Route`调`TryAttachRailVehicle`，车型匹配、车位在本线路某站的建筑里且贴着本线路轨道的车吸附成有轨载具，之后由该线路的轨道网络推进(见`rail.md`)。必须在`InitStockedVehicles`之后，因为吸附的对象是这一步刚摆进车位的车。
6. `InitTransitVehicles`：按线路名排序后对每条`Route`（车辆编号`Transit<N>`因此与哈希顺序无关）的每条line按`GetLineVehicleCount(lineIdx)`(mod为每条线路单独指定，缺省1辆)创建车辆、
   `SetRouteBinding`、`AddVehicleToLine`。

### 载具分配：`GrantVehicle`（grant_vehicle change，2026-12-13）

Core不再写死"谁有车、几辆、什么种类"(原来的`AssignVehicles`：成年人20%一辆car、组织1-5辆truck，已删)，改由脚本发`grant_vehicle`
(`Dependence/story/change.md`"grant_vehicle")，一次一辆。现在都在game_start里发：开局广播一次，之后新建的市民/组织脚本由运行时补发收到game_start
(`Core/story/script.md`)，所以迁入/出生的市民也会分到车；读档不重发(载具和所有者随存档恢复)。
- `GrantVehicle(category, citizen, organization)`(两个主人二选一)：候选建筑=市民家所在的建筑(`citizen->GetBuilding()`)，或组织所有`Component`的
  房间所在的建筑(按遇到的顺序去重)；这些建筑里**任何带停车位的房间**(和是不是`room_parking`无关)都算，随机挑一个空闲且`Accepts(category)`的车位，
  没有就返回`nullptr`。成功：`VehicleFactory::GetIdsByCategory(category)`随机车型，`CreateVehicle`+`BindSlot`，建`VehicleAsset`挂到主人资产列表。
- `ApplyGrantVehicle(change, context)`：主人取`context.self`这个脚本的主人(`ScriptOwnerKind::Citizen`/`Organization`)，别的抛`DataException`；
  `ApplyChange`走它，UE层也直接调它(要拿到新车登记流式生成)。
- 现在的脚本：成年市民50%概率一辆`car`(脚本按`$$self.age >= 18 && $$system.random % 2 == 0`判断；车位停满为止)，汉堡厂和仓储公司各3~6辆`truck`(超市以前也会分到truck，现在不分)。
- 车位的类别标记（`ParkingSlot::categories`）起检查作用：找不到接受这个种类的空闲车位就当没有空位。
- `VehicleAsset`归`Traffic`（`vehicleAssets`），销毁车时同步删除并从所有者列表摘除，见`player/asset.md`。
- **离城/被移除者的车直接删除**：`QueueVehicleRemovalForOwner(citizen)`按`VehicleAsset::GetOwnerCitizen()`登记待删车名(不折价、不转给政府/继承人)，等 UE 交通组件拆掉持有原始`Vehicle*`的`AVehicleElement`/停车替身/Controller并清掉导航状态后，`FlushPendingVehicleRemovals()`调`DestroyVehicle`真正删除(取消任务/通勤、线路、车位和资产)。待删名单是运行时临时的，不存档；Core-only 调用方可以直接flush。

### 停车位坐标

车位已经是建筑局部坐标(中心+车头朝向，见`map/room.md`"停车位")，`BindSlot`把相对房间中心的偏移和车头朝向
(= 车位开口朝向的反向)写进车的`parking*`字段，UE层`GetParkedPose`再换成世界位姿。

### vehicles表

- `CreateVehicle(modId, name)`用`Registry::Get().GetVehicleFactory()`创建`Vehicle`，
  `Vehicle::IsValid()`为false（`modId`未注册/未在`config.json`的`"vehicle_mods"`启用）就整个
  丢弃、返回`nullptr`，不往表里塞半成品；`name`已存在会先`delete`旧的再覆盖。
  `DestroyVehicle(name)`/`FindVehicleByName`/`GetVehicles()`同理按name索引。
- 析构`delete`全部routes/stations/vehicles。

### Tick

`Tick(currentTime)`按`Time::DifferenceInSeconds`累加`elapsedSeconds`(`double`：它一直累加，`float`到约194游戏天后每帧的增量就加不进去了)
（单调递增，不存在需要补偿的跨天问题；`lastTickTime`不存档，读档后第一帧只记时间），再对每条
`Route`调`Update(elapsedSeconds)`驱动线路车辆。

### 停站事件

`ConsumeStopEvents()`汇总各线路的停靠/离站事件（见`route.md`），`AForeverFrameworkActor::Tick`
在`Tick`之后取走并转发给对应载具的script（`enter_stop`/`leave_stop`）；
`SilenceInitialStopEvents()`让读档后的第一次`Update`不补发。

### ApplyChange

认识`add_option`/`remove_option`（按name找`Vehicle`，调`AddOption`/`RemoveOption`）；返回
"是否认识该类型"，找不到目标静默忽略。`EnterVehicleChange`/`ChangeControlChange`是UE-only效果，
不在这里处理，由`AForeverFrameworkActor::ApplyChange`转发给UE层。七个域都不认识时由
`AForeverFrameworkActor::ApplyChange`统一打"未实现"警告，见`Forever/Framework/ForeverFrameworkActor.md`。

## 路口通行管理

`JunctionTraffic`（`junction.h/.cpp`，见 `junction.md`）和 `Traffic` 没有持有关系：它只依赖 `Map` 的路口与导航图，由 UE 层 `UForeverTrafficFrameworkComponent::GetJunctionTraffic()` 按需建，所以读档（不重跑 `Traffic::Init`）也能用。

## 依赖关系

- 依赖：`traffic/vehicle.h`/`station.h`/`route.h`、`Dependence/traffic/*_factory.h`、
  `common/registry.h`、`common/class.h`（`Time`/`Change`）、`Dependence/common/handle.h`
  （`RequestHandle`）、`map/map.h`。
- 被谁依赖：`common/implement.h`（`RequestImplement`）、
  `Forever/Framework/ForeverFrameworkActor.h/.cpp`（持有+`Tick`驱动+`ApplyChange`转发）、
  `Forever/Framework/ForeverTrafficFrameworkComponent.cpp`（`GenerateVehicles`读线路/站点/车辆生成Actor，并铺轨、放桥墩和站牌；不负责创建/销毁Core的`Vehicle`）。
- 存档`TrafficSaveCodec`依赖：`traffic/*`、`common/save.h`。
- `TrafficSaveCodec`被谁依赖：`common/save.cpp`、`Forever/Framework/ForeverFrameworkActor.cpp`（`EnsureTrafficGenerated`）、`Forever/Mod/ForeverSaveSubsystem.cpp`（`Forever.SaveRoundTrip`）。

## 通勤行程（开车上下班）
`BeginCommute(citizen, finalDest)`：市民当前所在建筑里停着自己的车(`VehicleAsset`、Parked、非线路)、目的地建筑有接受该车类别且有navigationNode的空闲车位、两栋建筑不同，则预订目的车位并登记`CommuteTrip{citizen, vehicle, finalDest, parkOrigin, parkDest, destSlot, phase}`(phase=WalkToCar/Driving)，返回行程；否则返回nullptr(走路)。`FindTrip/FindTripByVehicle/EndTrip/CancelTrip`管理行程，`CancelTrip`在WalkToCar阶段释放预订。行程状态机在UE层(`ForeverPopulaceFrameworkComponent`)，行程记录随traffic段存档(见traffic.md)，读档由`ResolveVehicleAssets`还原。

## 通勤统计报告
`Traffic::CommuteReport(populace)`返回若干行文本，UE层写日志：成年人数、有车人数、每种职位(无业记`(none)`)的人数和其中有车人数、开车寻路累计(started)/到达/失败/进行中，以及各种走路原因计数。开局分配车之后和读档恢复后各打一次；每次开车通勤出发(`Commute drive pathfinding`)和到达/失败也各打一行累计。

## 组织任务（assign_task，2026-11-16）

**单程**：一个任务只负责从员工当前所在建筑到目的房间这一段，往返由组织脚本收到`task_complete`后再派任务(2026-11-19改)。
`Traffic::TaskTrip`(list存放，指针稳定)：任务标签/员工/车/出发停车房`parkOrigin`/目的停车房+车位/目的房间/出发房间`originRoom`/阶段
`WalkToVehicle→Driving→WalkOut`(开车)或直接`WalkOut`(走路)。
`BeginTask(组织,task,目的房间,categories,员工名,可用性谓词,&failReason)`：员工指定了名字则不要求在工位(没指定=必须在工位房间)，都要没在走、无通勤/任务；
`categories`按顺序试，第一个可行的赢：空串=走路(目的房间≠当前房间)；非空=开组织的这类载具——停着、无路线/预订/其他任务、停车房与员工**当前所在建筑**同栋，
且目的建筑里有接受该类别的空闲车位(`PickFreeSlot`)，目的车位出发时预订。员工已在目的建筑里则不开车(`already_there`)。
都不行就不建行程、不占车，`failReason`=`no_worker`/`no_vehicle`/`no_slot`/`already_there`。**没有原车位预留**：车开走后原车位空出来，返程由脚本再派任务另找车。
到达(走进目的房间)`EndTask`；`CancelTask`在非WalkOut阶段清车的预订；车被销毁`DestroyVehicle`会连带取消行程(任务行程和通勤行程都取消，让出它占着/预订的车位，挂在线路上的车还会从线路上拿掉`Route::RemoveVehicle`，见`DetachVehicle`)；员工死亡/离城时`worker=nullptr`，车仍开到站。
任务期间员工脚本变量`task`被置位。存档：traffic段末尾任务行程块(task/员工下标/车名/parkOrigin/parkDest/destSlot/destRoom/originRoom/phase)，`ResolveVehicleAssets`还原。

## 存档(TrafficSaveCodec)

交通域的存档读写，类名 `TrafficSaveCodec`，写成二进制段 `world.traffic`。内容：
- 站点；
- 线路；
- 车辆；
- 公交计时 `elapsedSeconds`(`double`，写成 F64)；
- 车辆和站点的命名计数器。

存档系统总说明见 `Source/Core/common/save.md`。

### 内容

- **站点**（按名字排序），分两类：
  - 建筑站点（`Traffic::InitStations`），记所在 Building 的名字；
  - 贴路站点（`InitRoadsideStations`），记所挂道路在 `map->GetRoads()` 里的下标。

  每个站点都记 mod 注册 id、mod 状态，以及世界坐标的 `inlets`/`outlets`/`stops` 和站内 `connections`（含每段 `TrackSegment` 的几何和 `mesh`/`meshUnit`）。
- **线路**（按名字排序），每条记：
  - mod 注册 id 和 mod 状态；
  - 站点表（`stopStations` 的站名，`RouteEndpoint::station` 下标指向它）；
  - `externs`（名字、位置、朝向）；
  - `links`（两个端点、`withinStation`、**最终几何**的 `TrackSegment` 列表）；
  - `lines`（每条线路的 `{name,stopIndex}` 条目）；
  - 每条线路上的车：车名，顺序决定发车相位。
- **车辆**（按名字排序），每辆记：mod 注册 id、mod 状态、交互选项、停车位（房间 + 局部坐标 + 朝向 + `parkState` + `parkingSlotIndex`；读档后对`Parked`的车`BindSlot`、`Vanished`的车`SetVanished`重建占用）、线路绑定、位姿(x/y/z/yaw)、`wasSpawned`、预订车位(房间+下标；读档用`ReserveSlot`重建)、行驶快照(目的房间、速度、路径点；读档后由UE层`GenerateVehicles`恢复成`BeginDrive`)。读档失败时先让所有已建的车`ReleaseSlot`+`ClearReservation`(`~Vehicle`不放车位)，再由`unique_ptr`析构整个Traffic，见`Core/common/save.md`"读档失败的回收"。
- **载具资产**（分配给市民/组织的车，`VehicleAsset`），追加在车辆之后：车名 + 所有者种类(0市民/1组织) + 所有者在人口/社会里的下标。读档时人口/社会段比交通晚恢复，所以`Load`只把它们记进`Traffic::pendingVehicleAssets`，人口/社会恢复后由`Traffic::ResolveVehicleAssets`按下标建`VehicleAsset`并挂回所有者列表（下标越界的丢弃）。`Save`因此多收`Populace*`/`Society*`参数（可空）。旧存档没有这一段（`AtEnd`）则不恢复载具资产。不动产资产不存（由`owner`/`stated`推导）。

### 关键设计

- **桥墩**：`Route::piers`(选位结果)在每条 route 的 lines 之后、车辆名单之前写 `count × (x,y,topZ,radius,mesh)`；读档不重跑 `PlacePiers`。
- **线路不重新排，也不存寻路图/运动学**。`Route::Build` 按传入站点顺序给站点编号再交给 mod 的 `LayoutRoute`，站点顺序来自 `unordered_map` 的遍历顺序，读档后会变，所以不能重跑 `Build`。改为直接存 mod 的输出（站点表、externs、links、lines），读档把它们填回 `route->mod`，然后调 `Route::Assemble()` 重建寻路图和每条线路的运动学。这样不需要存逐边/逐腿数据，地图按存档原样恢复，规划结果一致。
- **读档填回 mod 输出走虚函数**：externs/links/lines 经 `RouteMod::AddExtern/AddLink/AddLine` 交给 mod 自己拷进它的 vector(跨 DLL 堆，见 `Dependence/common/mod.md`"跨DLL的内存")。
- **instantiate 线路的 links 几何要存最终值**：地形已经按它抬升/挖洞，读档不能重新采样。公交的 links 为空。
- **站点用原来的构造函数重建**：`Station` 构造函数照新开局创建 mod、调 `SetProperty`，建筑站点还会调一次 `Layout` 做坐标换算；随后用存档里的 `display`、端口和连线覆盖，并按存档的 mod 状态调 `LoadState`，不重跑 `InitStations`/`InitRoadsideStations` 的自动选站。
- **公交位置**由 `elapsedSeconds` 推算，读档时恢复它，但不恢复 `lastTickTime`（`hasLastTickTime=false`）：读档后游戏时钟可能和存档时不一致，用旧值会算出负的时间差。
- **交互选项**只在存档带脚本状态段时恢复（这时读档跳过 game_start 广播），否则 game_start 会再加一遍。
- **有轨(2026-12-21，追加在任务行程之后)**：每条线路(按名字)先记线路车相位修正量(排队晚点，只存非0的：车名+秒数)，再记线路车上一帧的实际速度(`lineSpeed`，包括0：车名+地图单位/游戏秒，供读档后接着原来的速度/停稳状态)，然后每辆有轨载具(按车名)：线路名、车身链(路径下标+方向)、车头弧长、速度、偏好、阻塞计时、车位房间+下标、吸附时的车身、车位所在站名。读档在 `Route::Assemble` 之后，路径下标越界的跳过，`Route::AddRailVehicle` 登记并摆好位置。上一帧挡车名单不存档。见 `rail.md`。
- **不做版本迁移**：游戏尚未发布，旧存档（旧的节点/leg 格式）会读不了。

### 停站事件

读档创建线路后调用 `route->SilenceInitialStopEvents()`：读档后第一次 `Route::Update` 只记录各车停靠状态、不发 `enter_stop`（车辆 script 的变量/选项已随存档恢复，再发会重复加选项）。`on_route` 在恢复线路绑定时同步置 1。

### 载具行驶状态与通勤行程(追加在原有字段之后，AtEnd容错，不升版本)
每辆车追加：`wasSpawned`、预订车位(房间+下标)、行驶快照(目的房间、速度、路径点)；载具资产记录之后追加行程记录(市民下标、车名、finalDest、parkOrigin、parkDest、destSlot、phase)。市民下标读档时等人口恢复后由`ResolveVehicleAssets`解析。

### 组织任务行程块（2026-11-16）

追加在通勤行程块之后：`U32 数量`，每条：`Str task`、`I32 员工下标(-1=已不在)`、`Str 车名(走路任务为空)`、`Room 出发停车房parkOrigin`、`Room 目的停车房`、
`I32 目的车位`、`Room 目的房间`、`Room 出发房间originRoom`、`U8 阶段`(单程，2026-11-19改，没有原车位)。读档后等`ResolveVehicleAssets`(员工下标要等人口恢复)再还原。
