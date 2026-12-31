# VehicleCommandController.h / VehicleCommandController.cpp

(`VehicleController.md`是Controller体系总览，本文档是载具基类的完整说明。)

## 职责

`AVehicleCommandController`：**载具Controller基类**，线路车由载具蓝图指定的子类开(公交是`ABusController`)，"测试运行"、脚本`vehicle_navigate`和市民开车通勤用本类本身。维护指令列表+当前执行哪条(`TCommandQueue<FVehicleCommand>`)，用和玩家WASD完全一样的油门/刹车/转向输入(`AVehicleElement::SetDriveInput`)开车。

## 关键设计

- **指令**(`FVehicleCommand`)：`NavigateToNode`(从当前位置导航到某个节点——`vehicleNavGraph`节点id或公交站的`stationNode`，到了就结束)、`LoopNodes`(按`nodes`循环行驶，永不结束，直到`ClearCommands`/`StopNow`；到站由子类决定停靠/发事件)、`FollowPath`(沿给定折线开，不重新规划)。`bStartAtStop`/`startDwellSeconds`/`bFireEnterAtStart`/`bStopAlreadyEntered`服务"中途接管"(从Core时刻表交给物理、或`NavigateToNode`刚到站后接循环)，保证进站/出站事件成对、不重发；`legFromNode`指定中途接管第一腿的出发站，让Controller沿和Core时刻表同一条站间路线走。
- **路径跟随**：指令 -> Map规划的折线(Map单位x1000=UE单位) -> 以`cornerRadius`做拐角圆角 -> `pathSpacing`(250uu)重采样 -> 每点按曲率限速`v=sqrt(aLat/k)` -> 终点`v=0`并反向扫描刹车距离，得到"弯前/站前提前减速"的速度剖面(`profileAccel`限制过弯后的加速) -> 转向用Stanley式(航向误差+横向偏差修正)：航向参考取前方`lookaheadBase+lookaheadGain·v`处的路径切线，横向偏差用**前轴位置**(`AVehicleElement::GetFrontAxleLocation`)相对导航线计算，`crossTrackGain`为增益，除以前轮最大转角(`GetMaxSteerAngleDegrees`，取不到用40度)得到steer -> 油门/刹车对速度误差做P控制(`throttleKp`/`brakeKp`)，低于80uu/s不踩刹车(低速踩刹车在Chaos里是倒挡)；要停住且已很慢时拉手刹。到站判定：剩余距离<=`arriveDistance`且速度<`arriveSpeed`，或剩余<40uu，或终点附近(<800uu)几乎不动持续5秒(被前车/路口挡住时不算)。
- **路径投影**(`FPath::Project`/`ProjectConst`，共用`FindPathProjection`)：车的位置按**水平距离**投影到路径线段上，物理模式每帧在`cursor-3..cursor+40`的窗口里找。多层车库里上下两层的路线在水平面上会交叉/重叠，只看水平距离会投影到另一层的线段上，`pathS`直接跳过本层剩下的路，车就对着墙开。所以加了"同层优先"：水平最近的线段和位置的高差如果比另一条水平上差不多近(最多远`kLevelSwitchMargin`=300uu)的线段大出`kLevelGap`(100uu)以上，改用后者；找不到这样的线段就维持原结果。前提是路径z大致等于车实际所在的高度——layout里坡道顶端的车行节点要用`height`标到实际高度。
- **两种执行模式**：**物理**(真实Chaos驾驶)和**运动学**(不发输入，Controller自己积分速度沿同一条路径推进，关物理)。`UpdateExecMode`每帧问注入的范围判定，只有线路控制器通过`SetPhysicsRangeQuery`注入了它(`UForeverTrafficFrameworkComponent::IsWithinLinePhysicsRange`：离玩家水平140米进、160米出，带滞回)；私家车司机不注入，一直物理。指令/停站状态机两种模式共用，切换不丢状态。切物理时把车摆到路径上、抬高`kDropOnResumeUU`(20uu)并带上当前运动速度；切运动学保留速度并重置偏离修正。运动学离终点很近时给60uu/s最低蠕行，避免停在终点前。
- **控制权**：`drivenVehicle`是弱引用。玩家搭乘(`SetRideMode`)时Possess权在玩家手里，这里照样每帧发输入；玩家驾驶(非搭乘)时不发输入；玩家放手后车没有Controller了，下一帧自动重新Possess回来。
- **状态机**：`Idle`/`Driving`/`Dwelling`。`BeginDwell`/`DepartFromDwell`处理停靠；`QueryLoopProgress`返回循环进度(所在腿、已走比例、是否停靠中、停靠已过比例)，供交还Core时刻表时对齐进度。
- **`GetRemainingWaypoints`**：行驶中返回剩余路径(世界坐标，第一个点是车当前位置)，空闲/停靠中/没有有效路径返回false；倒车出库阶段返回`[当前位置, 倒车终点, 之后的点]`并给出`outReverseFirst=true`。交通组件交还Core、存档快照和路线调试都用它。
- 空闲(无指令)时原地保持：滑行中踩刹车，慢速后拉手刹；车被销毁则Controller自毁。`IsIdle()`=没有指令且状态是`Idle`。
- **司机的生命周期**：线路控制器随远近切换创建、销毁(见`ForeverTrafficFrameworkComponent.md`)；私家车司机在导航时由交通组件`GetOrCreateCarDriver`创建，开到地方、`IsIdle()`持续一小段时间后收回(销毁司机、车驻车)，下次导航再建。
- **子类钩子**：`OnStopEntered`/`OnStopLeft`/`GetDwellSeconds`，公交在`ABusController`里实现；外面拼指令需要停靠时长时用公开的`GetStopDwellSeconds`。哪种载具用哪个子类由载具蓝图的`lineControllerClass`指定。
- 可调参数(UE单位cm)都是`UPROPERTY(EditAnywhere)`：`maxSpeed`/`maxLateralAccel`(弯道限速，防侧翻关键)/`maxBrakeDecel`/`maxAccel`/`arriveDistance`/`arriveSpeed`等。

## 偏离修正

急弯/掉头时导航线的转弯半径比车的最小转弯半径小，车转不过来会冲出导航线撞树撞墙。物理行驶时(`TickDrivingPhysics`里，到站/卡住判定之后、算转向之前)调 `TickDeviationRecovery`：

- **检测**：每 `deviationCheckInterval`(0.25s) 用 `MeasureDeviation` 量一次：前轴离导航线的水平距离、车头和导航线切线的夹角。为了掉头时不投影到折返的另一条腿上，只在 `cursor-3` 到 `pathS+两倍车身半长+600` 这一段路径里投影。距离 > `deviationMaxDistance`(400) 或夹角 > `deviationMaxAngle`(70°) 就进入修正。被前车/路口挡着要停(`bTrafficStopping`)时、离终点不到一个车身长时不检测(终点交给到站判定)。
- **修正**：还在往前滑先刹停；然后按 `recoverSpeed`(200) 倒车(Chaos 刹车输入=倒挡油门)，方向打成"往前开要打的方向"的反方向，于是车头往瞄点那边转——瞄点是导航线上前轴投影点再往前一个车身长(至少 400)。
- **结束**：车头对准瞄点(夹角 ≤ `recoverResumeAngle` 15°)、倒够 `recoverMaxDistance`(500)、超过 8 秒、或倒车时退不动 1 秒(撞到后面的东西)，就恢复正常前进。之后进入宽限期：开出 `recoverGraceDistance`(300) 或 3 秒后才重新检测；还偏就再倒一次，相当于多点掉头。
- 倒出车位(`FinishReversing`)后也先给一个宽限期，因为那时车头和导航线本来就差很多。
- 换路径(`BuildPath`)、切运动学时清掉修正状态；运动学严格沿路径走，不做修正。`bEnableDeviationRecovery=false` 整个关掉。
- 倒车时不看身后的障碍，靠"退不动 1 秒就放弃"兜底。
- **卡住脱困**：车头对着路撞上树/墙/路边的东西时不偏离导航线，上面的检测不会触发。`TickDrivingPhysics` 里另算：目标速度 > 150(想往前开，排队蠕行/站前减速不算)、没被前车/路口/障碍要求停、车速 < 30 持续 `blockedRecoverSeconds`(4s)，就用同一套修正倒车(`BeginRecovery(true)`，打一条 Log)；这种修正先至少倒 `blockedReverseDistance`(300)再看车头对没对准瞄点，其余结束条件同上，还卡就再来一次。离终点不到一个车身长不算(交给到站判定)。车翻了倒不出来：线路车等玩家走远、交通组件切回运动学后按时刻表摆回去；其它车靠交通组件的脱困计时交还 Core。

## 导航结束回调

`SetNavigateFinishedCallback(f(controller,node,bArrived))`：`NavigateToNode`/`FollowPath`到达或规划失败时，在指令已出队、回到Idle之后调用（回调里可以直接`PushCommand`）；`LoopNodes`不回调。`UForeverTrafficFrameworkComponent`用它发`vehicle_arrive`。

## 有序通行（跟车 + 路口请求）

每帧在 `TickDrivingPhysics`/`TickDrivingKinematic` 里调 `ComputeTrafficLimit`(物理行驶时每 2 帧算一次、按 Actor 编号错开，另一帧沿用上次的限速和"要停")，目标速度 = `min(速度剖面, 跟车限速, 障碍限速, 停止线限速)`；`bEnableTraffic=false` 整个关掉。

- **前车**：`FindLeader` 遍历 `UForeverTrafficFrameworkComponent::GetDrivers()`（Controller在`Setup`时登记的全部被驱动车辆），把对方车心投影到**我的路径**上，横向在 `pathHalfWidth` 内且在前方、高差<`kSameLevelMaxDz`(200，小于地下车库层高350) 的最近一辆就是前车（和车道/边无关，所以同车道排队、汇入、路口里交叉都覆盖）。用 Krauss 安全速度 `v=-bT+sqrt((bT)²+vl²+2b·gap)`（b=0.8×`maxBrakeDecel`，T=`followTimeGap`，gap 扣掉 `standstillGap`）。对方速度取沿我行进方向的分量（≥0）。
- **障碍**：`ScanObstacles` 按交通时钟每 0.1s 沿路径向前每 250uu 做一个半径 170 的 `ECC_Pawn`+`ECC_Vehicle` 球形 overlap（忽略自己和已登记车辆；注意本项目 Pawn 预设忽略 Visibility，必须用对象类型），找到行人/玩家/无人驾驶车就当作前车并入 Krauss。人的胶囊对载具通道是 Overlap（车不会被挡），`AVehicleElement::PushNearbyCharacters` 只是最后兜底，所以靠这个扫描提前减速。路口里车不等行人(Core `junction.md`"车和人互不等待"，路口通行表不管横道上的人)，过横道让人也全靠它。被障碍要求停住时拉手刹原地等，不累计"卡住脱困"的计时，所以等多久都不会倒车；人和车相向顶上时由行人绕开（`CitizenController.md`"绕开停着的车"）。
- **路口**：`PlanAndFollow` 把 `Map::VehicleRoutePlan::edges` 里属于 `JunctionTraffic` 的连线转成 `FPath::junctions`（`FJunctionMarker`，弧长区间靠把规划折线端点投影到建好的路径上得到）。进入视距（刹停距离+速度×请求间隔+`junctionRequestMargin`）且是队头（我和入口之间没有前车）后，每 `junctionRequestInterval`（交通时钟秒）`Request` 一次；放行后继续请求续租，车尾出了连线终点 `Leave`；没放行就在入口前 `stopLineMargin` 处按 `sqrt(2·b·距离)` 限速停住。车头已经压进连线就当作持有，不再退回。出口检查把连线终点之后第一辆前车的车尾距离（地图单位）作为 `exitFree` 传给路口。
- **红绿灯**：不用另外处理。红灯/黄灯时 `JunctionTraffic::Request` 拒绝新请求，车就和"路口没放行"一样停在 `stopLineMargin` 处；已经放行的车续租照常，黄灯时开过去。
- **对速度合成的影响**：物理模式限速到 <30 且速度低于 `kHandbrakeSpeed`(80) 时松刹车拉手刹原地等；卡住计时在被前车/路口挡住时不累加；运动学的 60uu 最小蠕行在限速<60 时关闭。最近一帧是否被挡着要停（`bTrafficStoppingNow`）由 `IsTrafficStopping()` 给交通组件的脱困计时用。
- **清理**：`ClearCommands`/`FinishCommand`/重新规划/`EndPlay` 都会 `ReleaseJunctions` 对所有请求过的连线 `Leave`；租约（1s）兜底。
- **范围**：所有Controller驱动的车(公交、测试运行车、脚本/通勤导航的私家车)都在登记表里，车辆登记表本身没有数量上限；交通组件用`maxMovingVehicles`限制同时生成的"行进中"物理车Actor数。停在路中的车（含停靠的公交）会挡住后车，不会变道超车。

## 依赖关系

- 依赖：`TCommandQueue`、`AVehicleElement`、`UForeverTrafficFrameworkComponent`、`Core/map/map.h`(导航图)。
- 被谁依赖：`ABusController`继承它；`UForeverTrafficFrameworkComponent`创建和驱动。

## 倒车出库与FollowPath

- `PlanAndFollow`起点车停在车位里(`Vehicle::GetParkingSlot()`)时用`PlanVehicleRouteFromSlot`，规划成功`ReleaseSlot`并清当前房间；`plan.reverseFirstSegment`为真时`FollowPoints`进入**倒车阶段**
  (`bReversing`，此时`path`无效、`state==Driving`)，倒完再`FinishReversing`用`afterReverseRaw`建正常路径继续(`afterReverseSpans`保留路口区间)。
- **倒车阶段**(`TickReversing`)：直线退到`reverseTarget`，车头保持`reverseYaw`。运动学：按`kReverseSpeed`(250uu/s)+刹停曲线直接摆位置；
  物理：Chaos"倒车当刹车"——`SetDriveInput(0, brake, steer)`的刹车输入在低速/倒车时就是倒挡油门，倒车时打方向效果相反所以转向取负，横向偏差用≤20°小角度修正；
  退不动超过`kStuckSeconds`或剩余<40uu就放弃剩余倒车直接前进。物理↔运动学切换时`reverseTravelled`按位置重新投影。倒车阶段不做跟车/路口请求。
- **`FollowPath`指令**(`FVehicleCommand::MakeFollowPath(node, waypoints, bReverseFirst)`)：沿给定折线开，不重新规划；Core推算的车(行驶中/倒车出库途中)被流式生成、读档恢复行驶中的车时用。折线不带连线信息，开始时用`JunctionTraffic::FindVehicleSpans`按路口连线的起终锚点在点列里找出经过的路口，转成`FEdgeSpan`，所以这些车也参与路口调度和红绿灯。到达后和`NavigateToNode`一样回调`navigateFinished`。
- `GetRemainingWaypoints(out, &bReverseFirst)`：倒车阶段返回[当前位置, 倒车终点, 之后的点]且`bReverseFirst=true`，交还Core时保留倒车标志。

- **圆角的`d`必须夹紧**：`d=R·tan(θ/2)`在θ→180°(路径顶点处原路折返，死胡同掉头边引入后会出现)时爆炸，float下θ恰为π还会算成很大的负数，把圆角控制点推到几百亿uu外，`BuildPath`细分上亿段卡死游戏线程。现在半角限制在85°内并把`d`夹到[0, 相邻两段各一半]；`BuildPath`发现圆角输入异常或单段细分>5000段会打Error并放弃，`PlanAndFollow`发现规划点非有限/离谱量级也会打现场并放弃。
