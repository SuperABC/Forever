# ForeverPopulaceFrameworkComponent.h / .cpp

## 职责

**按玩家距离流式生成/销毁
`ACitizenElement`**，并负责市民走路（异步寻路）、瞬移、到达通知、存档位置同步。不像
`ABuildingElement`那样"开局全建好、常驻到关卡结束"——人口规模比建筑数量大得多。

`AForeverFrameworkActor::EnsurePopulaceGenerated()`在`map->Checkin(*populace)`之后调用一次
`GenerateCitizens(map, populace)`：只把`populace->GetCitizens()`缓存成`allCitizens`
（`TArray<Citizen*>`，不涉及所有权），不`SpawnActor`；真正的生成/销毁全在`TickComponent`。
世界还在分阶段生成（`IsInitialGenerationDone()`为假）时`TickComponent`直接返回，因为
`game_start`广播（给市民加交互选项）之前生成的市民，烘焙的选项快照是空的。

## 关键设计

### 流式生成/销毁

- **轮询分片**：`streamingBatchStride`（20）决定每帧处理`allCitizens.Num()/stride`个市民，
  `pollCursor`循环推进，避免总人口大时每帧全量距离检测。每帧最多生成`maxSpawnsPerFrame`(1)个
  Actor（一次`SpawnActor`约5ms），到上限就停止本帧扫描，`pollCursor`只前进到已处理的位置。
- **距离度量**：`StreamingDistance`把Z差放大`POPULACE_VERTICAL_DISTANCE_WEIGHT`(5)倍，
  不同楼层的人一般互相看不到；生成和销毁用同一个度量，迟滞区间才一致。
- **对外暴露**：`GetCitizenSpawnDistance()`/`GetCitizenDespawnDistance()`/`GetMovingDistanceScale()`和静态`StreamingDistanceBetween()`，门的流式加载(`ForeverDoorFrameworkComponent`)直接读这几个值，跟随市民的距离和度量。
- **渐显渐隐**：`SpawnCitizen`后`UStreamFadeComponent::Appear()`；超出销毁距离先`FadeOut()`，期间照常走路，淡完才`HandBackCitizenToCore`，途中玩家又靠近就淡回来。上车、死亡等别处的销毁仍是瞬间消失。见`Element/StreamFadeComponent.md`。
- **按距离强制网格 LOD**(`UpdateCitizenLods`)：每 0.25 秒按离相机的距离给每个市民 Actor 强制 LOD：`citizenFootIkDistance`(20 米)内 LOD0，外面 LOD1(玩家操控的跳过，见 `ForeverCharacter.md`"玩家和 NPC 的差别")。脚部 IK 只在 LOD0 跑，远处的人蒙皮也更省。同一个 0.25 秒循环里按玩家 pawn 的距离开关每个市民的靠近检测盒(`citizenProximityActiveDistance`，10 米，见 `Element/CitizenElement.md`)。
- **屏幕外的市民移动降频**(`UpdateCitizenMoveRates`，每帧：只降不在屏幕上的，远处拿狙击枪瞄准时不能卡)：最近 0.1 秒没画到屏幕上(`WasRecentlyRendered`，被墙挡住也算)的市民，角色移动组件的 Tick 间隔设成 `offscreenMoveInterval`(0.066 秒，约每 4 帧一次，引擎按累计的时间走同样的距离)；在屏幕上的和玩家操控的设回 0(每帧)。转进视野的下一帧就恢复。
- **迟滞**：`citizenSpawnDistance`(2.0地图单位) < `citizenDespawnDistance`(4.0)，避免临界距离来回生成/销毁。
- **静止/移动分开**：静止的（Actor没有走路命令）用上述两个距离，最多`maxStationaryCitizens`(16)个；
  移动中的（Actor有走路命令，或Core正在推算路线）距离乘`movingDistanceScale`(2)，最多
  `maxMovingCitizens`(16)个。免销毁的（`IsDespawnExempt()`，如被玩家操控）不计数。名额满了只是不再生成新的，
  已存在的Actor只按距离销毁，不因类别超限被销毁。
- **未生成时的位置**：`ComputeLogicalPosition`——`HasPosition()`用记录值，否则用`GetCurrentRoom()`中心，
  **不加随机抖动**（抖动是`ACitizenElement::Init()`生成时的一次性效果）。building必须从
  `room->GetParentBuilding()`反查，**不能用`citizen->GetBuilding()`**（那是"家"所在的楼，
  `currentRoom`换到工作单位后两者不同栋，混用会算出错误世界坐标，症状是上班时间商店里看不到店员）。
- **销毁**：先把Actor位置转回地图单位`SetPosition`回`Citizen`（下次直接在记录位置出现），
  若还在走路，用控制器`GetRemainingWaypoints`的剩余路径`BeginWalk`交还Core，不丢目的地，再`Destroy()`并摘出`activeInstances`。
- **死人和离城的人**：流式循环、`FindOrSpawnCitizenByName`、`RequestWalk`/`ApplyWalkResult`/`NotifyArrived`
  都跳过`!IsActive()`（死亡或离城）的市民，`TeleportCitizen`打警告后返回；`HandleCitizenDeath`销毁其Actor，死亡和离城（`AForeverFrameworkActor`收到`DailyReport::departed`后逐个调用）共用它。复活（`npc_revive`）后再teleport才恢复，离城不可逆。被武器打死的不销毁Actor，留下尸体，见下面"尸体"。

### `activeInstances`

`TMap<Citizen*, TObjectPtr<ACitizenElement>>`是本组件自己维护的映射（Core的`Citizen`不知道自己有没有Actor）。
`Citizen*`键没法`UPROPERTY`，GC不会置空，所以`ACitizenElement::EndPlay`回调`HandleElementEndPlay`：
Actor以任何方式结束（流式销毁、掉出世界被引擎销毁）都从映射摘掉，避免悬空指针。
`EndPlay`只把`map`置空，不主动`Destroy()`场上的Actor（关卡卸载会清理）。

### 尸体

被武器打死的市民不销毁Actor，变成倒在地上的尸体留在世界里。现在没有尸体清理：尸体一直在，跟着距离生成和销毁，每次靠近都会出现，直到这个人复活（`TODO.md`"尸体清理"）。自然死亡、离城、`remove_npc`不留尸体，照旧`HandleCitizenDeath`。

- **状态在Core**：`Citizen::HasCorpse()`、位置（尸体下方的地面）和朝向，随存档（`Core/populace/citizen.md`"尸体"）。这里只管Actor。
- **`corpseInstances`**（`Citizen* → ACitizenElement`）和`activeInstances`分开：走路、逃跑、身份标签、脚印、卡住检测这些遍历活人的代码都碰不到尸体，`FindActiveCitizen`也找不到它。同样靠`HandleElementEndPlay`摘除。
- **`HandleCitizenKilled(citizen)`**（`FForeverDamage::DamageCitizen`调，这时Core已经结算过）：Actor从`activeInstances`挪到`corpseInstances`，`ACitizenElement::BecomeCorpse`变布娃娃，`Citizen::LeaveCorpse`先按站着的位置记一份。
- **流式**：`TickComponent`的轮询里，`!IsActive()`但`HasCorpse()`的走`StreamCorpse`——和静止的市民同一套生成/销毁距离、最短存在时间和渐显渐隐；同时最多`maxCorpses`（16）具Actor，Core里的尸体数量不限。销毁前`StoreCorpse`把布娃娃停下的位置和朝向写回Core，下次在同一处出现（`SpawnCorpse`→`ACitizenElement::InitCorpse`躺着放）。距离按骨盆的位置算，不是Actor的位置：布娃娃会滚开，Actor自己不动。
- **复活**：`HandleCitizenRevived(citizen)`销毁尸体Actor，`AForeverFrameworkActor::ApplyReviveNpc`和`UForeverDeathFrameworkComponent::Revive`在`Demography::Revive`之后调。另外`ReconcileCorpses`每帧对账，尸体表里已经不是尸体的直接销毁，保证同一个人不会同时有尸体和活人。
- **存档**：`SyncPositionsToCore`顺带`StoreCorpse`；读档后尸体按距离重新生成，不走`pendingRestoreSpawns`。
- `CancelCitizenActivities(citizen)`是从`HandleCitizenDeath`拆出来的前半段（取消任务、通勤、排着队的走路），被打死时要在Core结算之前单独调。
- 玩家自己的尸体不进这张表，仍由`UForeverDeathFrameworkComponent`管（继续游戏时撤掉）。
- 已知限制：重新加载的尸体是躺着放下去再塌一小下，不是原来的姿势；子弹和人都会穿过尸体，车直接开过去，爆炸不会把尸体炸飞。
- 测试：UE `streaming`套件最后几步（`BeginStreamCorpse`起）：打死后Actor变尸体且Core已结算、倒地、走远渐隐销毁并写回位置、走回来在原地重新出现、`npc_revive`撤掉尸体、完整的`DamageCitizen`入口。

### `FindOrSpawnCitizenByName` / `SpawnCitizen`

剧情`ChangeControlChange`等指定的市民不一定在玩家附近，
`FindOrSpawnCitizenByName`按`Citizen::GetName()`（UTF-8转`FString`）在`allCitizens`里线性查找，
已有Actor直接返回，否则`SpawnCitizen`强制生成，不看距离、不受数量上限限制。找不到同名/已死亡/生成失败返回`nullptr`。
`SpawnCitizen`是流式生成和强制生成共用的私有函数，调用方保证`citizen`非空且不在`activeInstances`里。

### 走路：`RequestWalk` + 异步寻路

`RequestWalk(citizen, destination)`（Job产出`NPCNavigateChange`时由`AForeverFrameworkActor::Tick`的回调转发）：

- 被玩家操控（`IsControlledByPlayer`，开车/坐车时也算）的市民整次调度不生效（不走路也不瞬移，被操控期间的调度不补）。
  不能用Actor的`IsPlayerControlled()`判断：上车后Pawn是载具，藏在原地的市民由自己的AI Controller占有，到点会照常去上班；开自己的车通勤时`BoardCar`还会销毁他的Actor，玩家就下不了车了。本文件里"被玩家占有"都按这个判断。
- 玩家操控期间`Citizen::currentRoom`不更新，还是接手前的房间。`WalkHomeFromHere(citizen)`(坐在载具上换人时原来的角色用)先清掉它，再`RequestWalk`回家，这样从实际站的位置起算。
- 先`++latestWalkRequest[citizen]`得到请求序号；`DrainPathResults`丢弃序号过期的异步结果，
  避免旧导航的结果晚到把新路线盖掉。`TeleportCitizen`也递增序号来作废在途结果。
- **起点**：在路上（`GetTransitPosition`：Actor控制器有指令，或Core在推算）从**当前位置**起算，
  后台用`Map::PlanPedestrianRoute(nullptr, x, y, dest, z)`接到最近的行人边(垂足，沿边走到端点再按图走)，路径第一个点补上当前位置；
  不在路上用`currentRoom`的`GetNavigationNode()`，已经在目的地房间直接返回。
  新路线取代旧路线（`ACitizenElement::WalkTo`先`ClearCommands`），中途目标从未"到达"过，不会误发`npc_arrive`。
- **没有可用导航节点**：没有Dijkstra可算，同步`ApplyWalkResult(..., 空路径)`。
- **否则**：`pendingPathfindingTasks`+1，`Async(EAsyncExecution::ThreadPool, ...)`跑`map->FindPedestrianPath`
  （纯读，地图生成后导航图不再被写，多线程并发只读安全），结果推进`pathResultQueue`（`TQueue<..., Mpsc>`）后计数-1。
  每天整点所有有工作的市民同时触发调度，Dijkstra在车道级导航图上不便宜，放游戏线程会持续卡顿。
- `TickComponent`每帧`DrainPathResults`，对每条调`ApplyWalkResult`。它碰`activeInstances`/`ACitizenElement`，必须在游戏线程；
  且**按落地那一刻的状态重新判断**（发起到落地隔了若干帧，市民可能已被流式销毁/重新生成或刚被占有）。

#### `ApplyWalkResult`分流

1. 被玩家占有：不处理。
2. 路径非空 + 有Actor：`WalkTo(waypoints, destination)`，`currentRoom`置空（人在路上不属于任何房间），走完由`NotifyArrived`换成目的地并发`npc_arrive`。
3. 有Actor但路径为空（寻路失败）：`TeleportToRoom(destination)`，不能只改Core状态让可见Actor冻结在原地。
4. 无Actor、路径点>1：`Citizen::BeginWalk`交给Core按时间推算位置（速度取`ACitizenElement`默认`MaxWalkSpeed`乘`kUnspawnedWalkSpeedScale`(10)，
   省得大批通勤市民很久才到），`currentRoom`置空。流式扫描里这类市民每次先`AdvanceWalk`（走完换房间并`ReportArrival`），
   位置进入生成距离就生成Actor（抬一个胶囊半高），用`GetRemainingWalk`的剩余路径`WalkTo`接着走并`EndWalk`（之后按正常速度，进度被拖慢）。
5. 无Actor且路径为空：`EndWalk` + `SetCurrentRoom(destination)` + `ClearPosition()`（位置重置，下次生成按新房间重算）。

`TeleportCitizen`：有Actor就`TeleportToRoom`，否则`EndWalk`+`SetCurrentRoom`+`ClearPosition`；被玩家占有的不动。Core人口推进的搬家(成年搬出/婚后同居，`populace/demography.md`)也走它：Core已经把家和`currentRoom`改成新家，这里只把Actor挪过去、作废在途寻路/通勤/跳时间路段，房间没变所以不发`npc_arrive`。新生儿走`AddCitizen`、自然死亡走`HandleCitizenDeath`，和迁入/离城一样。

不使用`AIController`/`NavMesh`：`ACitizenElement::WalkTo`沿`Map::FindPedestrianPath`算好的路径点逐点前进，见`Element/CitizenElement.md`。

#### 关闭时的跨线程安全

后台线程捕获`Map*`/`Citizen*`/`Room*`裸指针和`TWeakObjectPtr`（只用来判断组件是否还在，决定要不要入队）。
`AForeverFrameworkActor::EndPlay`/析构要`delete map`/`delete populace`，此时若还有后台线程在读就是use-after-free，因此：

- `pendingPathfindingTasks`和`bCancelPathfinding`是**static**：组件在EndPlay/析构期间随时可能被回收，实例成员活不过等待窗口。
- 两处在`delete`前调`WaitForPendingPathfinding()`：先置`bCancelPathfinding`让排队中还没开始的任务直接跳过（只递减计数），
  再`Sleep(0.001f)`忙等计数归零。`GenerateCitizens`把`bCancelPathfinding`复位（PIE可能连续开）。
- **存档前只等不取消**：`FlushPendingPathfinding()`忙等到已派发的任务全部算完，不置取消标志、不销毁线程池，游戏接着玩，结果照常回游戏线程落地(后台线程在读`map`和市民，存档要临时改市民状态)。`WaitForPendingPathfinding()`会丢掉排队中的寻路，只给关卡结束(`AForeverFrameworkActor::EndPlay`和析构)用。
- **不要改成"派发GameThread任务再等它跑完"**：EndPlay本身跑在游戏线程上，会死锁。
- `pathResultQueue`里没drain的残留结果只含纯数据指针值和`TArray<FVector>`，随组件销毁即可。
- 屏幕左上角青色文字显示`pendingPathfindingTasks`（`bShowPathfindingQueue`，调试用，默认开）。

### 到达通知

`ReportArrival(citizen, previousRoom)`在真正到达处调用（有Actor的`NotifyArrived`、无Actor的`AdvanceWalk`返回true、
寻路失败/`TeleportCitizen`落地），房间真的变了才转给`UForeverStoryFrameworkComponent::BroadcastNpcArrive`；存档同步/恢复不发。

### 存档：`SyncPositionsToCore` / `RestoreAfterSave`

存档前由`UForeverSaveSubsystem::SaveToFile`调用：先`DrainPathResults`，把场景里每个Actor的位置写回`Citizen::SetPosition`
（平时只在走远被销毁时才写回）。同时给每个市民记下"是否已实例化"（`Citizen::SetWasSpawned`）。正在走路的市民存即时状态：Actor在走的，把控制器`GetRemainingWaypoints`的剩余路径（首点=当前位置）临时交给Core行进模拟（`BeginWalk`，速度取Actor的`MaxWalkSpeed`，不乘无Actor的加速系数）；Core在推算的，`RebaseWalk`改写成从当前位置起的剩余路径。临时交给Core的那些存完`RestoreAfterSave`立刻`EndWalk`并还原，不影响正在进行的游戏；指令还没展开成路径的少数情况退回按"已经走到了"记。

读档后`GenerateCitizens`对每个市民`RestartWalk(now)`对齐行进时钟，并把`WasSpawned`的市民放进`pendingRestoreSpawns`。`TickComponent`在流式扫描之前先逐个强制生成它们（不看距离、不受数量上限，每帧`maxSpawnsPerFrame`个，在Core里行进的接着交给Actor走），队列清空才恢复正常流式扫描，所以读档后看到的人和存档前是同一批（可能更多，不会更少）。
写入调用方数组的`FWalkingSnapshot`保存临时改动前的状态；`SaveToFile`用作用域清理保证成功、提前返回或途中抛异常时都执行`RestoreAfterSave`还原，不影响正在进行的游戏。

### 其它

- `ForEachActiveCitizen` / `FindActiveCitizen`：识别模式（`UForeverIdentifyComponent`）等枚举/查询已生成Actor，前者包含被玩家操控的那个，不触发生成。
- `PlanWalkPath`：`ACitizenController`的`GoToRoom`指令用，同步规划`from`到`destination`房间的行人路径点（`Map::PlanPedestrianRoute`）。

## 依赖关系

- 依赖：`Element/CitizenElement.h`、`Controller/CitizenController.h`、`Source/Core`的`populace/populace.h`/`citizen.h`、
  `map/map.h`/`building.h`/`room.h`/`geometry.h`、`UForeverTrafficFrameworkComponent`（测试折线）、
  `UForeverStoryFrameworkComponent`（`BroadcastNpcArrive`）、`Async/Async.h`、`Containers/Queue.h`、`HAL/PlatformProcess.h`。
- 被依赖：`AForeverFrameworkActor`（`EnsurePopulaceGenerated`、`Tick`里转发`RequestWalk`/`TeleportCitizen`/`AddCitizen`、`EndPlay`/析构里`WaitForPendingPathfinding`）、
  `UForeverStoryFrameworkComponent`（`FindOrSpawnCitizenByName`）、武器系统（`HandleCitizenDeath`）、
  存档子系统（`FlushPendingPathfinding`、位置同步）、`ACitizenElement`/`ACitizenController`（`NotifyArrived`、`HandleElementEndPlay`、`PlanWalkPath`）。

## 行走实例化概率
每次行走的寻路结果落地时(`ApplyWalkResult`)掷一次骰子(`Citizen::RollWalkInstantiable(全局概率)`)，决定这次行走是否参与流式实例化。
不参与的市民在 `TickComponent` 里一直由 Core 按时间推算位置，走完为止，不占 `maxMovingCitizens` 名额，也不会在视口中间凭空出现。

全局概率 `walkInstantiateProbability` 是动态的：初始1；**每到新的一天**先把概率向1靠近一半(0.4→0.7，跳过多天按天重复)，并清空当天的峰值统计；每扫完一整轮 `allCitizens`，统计进入生成距离(×`movingDistanceScale`)的行走者数
(含已实例化的和被排除的)，取当天峰值x，概率 = min(当前, 1.5*maxMovingCitizens/x)，当天只减不增——第一次高峰期只是在测x，从第二次高峰起才真正限流。日期用游戏时间(跳过多天按天数算)。
`Citizen::walkInstantiateProbability` 默认-1表示跟随全局；脚本 `spawn_npc` 的故事市民设成1，不受影响。该字段和本趟抽签结果随存档保存(未升版本)；全局概率 `walkInstantiateProbability` 也写进UE存档段恢复(2026-12-27，避免读档重置成1后街上人数突变)，当天峰值和上次日期不存(读档后从当前日期重新统计)。

## 跳时间
`BeginTimeSkip()`：先置`bTimeSkipping`，丢掉已算完还没落地的寻路结果并把`latestWalkRequest`里每个市民的序号+1(还在线程池里的结果随作废)。然后扫描`allCitizens`：玩家占有的市民跳过；Actor在走的读`ACitizenController::GetRemainingWaypoints`，Core推算中的读`Citizen::GetRemainingWalk`，连同目的地(房间或绿化区)拿到剩余路径。剩余路径至少2个点就`RegisterSkipWalk`登记成虚拟时钟腿(销毁Actor、Core里转成"在途无位置")，拿不到剩余路径的才`TeleportCitizen`/`TeleportCitizenToGreen`直接到达。`bTimeSkipping`期间新的`RequestWalk`走`StartSkipWalk`，同样先规划路径、登记成腿，而不是瞬移。
`RegisterSkipWalk`按`路径长 / (默认MaxWalkSpeed × 市民速度倍率 × kUnspawnedWalkSpeedScale) × 每秒游戏秒数`算这条腿的时长，并扣掉上一条腿多出来的`GetSkipCreditSeconds`。`DecrementSkipLegs`每步扣剩余秒数；`CompleteSkipLegs`找出到时的腿(按姓名稳定排序)，房间目的地`SetCurrentRoom`并清位置，绿化目的地`SetCurrentGreen`并把位置放在路径终点，然后`ReportArrival`/`ReportArrivalGreen`(广播`npc_arrive`，乘客/任务衔接照常)；多出来的时间写进`SetSkipCreditSeconds`给下一条腿。`EndTimeSkip()`关闭`bTimeSkipping`，把没走完的腿按已走比例在路径上插值出当前位置，连同剩余路径交给`ApplyWalkResult`落成真实步行(有Actor就走，没有就Core推算，进入生成距离再实例化)。

## 开车通勤
`RequestWalk`先问`Traffic::BeginCommute`：成功则`StartCommute`(走向车所在停车房，已在则直接`BoardCar`)；`ReportArrival`拦截到停车房的到达(不广播npc_arrive)→`BoardCar`：销毁市民Actor、currentRoom置空，车`NavigateVehicleToSlot`到预订车位；车到达/失败由`OnPassengerCarFinished`接回(失败落回原停车房)，市民在停车房出现后`RequestWalkInternal`走向最终目的地。Driving阶段的新RequestWalk被忽略；瞬移/死亡/WalkToCar期间的新请求`CancelCommute`。跳时间期间这条链路照常工作，只是步行段改走下面的`FSkipWalk`虚拟时钟、开车段由交通组件的`FSkipDrive`推进。

## 组织任务与跳时间虚拟时钟

- `AssignTask(组织,task,目的房间,categories,员工名)`(单程)：`Traffic::BeginTask`按`categories`顺序选人选车选车位；失败`BroadcastTaskFailed`给组织脚本；成功发`execute_task`给员工Job脚本，再走向车(`WalkToVehicle`)或直接走向目的地(走路任务)。
  `ReportArrival`拦截：走到车=`BoardTaskVehicle`(员工消失、车导航去目的车位，不广播npc_arrive)；走进目的房间=`EndTask`，先广播npc_arrive再`NotifyTaskResult`给组织脚本发`task_complete`。
  `OnPassengerCarFinished`先查任务行程→`OnTaskVehicleFinished`：到达则`FinishTaskLanding`让员工在目的车位的房间出现并走向目的房间；失败则员工落回出发停车房并发`task_failed(navigation)`。
  `OnTaskVehicleTaken`(玩家上了任务车，由`ApplyEnterVehicle`调)：取消行程、员工在出发停车房下车、发`task_failed(vehicle_taken)`。
  `RequestWalk`在员工开车时忽略；瞬移/新请求取代走路阶段=`AbortTaskOfWorker`；死亡时车继续开到站(worker置空)。
- **跳时间虚拟时钟**：同前节"跳时间"。`StartSkipWalk`在`bTimeSkipping`时由`RequestWalkInternal`调用，按"房间→房间 / 房间→绿化 / 绿化→房间或绿化 / 上一条腿未走完时从插值位置重新规划"四种起点同步规划，登记`FSkipWalk`(市民Actor销毁，Core里"在途无位置")。
  `AForeverFrameworkActor::AdvanceTripsForTimeSkip`每个分步先`DecrementSkipLegs`再反复`CompleteSkipLegs`，腿走完才`ReportArrival`(广播`npc_arrive`，通勤/任务衔接照常)，多出来的时间(`GetSkipCreditSeconds`)记在下一条腿账上。通勤开车在跳时间里照常：市民走向车、上车后由交通组件的虚拟时钟推进。

## 脱困

`CheckStuckCitizens`每帧扫`activeInstances`：Controller有命令(在走路)的物理市民超过`stuckTimeoutSeconds`(默认60现实秒，暂停不计)没离开锚点`stuckMoveThreshold`(100UE单位)，就先渐隐(`FStuckState::bRecycling`)，淡完`HandBackCitizenToCore(..., bForce=true)`销毁Actor并把剩余路径交回Core推算(拿不到剩余路径则不动，下个周期再试)，30游戏秒内`respawnBlockedUntil`不重新生成。距离销毁也复用`HandBackCitizenToCore`。日志`脱困：市民 ...`。
`stuckStates`按Citizen记，Actor不管从哪条路径销毁都会在`HandleElementEndPlay`里删掉这项(2026-12-29修)：以前只有`HandBackCitizenToCore`删，上车/跳时间/任务车等路径直接销毁Actor会留下`bRecycling=true`，新Actor走路期间被跳过距离销毁。

## 逃跑
`RequestFlee(citizen, target, fromName)`：拒绝条件(目标无效/就是自己/没有Actor/玩家占有/跳时间/在车里)静默返回(不进入逃跑状态、不发事件，脚本在`flee_start`里才记状态所以不用回滚)；还在走向车的通勤/任务行程像`RequestWalk`那样先取消；
作废在途寻路、写`fleeFrom`、`currentRoom`置空(在路上)、`ACitizenElement::FleeFrom`推Flee指令，首次开始发`flee_start`(带`DescribeReturnAddress`在清指令/置空currentRoom之前取的要回到的房间)。`GetTransitPosition`现在把"没在走但不在任何房间"的市民也当在路上(逃跑结束后停在半路，新的导航从原地起算)。
`PlanFleeStart/PlanFleeNext`包`Map::StartPedestrianFlee/NextPedestrianFlee`；`IsFleeRangeExceeded`；`NotifyFleeEnded`清`fleeFrom`并发`flee_end`；关卡正在卸载(`bIsTearingDown`)时直接返回、不碰`citizen`(框架Actor的EndPlay先于市民Actor执行，人口这时已经释放，市民Actor销毁时清指令会走到这里)；`DescribeReturnAddress`给`flee_start`的destination；`ResumeFleeOnSpawn`读档恢复。

## 流式生成防重叠
流式生成(TickComponent扫描)市民前，若生成点和任一已实例化市民的距离(三维)小于2m(`kSpawnMinSeparation`=200uu)就跳过，并`Citizen::SetWalkInstantiable(false)`，这趟路后续不再实例化(Core推算到走完，下次开始走路重新抽)。只对走路中的市民判断，没在走路的直接生成、不看距离。读档恢复、`FindOrSpawnCitizenByName`等强制生成不受影响。

## 绿化区行走
- **去绿化区**：`RequestWalkToGreen(citizen, green, circle)`(`npc_navigate`的目的地不是房间时，`AForeverFrameworkActor`用`Map::LocateGreen`解析地址，没写圆序号=第0个圆)。
  不开车通勤(绿化里没有车位，进行中的任务/通勤被取代)，其余同`RequestWalk`。`RequestWalkInternal`/`ApplyWalkResult`/`FPendingWalkResult`都多带`greenDest/greenCircle`
  (房间目的地和绿化目的地二选一)；终点是圆内随机一点，在游戏线程用`ACitizenElement::ComputeGreenLandingSpot`取(自带随机作用域，Z取圆心节点高度)，
  线程池里用`Map::PlanPedestrianRouteToGreen`规划(图上走到圆心，再追加终点)。有Actor=`WalkToGreen`，没有=`Citizen::BeginWalkToGreen`(Core推算)，路径为空=直接`PlaceCitizenInGreen`。
- **走出绿化区**：市民`currentGreen`非空(含Actor站着的情况)时起点改成"当前位置→所在圆的圆心→导航图"(`PlanPedestrianRouteFromGreen`，或绿化到绿化用`PlanPedestrianRouteToGreen`从圆心起算)；
  `GetStandingFeet`取站立脚底位置(Actor在取Actor，否则取Core记录)。出发(`WalkTo/WalkToGreen`落地、`RegisterSkipWalk`)清`currentGreen`；`RequestFlee`也清。
- **到达**：Actor走完由`ACitizenController::EndCommand`回调`NotifyArrivedGreen`(`SetCurrentGreen`+记脚底位置+`ReportArrivalGreen`)；Core推算走完在流式扫描里`AdvanceWalk`返回true时`ReportArrivalGreen`；
  `ReportArrivalGreen`发`npc_arrive`，地址是`Green::GetCircleAddress(circle)`(`UForeverStoryFrameworkComponent::BroadcastNpcArrive`加了按地址字符串的重载)。
- **瞬移/跳时间**：`TeleportCitizenToGreen`(同`TeleportCitizen`：取消任务/通勤、作废在途寻路)；跳时间腿`FSkipWalk`也支持绿化目的地(`greenDest/greenCircle`，目的地是房间时为空)：
  `StartSkipWalk`按"房间→绿化 / 绿化→房间 / 绿化→绿化 / 重新规划"四种起点规划路径(终点圆内随机点，从圆心起算)，`CompleteSkipLegs`到达时`SetCurrentGreen`+位置落在路径终点+`ReportArrivalGreen`，
  `EndTimeSkip`没走完的腿按进度落成真实步行(`ApplyWalkResult`带绿化目的地)，`BeginTimeSkip`把在途的绿化行走也转成腿(拿不到剩余路径才直接到达)。
- **流式生成/销毁/存档**：`HandOffWalkToElement`/`HandBackCitizenToCore`/`SyncPositionsToCore`都认绿化目的地(`GetRemainingWaypoints`带绿化出参、`ACitizenElement::GetWalkGreen`)；
  所有市民的位置统一按脚底高度存(`Init`再补半个胶囊高，所以`HandOffWalkToElement`不用再抬)；存档时Actor还在走去绿化的，路径交给Core(`BeginWalkToGreen`)，路径取不到就临时记成"已站在圆里"，`RestoreAfterSave`撤掉。
- `DescribeReturnAddress`(flee_start的返回地址)在没有房间时给绿化圆地址；`AForeverFrameworkActor::DescribeLocation`落在绿化多边形内时返回圆地址/绿化地址。
