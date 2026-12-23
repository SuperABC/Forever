# CitizenElement.h / .cpp

## 职责

一个 citizen 在场景里显形时对应的 `ACitizenElement`，基类是 `AForeverCharacter`(和玩家角色共用摄像机/移动参数/Enhanced Input 绑定)，所以市民既能被 AI 带着走，也能被玩家 `Possess` 后直接用同一套输入/移动逻辑操控。和 `ABuildingElement` 同一套"每个 Core 实例对应一个强类型 Actor 子类"模式(Actor 持有指向 Core 对象的裸指针 + 指向共享框架组件的 `TWeakObjectPtr`)，区别是不常驻：由 `UForeverPopulaceFrameworkComponent::TickComponent` 按玩家距离流式 `SpawnActor` + `Init(citizen, this)` / 写回当前位置后 `Destroy()`(人口规模通常远大于建筑数量)，映射表 `activeInstances` 在框架组件里，见 `Framework/ForeverPopulaceFrameworkComponent.md`。

## 关键设计

- **位置"留空/首次随机/此后复用"在这里落地，不在 `Citizen`**：`Citizen` 只存 `hasPosition`+`posX/Y/Z`(地图单位)。`Init()` 里 `HasPosition()` 为 true 直接读记录位置(`*CITIZEN_WORLD_SCALE`)；否则 `ComputeRoomLandingSpot(room)`：房间中心(`Room::GetPosX/PosY`，经本文件私有的 `ComputeCitizenWorldPosition` 换算)±0.2 地图单位随机抖动，Z = `GetFloorBaseZ(layer)` + 地坪偏移 10 + **地板 slab 厚度 20**(Ground slab 中心在楼层底部+半个厚度，站人表面是 slab 顶面，不加会陷进地板) + 胶囊半高(actor location 是胶囊中心)，算出后**立刻** `citizen->SetPosition` 写回。流式销毁时由 Populace 读 `GetActorLocation()` 写回 `Citizen`，所以不管销毁多少次，重新生成都在最后的真实位置。`building` 必须从 `room->GetParentBuilding()` 反查，不能用 `citizen->GetBuilding()`(那是"家"，换房间后不一定同一栋楼)。
- **匿名 namespace helper 命名坑**：Forever 模块是 UBT unity build，多个 `.cpp` 会被拼进同一个翻译单元，各文件各自维护的匿名 namespace helper **函数名必须在整个模块内唯一**(本文件叫 `ComputeCitizenWorldPosition`，不能叫 `ComputeWorldPosition`)，否则重定义编译错误，且触发与最近改动无关。
- **移动模式跟着占有状态切换**：构造函数 `MOVE_None`(避免重力/地面检测挪走 `Init()` 摆好的位置)、默认关 Tick(2026-11-29删掉了 `bRunPhysicsWithNoController=true`：唯一没有 Controller 的是玩家放手后到 AI Controller 下一帧接管的那一帧，那时已经是 `MOVE_None`，这个开关不起作用)；`PossessedBy` 只对玩家 Controller 响应：切 `MOVE_Walking`、**重新打开 Tick**(`AForeverCharacter::Tick` 要每帧跑才有瞄准摄像机插值，否则右键瞄准事件触发但镜头纹丝不动)、禁掉自己的 `proximityBox`(自己就是玩家时盒与胶囊常驻重叠)；`UnPossessed` 切回 `MOVE_None`、恢复盒的 `Trigger` 预设、关 Tick，玩家放手时 `RepossessAIController()` 在**下一帧**让自己的 AI Controller 重新 Possess(UnPossessed 调用栈里 `Controller` 还没清空)。引擎的 `Possess` 末尾会 `Restart`，把移动模式改回默认的走路：上车时人藏在原地、碰撞关着，会一直往下掉，约 4 分钟后掉出世界下限被引擎销毁，玩家就下不了车，所以碰撞关着时再切一次 `MOVE_None`(2026-12-15)。Input Mapping Context 的增删交给 `Super`。`Tick()` 在非玩家控制时自己关掉。
- **自己的 `ACitizenController`**：`Init()` 末尾创建并 Possess，`EndPlay` 里 `ClearCommands`+`UnPossess`+`Destroy`。`WalkTo(waypoints, destination)` 先 `ClearCommands`(新路线取代旧路线) 再推一条 `FollowPath`；走路/到达判定/`NotifyArrived` 全在 Controller，见 `Controller/CitizenController.md`。`GetWalkDestination()` 转问 Controller 当前指令(存档把走路中的市民记成"已经到了")。"玩家占有"判断：只关心这个 Actor 自己(输入、镜头、Tick)用 `IsPlayerControlled()`；关心"这个市民归不归玩家管"(调度、瞬移、派任务)用 `AForeverFrameworkActor::GetControlledCitizen()`，它把开车/坐车时藏起来的市民也算进去。
- **`TeleportToRoom`**：`RequestWalk` 寻路失败(起点/终点没有导航节点，或图不连通)但该市民有 Actor 时，Actor 也必须跟着挪(`ComputeRoomLandingSpot`+`SetActorLocation`+`SetCurrentRoom`+`SetPosition`)，并先 `ClearCommands`(否则走完会回调 `NotifyArrived` 把房间改回去)；不挪的话 Core 已"到家"而可见 Actor 冻结在原地。
- **靠近检测碰撞盒**(`proximityBox`，半宽 120/半高 90)：纯 UE 层的装饰性判定，与流式生成/销毁的距离无关。只有有 Scheduler 脚本或有选项时才建，之后选项出现由 `RefreshOptions` 补建。姓名和选项在建盒时烘焙成快照(`citizenNameOnly`/`cachedOptions`)，Overlap 回调**绝不解引用 `citizen`**；必须排除 `OtherActor==this`，并要求 `OtherActor` 是玩家当前 pawn 且为 `AForeverCharacter`(否则开车靠近也会弹)。盒子只和 Pawn 通道重叠(`SetProximityResponse`，2026-12-19)：原来 Trigger 预设对所有通道重叠，市民一走盒子就扫过墙、家具、路面的一个个实例。`add_option`/`remove_option` 后由 `AForeverFrameworkActor::RefreshInteractOptions` 调 `RefreshOptions()` 重新烘焙，玩家(过滤同 Overlap)正压着盒子时先 `RemoveName` 再整组弹出(`ShowOptions`)，否则用 `UMeetOptionWidget::ReplaceOptions` 整组换掉——只靠 `ReplaceOptions` 不行：玩家进盒时还没有选项的话屏幕上没有这个名字，它是空操作，要走出去再回来才会出现(2026-11-30 修)。这时才补建的盒子先 `UpdateOverlaps(nullptr, false)` 静默刷新重叠记录(新注册的盒子不会对已在里面的玩家发 Begin)，再按上面判断。OnOverlapBegin 也走 `ShowOptions`，重复的 Begin 不会叠出两份。
- **靠近检测盒只在玩家附近开**(`SetProximityActive`，2026-12-19)：盒子只和 Pawn 通道重叠，但市民的胶囊也是 Pawn，所以每个市民每走一步，它的盒子都要和周围所有市民做一次重叠查询。人口组件每 0.25 秒按玩家 pawn 的距离开关(`citizenProximityActiveDistance`，10 米)：远了 `NoCollision`，近了恢复 `QueryOnly` 并 `UpdateOverlaps()`(玩家已经站在盒里会照常收到 Begin、弹选项)。被玩家占有期间不管(`PossessedBy`/`UnPossessed` 自己处理)；新建的盒子和 `UnPossessed` 恢复后都算开着，下一次检查再按距离关。
- **外观**：身体网格按性别由 `AForeverCharacter::ApplyBodyMesh` 选(男 Manny、女 Quinn，同骨架)；头像由 `UForeverAvatarSubsystem::GetCitizenAvatar(citizen, 当前游戏日期)` 提供后 `SetAvatarTexture`，没有头像文件保留默认，见 `Player/ForeverAvatarSubsystem.md`。
- **`EndPlay` 安全性**：只保证自己的 `EndPlay` 之后不再解引用 `citizen`。只有 `EEndPlayReason::Destroyed` 才通知框架 `HandleElementEndPlay`(摘掉 `activeInstances` 里的悬空键)；退出游戏/切关卡/PIE 结束时 Core 的 Populace 可能已先释放，碰它们会崩。位置写回只在受控的运行时销毁路径里由 Populace 做。
- **渐显渐隐**(2026-12-15)：`streamFade`(`UStreamFadeComponent`)，由人口组件在生成/收回时调；被玩家占有时`ShowNow()`。见`StreamFadeComponent.md`。
- `SetDespawnExempt(true)`：上车(`ToggleVehicle`)时标记不参与距离销毁(Actor 隐藏在原地，玩家开车走远会被销毁，下车时 `previousPawn` 悬空)，下车传 false。`GetCitizen()` 供武器命中后反查 `Citizen*`。

## 依赖关系

- 依赖：`Player/ForeverCharacter.h`(基类)、`Controller/CitizenController.h`、`Framework/ForeverPopulaceFrameworkComponent.h`(`framework` 弱引用回调)、`Player/ForeverAvatarSubsystem`、`UI/MeetOptionWidget`、`Core/populace/citizen.h`、`map/building.h`/`room.h`。
- 被谁依赖：`UForeverPopulaceFrameworkComponent`(`SpawnActor`/`Init`/`Destroy`/`FindOrSpawnCitizenByName`)、`UForeverStoryFrameworkComponent::ApplyControlChange`(剧情 `change_control` 占有市民)、`UForeverWeaponComponent`(命中反查)。

## 绿化区（2026-11-20）
`WalkToGreen(waypoints, green, circle)`：同`WalkTo`，目的地是绿化区的圆。`TeleportToGreen`：Actor瞬移到圆内随机点(`ComputeGreenLandingSpot`，脚底高度=圆心节点Z)并`SetCurrentGreen`+记脚底位置。
`GetWalkGreen(outCircle)`：正在去的绿化区(存档用)。`Init`：Citizen记录的位置统一是脚底高度(房间落点和`TeleportToRoom`也写脚底)，Actor位置补半个胶囊高。
- **街上生成时贴路面顶（2026-11-25）**：路网高度是路面mesh的底面(mesh厚20cm，顶面高20cm，碰撞是三角面)，`Init`里在街上(无房间/绿化区)按路网高度生成会让胶囊体整个陷进路面实体，桥上没有地形兜底，被推出时从底面掉到桥下。现在`Init`向下打一条`ECC_Visibility`射线(从路网高度上60cm到下20cm)，命中就把脚底放在命中点上，没命中保持原高度。

## 尸体（2026-12-23）

被武器打死的市民，Actor不销毁，变成尸体（谁来调、怎么流式见`Framework/ForeverPopulaceFrameworkComponent.md`"尸体"）。

- `BecomeCorpse(velocity)`：销毁AI控制器；拆掉靠近检测盒，并把自己的交互选项从玩家的选项列表里拿掉（`RefreshOptions`对尸体不再补建）；撤掉识别模式挂在身上的名字标签；胶囊体关掉碰撞（人和子弹直接穿过，门这类按Pawn重叠的触发盒当他离开了）；`AForeverCharacter::StartRagdoll`；网格对车辆通道设成忽略，车直接开过去，不会被尸体卡住。不可逆，靠销毁Actor撤销。
- `InitCorpse(citizen, framework)`：流式加载尸体时代替`Init`。身体、身高、头像同`Init`（两边共用`SetupAppearance`），不建检测盒和控制器；在Core记的位置重新找一次地面，整个Actor仰面放平（俯仰90度，头指向`Citizen::GetCorpseYaw()`）、身体中线离地20cm（随身高缩放），再`BecomeCorpse`，只塌一小下。
- `GetCorpseLocation()`=骨盆的世界位置；`GetCorpseRest(ground, yaw)`=骨盆下方的地面和骨盆指向头的水平方向，写回`Citizen::LeaveCorpse`用。都读布娃娃的刚体而不是骨骼：市民的网格只在看得见时刷新骨骼姿势，尸体多半是在视野外被收回的，读骨骼会拿到倒下之前的位置。
- 没有物理资产的身体（mod的avatar）借默认身体的，见`Player/ForeverCharacter.md`"布娃娃"。

## 身体和身高（2026-12-22）

`Init`一开始(算落脚点之前，因为落脚点要用胶囊体半高)定身体和身高：
- 先按性别`ApplyBodyMesh`(小白人)；市民的`avatar`是骨骼网格(`UForeverAvatarSubsystem::GetCitizenBody`)且骨骼对得上时`ApplyCustomBody`换成它，不贴头像；对不上打警告，仍是小白人加头像方块。
- `ApplyHeight(citizen->GetHeight(now))`缩放到这个市民现在的身高。
- 只在生成Actor时做一次：Actor存在期间年龄变了、avatar变了都不会更新，下次生成才更新(和头像一样)。
- 见`Player/ForeverCharacter.md`"身体"、`Core/populace/citizen.md`"身高体重"。
