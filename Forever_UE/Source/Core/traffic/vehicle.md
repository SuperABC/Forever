# vehicle.h / vehicle.cpp

## 职责

`Vehicle`：一辆车的实体，独占持有一个`VehicleMod*`（`Dependence/traffic/vehicle_mod.h`
定义，具体车型在`Basic/traffic`）——完全照抄`Job`持有`JobMod`的模式
（见`society/job.h/.md`），构造函数传入`VehicleFactory*`+id，内部调
`factory->CreateVehicle(id)`拿到`VehicleMod*`，析构时`factory->DestroyVehicle(mod)`。
**`Vehicle`由`Traffic`持有所有权**（`unordered_map<string, Vehicle*>`，按name索引，见
`traffic.md`）。

主要字段：

- `name`：`Traffic`按这个索引，也是UE侧`Traffic::DestroyVehicle(name)`的key。
- `GetDisplayName()`(2026-12-13)：给玩家看的名字，取`VehicleMod::GetDisplay()`(写法同`Asset::GetDisplayName`)，mod没重写或没有mod时退回`name`。对话历史里option_dialog分组的标题用，见`Core/story/dialog_history.md`。
- `mod`：转发`GetType()`/`GetCategory()`/`IsDrivable()`/`IsBoardable()`/`GetCapacity()`/
  `GetSize()`/`GetBlueprintPath()`/`GetTransitMeshPath()`/网格变换/下车偏移等只读属性
  （`mod`为空时返回空/默认值，见下"创建失败"）。种类`GetCategory()`在构造时向工厂按modId查一次
  （注册的静态`GetCategory()`）。Core不认识任何具体的种类名，mod没声明种类就是空串——这样的车不匹配任何车位、不会被按种类的逻辑挑中；`VehicleFactory::RegisterVehicle`注册时会打一条警告，ModTest把它判为失败。
- `x`/`y`/`z`/`yaw`/`pitch`：当前世界位姿，由UE侧`AVehicleElement::Tick`或`Route::Update`
  通过`SetTransform`/`SetPitch`写回；`pitch`只有沿坡道/隧道行驶的线路载具才非零，纯运行时不存档。
- `script`/`options`：自己的`Script`（按`mod->scriptModName`创建、按`mod->milestoneNames`加载
  milestone）和交互选项列表（照抄`Citizen`），驱动"靠近弹出上车选项"。
- `room`+`parkingSlotIndex`+`parkState`+停车位局部偏移/旋转：车停在哪个房间的哪个车位，见下"车位"。
- `route`/`routeLine`：线路公交由`Traffic::InitTransitVehicles`调`SetRouteBinding`设置，
  普通小汽车恒为`nullptr`；UE层据此把它当线路车生成(常驻、远处按时刻表走)。

**不存`driver`字段**："谁在开这辆车"这份信息由UE侧`AVehicleElement::previousPawn`自己保留（上车前被占有的pawn，
下车时要恢复谁），不需要`Vehicle`重复记一份。**`Vehicle`也不存`owner`**：车归谁由`VehicleAsset`（`Traffic`持有，
记所有者市民/组织）和所有者的资产列表表达，见`player/asset.md`。

## 外观资源路径：`GetBlueprintPath()`转发`mod->blueprintPath`

车辆的可见外观（骨骼网格、四个轮子的骨骼名）不是`VehicleMod`直接存的数据，而是一个继承
`AVehicleElement`的蓝图(Blueprint)类——`VehicleMod`只存这个蓝图类的资源路径字符串
（`blueprintPath`，和`JobMod::scriptModName`同一个"mod自己的字段，Core只读转发"模式，见
`vehicle_mod.h`）。比如`SedanVehicle::SetProperty()`里写死指向：

```cpp
blueprintPath = "/Game/Asset/Vehicle/Actor/BP_Car_Exec.BP_Car_Exec_C";
```

`Vehicle::GetBlueprintPath()`只读转发这个字段。`UForeverTrafficFrameworkComponent::
ToggleVehicle`在生成车辆**之前**（这时已经通过`traffic->CreateVehicle(...)`拿到了具体的
`Vehicle`实例）调用这个方法+`LoadClass<AVehicleElement>()`拿到具体该用哪个蓝图类，再拿这个
类去`SpawnActor`——`UChaosWheeledVehicleMovementComponent`真正要求"必须在构造函数阶段就
绑好"的是骨骼网格本身，而"选用哪个`UClass`去`SpawnActor`"这件事发生在构造函数执行**之前**，
此时`Vehicle`实例已经存在，天然没有时序问题。骨骼网格/轮子骨骼名的具体设置在蓝图编辑器里
完成，不需要C++代码，详见`Source/Forever/Element/VehicleElement.md`"多车型共存"一节。

## 创建失败：`IsValid()`

`Vehicle`构造函数不保证`mod`非空——`id`对应的车型没有被注册，或者注册了但没有在
`config.json`的`"vehicle_mods"`数组里启用（`VehicleFactory::IsEnabled`检查，见
`vehicle_factory.h`），`CreateVehicle`都会返回`nullptr`。`Vehicle::IsValid()`
（`return mod != nullptr;`）供`Traffic::CreateVehicle`创建完之后立刻检查，失败就整个
丢弃这个`Vehicle`，不会把半成品塞进`vehicles`表，见`traffic.md`。

## 有轨载具(2026-12-21)

`IsRailBound/GetRailRoute/GetRailState/SetRail/ClearRail`：不在线路上、停在轨道车位里、玩家能开的车(火车站存车线上的火车)。状态`RailState`(车身链、速度、操控输入、车位)由`railRoute`推进，和"在线路上"(`GetRoute`)互斥；车位一直归它(`BindSlot`不解除)。位姿和线路车一样是地图单位(`SetTransform`/`SetCarPose`)。见`rail.md`。

## 依赖关系

- 依赖：`Dependence/traffic/vehicle_mod.h`/`vehicle_factory.h`（`VehicleMod`/
  `VehicleFactory`）。
- 被谁依赖：`Traffic`（持有所有权，`CreateVehicle`/`DestroyVehicle`）、
  `Source/Forever/Framework/ForeverTrafficFrameworkComponent.cpp`
  （`ToggleVehicle`用`GetBlueprintPath()`决定`SpawnActor`哪个类）、
  `Source/Forever/Element/VehicleElement.h/.cpp`（`AVehicleElement`不持有所有权的
  引用，每帧`SetTransform`写回）。

## on_route脚本变量
车辆Script创建时写`on_route=0`，`SetRouteBinding`(及读档恢复线路绑定)置1。同一个VehicleMod既能跑线路又能停车位(公交)，车辆script靠`$$self.on_route`区分要不要提供"驾驶"选项，见`Resource/Story/vehicle_bus.script`。

## 脚本可为空
`VehicleMod::scriptModName`默认`""`，和`milestoneNames`都空则`GetScript()==nullptr`(见`Core/story/script.md`MakeScript)；`AVehicleElement`没有脚本且没有选项时不挂弹选项的触发盒，之后`add_option`出现选项时`RefreshOptions`补建。市民同理(Scheduler脚本为空且无选项不建盒)。Job/Organization/Scheduler同样可为空。

## 当前所在房间：GetCurrentRoom / SetCurrentRoom

运行时状态，不进存档。`BindSlot`时初始化成停车位房间；测试导航出发时置空、到达时设成目的房间；玩家上车
(`ApplyEnterVehicle`)时置空。`Map::PlanVehicleRoute`据此决定起点是房间导航节点还是路网上最近的车道。读档后为
空（当作在室外）。

## physicsDriven
- `SetPhysicsDriven/IsPhysicsDriven`：线路公交处于物理段（近处由UE物理载具+Controller驱动，或已脱离时刻表）时为真，
  `Route::Update`对它跳过时刻表驱动和停站事件。运行时状态，不进存档。

## Core行驶推算（BeginDrive/AdvanceDrive）

和`Citizen::BeginWalk/AdvanceWalk`对称：没有Actor的车由UE层给一条路线（UE单位cm、速度cm/s），Core按`nowSeconds`沿折线推算位置并写`Transform`（含yaw），走完`SetCurrentRoom(目的房间)`并返回true。`GetRemainingDrive`取从当前位置起的剩余路径，`EndDrive`取消。纯运行时，不进存档。用法见`Forever/Framework/ForeverTrafficFrameworkComponent.md`。

## 车位

车和车位互相记录(设计总览见`map/room.md`"停车位")：

- **停靠**：`ParkState::Parked`+`room`+`parkingSlotIndex`，车位的`parkedVehicle`指向本车。`BindSlot(room, idx)`停进去(先`ReleaseSlot`)，
  `ReleaseSlot()`离开(状态回`None`，`room`留作最后停靠的房间)，`GetParkingSlot()`只有`Parked`才非空。
- **预定**：独立于停靠，`reservedRoom/reservedSlotIndex`+车位的`reservedBy`。`ReserveSlot(room, idx)`寻路开始就占住目的车位(被占返回false =
  拒绝这次寻路)，`ClearReservation()`取消，`ArriveAtReservedSlot()`到达时把预定转成`Parked`。出库时先规划(原车位仍占着)、规划成功再`ReleaseSlot`。
- **消失**：`ParkState::Vanished`——玩家把车停进它预定的车位、同房间又没有别的空位时，`SetVanished(room)`让它离开地图并视为已到达room；
  它没有Actor，下次寻路由`StartVehicleNavigation`直接瞬移到目的车位(`ArriveAtReservedSlot`+写位姿)。
- **倒车出库**：`DrivePoint.reverse`标记"以这个点为起点的那一段是倒车"，车头朝向取行进方向的反向；`SampleDrive`/`BeginDrive`据此算yaw，
  `IsDriveReversing(now)`查当前是否在倒车段。车长取`VehicleMod::sizeX`(UE单位)。
- 存档：`parkState`(U8)+`parkingSlotIndex`(I32)，见`traffic.md`；预定不存(读档没有行驶路径)。

## 行驶快照与wasSpawned
`DriveSnapshot`(路径/目的房间/速度)仅供存档：存前由UE层`SyncDrivesToCore`写入、存后`ClearDriveSnapshots`清掉；`WasSpawned`记录存档时是否有Actor，读档后强制生成。
