# route.h / route.cpp

## 职责

`Route`：一类线路的实体，独占持有一个 `RouteMod` 实例（照抄 `Vehicle`/`Job` 持有 mod 的模式）。流程：

1. `Build()` 收集 `stationType` 匹配的 `Station`，把端口快照交给 `mod->LayoutRoute()` 得到 `externs`/`links`/`lines`（`route_mod.md`）；instantiate 线路再调 `BuildTrack`；
2. `Assemble()` 建**寻路图**，按每条线路的停靠顺序寻路，**预算好**每条线路的运动学（`RouteLine`）；不可达的线路写日志后丢弃；
3. `Update()` 只读预算好的 `RouteLine` 驱动载具，运行时不再碰寻路图。

Core 对站/线的类型完全不关心，也不计算任何连线几何：几何全来自站点 mod（站内连线）和路线 mod（站间连线）。

## 两种线路

- **非路网线路（火车/飞机）**：几何来自 mod，走下面的寻路图。
- **路网线路（`useRoadnet`，公交）**：mod 只给停靠顺序（每站 stop 0）。每个 run 用 `Station::EnsureRoadLink` + `Map::FindVehiclePath`（含**同车道特例**：两站在同一段原车道上且起点在上游时，直接用两个 `stationNode` 间的直线弦，不绕一圈路径搜索）拼 `TrackPath`，借用路网 `Connection`（`owned=false`）。不动态改路网。不建 Core 寻路图。

## 数据结构

- **`TrackPath`**：一条路径=按行驶顺序首尾相接的 `Connection` 链 + 每段长度 + 总长；`segments` 是 mod 给的几何值（存档/UE 铺轨用，借用路网的链为空）；`owned` 标记 `connections` 是不是自己 `new` 的（析构负责 `delete`）。站内连线、站间连线、公交借用的路网车道都是它，`shared_ptr` 共享。`Evaluate(arc)` 按弧长取点/偏航/俯仰。
- **寻路图（`graphNodes`/`graphEdges`，每个 Route 一份，建完保留）**：节点=站点端口 `(station,kind,index)` 或 extern（按下标）；边=站内连线（`EDGE_STATION_IN` 进站口→停靠位、`EDGE_STATION_OUT` 停靠位→出站口；进站口→出站口的直通连线 2026-12-21 起不再支持，`Assemble` 打警告跳过）+ 站间连线（`EDGE_LINK`，带 `withinStation`）；边权=长度。保留图是为将来可能的动态增加线路，线路数据本身不依赖它。`trackPaths` 是图里全部路径（已去重，UE 铺轨/画图用）。
- **`RouteLine`**（每条线路一份，独立于图）：`runs` + `period`（一圈总时长，含每站 `dwellSeconds`）。`RouteRun`：起点/终点 `Station*`+停靠位下标、`pieces`（`RoutePiece{path,length,speedCap}`）、总长、`phases`（运动学相位表）、`travelTime`。

## 规划（`PlanGraphLine`）

线路里的每个 entry 是一个**必经点**：站 entry 固定为该站第 `stopIndex` 个停靠位节点（停靠），extern entry 固定为该 extern 节点（不停）。线路按停靠 entry 切成 run；相邻 entry 之间用 Dijkstra 求最短路（含首尾相接）。**过站不停直接经过停靠位**(2026-12-21，原来走站内直通连线)：除起点/终点外，停靠位只能从同下标的进站口进来、往同下标的出站口出去(`FindGraphPath`)，正好是原来直通线覆盖的路径；而且只经过这条线路的线路条目里停靠过的下标(`lineStopIndices`，火车是 0/1)，所以车站里别的停靠位(存车线，2/3)线路永远走不进去。整圈只有一个停靠位（起点=终点）时必须真的离开再回来。站名/停靠位下标/extern 名不存在或不可达时 `debugf` 说明原因，整条线路丢弃（"静默丢弃"：只写日志，不影响其它线路）。

## 速度与运动学

- **速度分类**：run 起止同站，且途经的站间连线全是 `withinStation` → 整段上限 `sameStationSpeed`；否则 `normalSpeed`，且过站不停时经过的那个停靠位前后两段(进站、出站)上限降到 `min(base, passSpeed)`。extern 不限速、不停（run 内的途经点）。
- **预算（`ComputeRunPhases`）**：加速度 `a = normalSpeed / (easeSeconds*120)`（游戏秒）。run 两端速度 0；相邻 piece 的边界速度取两侧上限较小者，再按 `v²≤v0²+2aL` 前向/后向收紧，每个 piece 内得到 加速→匀速→减速 相位（`RunPhase{t0,s0,v0,acc,duration}`，`s=s0+v0·dt+½a·dt²`）。run 短到来不及加速到上限时自动变成三角形速度曲线（峰值低于上限，这时一圈时间会比 `长度/限速` 长，调 `easeSeconds` 控制）。
- **求值**：`RunArcAtTime`（二分取相位）→ 按 piece 累计长度定位 → `TrackPath::Evaluate`。反向 `RunTimeAtArc`（解二次方程）供 `SyncVehicleProgress` 把实车的路程进度换回时刻表时间。

## Update / 停站事件

- `Update(elapsedSeconds)`：`elapsedSeconds` 是累计的 `double` 游戏秒，每辆车 `localTime = (elapsedSeconds + 均分相位 + phaseAdjust) mod period`（取模后的圈内时间才转 `float`），逐 run 累减"行驶耗时+停靠耗时"，落在行驶区间用 `EvaluateRun`，落在停靠区间停在该 run 终点并把俯仰置 0，停靠事件报 `run.toStation`。俯仰角只在行驶时、`instantiate` 或 `tiltAlongPath` 的线路才非零。非路网线路在正常帧间隔还会排队、改写 `phaseAdjust`（见"排队"）并先推进有轨载具；物理接管的车辆跳过。路网线路只按时刻表摆位。
- 停站/离站边沿检测：和 `lastStopStation` 比较，在→不在=leaving，不在→在=entering，A→B=先 A leaving 再 B entering；`ConsumeStopEvents()` 取走；读档后 `SilenceInitialStopEvents()` 让第一次 Update 只记状态不发事件。Core 不碰 script，由 `AForeverFrameworkActor::Tick` 转发为 `enter_stop`/`leave_stop`。
- **每条线路的车辆数**：`RouteLine::vehicleCount`(`Assemble` 从 `mod->lineVehicleCounts[线路下标]` 填，没给就是 -1)；`GetLineVehicleCount(lineIdx)` 取它：负数(mod 没指定)按 1 辆，**0 = 这条线不投放载具**(2026-12-21，编辑器里线路环的"计划车辆数"填 0)。`Traffic::InitTransitVehicles` 按它给每条线路创建车。不存档(读档时车辆按名字恢复)。
- `Vehicle::IsPhysicsDriven()` 为真时 `Update` 跳过该车，时刻表相位照常累计。

## 排队(非路网线路，2026-12-21)

线路车之间、线路车和有轨载具之间不能重叠，前面被占就等。占用表、有轨载具见 `rail.md`。
- `Update` 在正常帧间隔(0 < 一步 ≤ 30 游戏秒)里排队；一步太长或时间没往前走时不排队，占用表清空重来，车照时刻表摆。默认全局流速 `time_flow_ratio=1.0`（1 真实秒=1 游戏分钟）下正常帧的步长远小于 30 游戏秒；流速调得太高或帧卡顿使单步超过 30 游戏秒时，排队只跳过当帧，线路车会重叠/穿过前车。跳时间也走这个不排队分支，期间线路车穿过是允许的。
- 先推进有轨载具(`UpdateRailVehicles`)，再逐辆线路车 `AdvanceLineVehicle`：
  - 按上一帧的时刻表位置占车身下的格子，沿这一帧要走的 run 往前预约(制动距离+一节车厢，最远到 run 终点)。
  - 被占：按刹车距离提前减速、停在占用格子前 `kRailStopMargin`(0.2)；起步时速度按加速度慢慢加(记在 `lineSpeed`)，停过之后不会一下子恢复成时刻表的速度。新开局第一次正常排队时按当前时刻表位置的瞬时速度起步(停站中为0)；`lineSpeed` 随存档恢复，读档后不会从0重新加速。
  - 实际走到的弧长比时刻表少，就把 `phaseAdjust` 往回拨到"正好走到那里"的时刻(还没起步就停在停站的最后一刻，车门不关)。`phaseAdjust<0` 就是晚点(`GetDelaySeconds`)。
- **晚点追回**：停站停满 `dwellSeconds/3`(`kMinDwellRatio`)后，把剩下的停站时间直接跳过，最多跳到不晚点为止；车是停着的，看不出跳。不瞬移时刻表。
- 线路车之间也排队：两条线路经过同一站、共用一根轨道时，谁先预约到谁先走。
- 停站事件、`QueryVehicleState`、`SyncVehicleProgress` 都按加了修正量之后的时间算。路网线路(公交)和切到物理的车不排队。
- `phaseAdjust`、`lineSpeed` 随存档。上一帧的挡车名单不存档；跳时间/超长步时不重新排队，但最近一次正常排队时已经挡住线路车的无人有轨载具继续累计 `blockingSeconds`，满两小时即送回车位，不要求跳时间期间也避免线路车穿过它。

## 有轨载具(2026-12-21)

`TryAttachRailVehicle`/`AddRailVehicle`/`RemoveRailVehicle`/`GetRailVehicles`/`PlaceRailVehicle`/`ConsumeRailDispatches`，规则见 `rail.md`。轨道网络和占用表在 `Assemble` 末尾按 `trackPaths` 建(`trackPathFrom/To` 记每条路径两端的图节点)。

**多节车厢**(2026-12-18)：车型有`transitCars`时，每节(含车头)的前后两端都落在线路上，车身是两端之间的弦(2026-12-20，以前是中心落在线路上、朝向取切线，弯道上两端会甩出轨道)。`DriveVehicle`按车头中心在整条线路(一圈，runs首尾相接)上的弧长，从车头前端往后每隔`transitCarSpacing`用`EvaluateLineArc`取一个端点，上一节的后端就是下一节的前端(N节取N+1个点；跨run接缝、绕回一圈起点都行)；中心=两端中点，朝向/俯仰=弦的方向(俯仰规则同单节车)，车头写`SetTransform`、后面的写`Vehicle::SetCarPose`。两端重合(原路折回)时退回中点的切线。试过"朝向取切线、中心按曲率横移"，接缝和端头掉头处曲率突变，车厢会横跳，弃用。`CoreTest --suite transit`逐节核对。停站时车头停在停靠位，后面的车厢在进站那一段上。

## 物理接管支持

- `QueryVehicleState`：线路下标、`legIndex`（run 下标）、是否停靠、剩余停靠（真实秒）、巡航速度（`normalSpeed*gameSecondsPerRealSecond`，缓动段不精确，仅供给物理车初速度）。时刻表按游戏秒算，这两个真实秒的量按调用方传入的实际倍率（`60*time_flow_ratio`，全局设置字典里的值）换算，不假定倍率是多少。
- `GetLineStopNodeIds(line)`：每个 run 起点站的 `stationNode` id（Map 辅助导航节点），顺序即行驶顺序；任何一站没有 road link 返回空。
- `ResetStopState(vehicle)`：物理段交还时刻表时忘掉停靠状态。
- `RemoveVehicle(vehicle)`：车要被销毁时由`Traffic::DetachVehicle`调。把它从线路的车辆列表、停靠状态、相位修正、还没取走的进站/离站事件里都拿掉，线路里不留它的指针。同一条线路上剩下的车按新的数量重新均匀排开(相位是按"第几辆/共几辆"算的)，所以拿掉一辆后其余的车位置会跳一下。
- `SyncVehicleProgress(vehicle, legIndex, legFraction, dwelling, dwellFraction)`：给这辆车记一个相位修正量 `phaseAdjust`（游戏秒，随存档），使"现在"对应的时刻表时间等于实车的路程进度（`legFraction` 是路程比例，经 `RunTimeAtArc` 换成时间）。UE 侧在 `HandoffToKinematic` 里、`ClearCommands` 之前用 `QueryLoopProgress` 取进度调用。

## 实例化线路（火车铺轨）

`mod->instantiate && !useRoadnet` 的线路，`Build()` 在 `LayoutRoute` 之后、建图之前调 `mod->BuildTrack()`（地形回调绑 `Map::GetTerrainRef/GetWater/SampleHeight`），把 `hatches`/`terrainFits` 转发给 `Map::AddHatch`/`ApplyTerrainFits`（烘焙进地形，所以 `Traffic` 必须在地形网格生成之前构建），`demolitions` 交给 `Map::DemolishAlongStrips`（`keep` = 建筑有 `stationMod`），见 `map.md`"拆除"。这些发生在存档之前，读档不重跑——读档用存档里的最终 `links` 几何走 `Assemble()`。

### 桥墩（`PlacePiers`）

选位算法和`Pier`结构已抽到`Core/map/pier.{h,cpp}`（公路桥共用，见`map/pier.md`），下面是火车这边的用法。

mod 在 `BuildTrack` 里用 `AddPier(mesh, chains, defaultSpacing, minSpacing, radius)` 提交 `PierRequest`(链=一根轨道的 `Connection` 序列，按值存)，`Traffic::InitRoutes` 在每条 `Route::Build` 之后调 `Route::PlacePiers(map, 已建好的 route 列表)` 选位，结果存进 `Route::piers`(`Pier{x,y,topZ,radius,mesh}`，随 traffic 存档，读档不重跑)。
- **选位**：每条链链首视为已有支撑，`s` 从 0 起；剩余长度 ≤ 默认墩距时收尾。每根墩先试默认墩距，会碰到障碍就每次缩短 `PIER_SPACING_STEP`(0.5=5m)直到最短墩距；都不行再从默认墩距每次加长 0.5 试，直到超出链尾(找不到就停止这条链)。
- **障碍**：路网每条路(半宽=`Road::GetTotalWidth()/2`)，加所有 `instantiate && !useRoadnet` 的 route 轨道(半宽=`trackWidth/2`，本 route 里中点离请求链不到 `trackWidth/2` 的 connection 排除——请求链是中轴线，两根铁轨就在它两侧，不排除会挡住每一根墩)。只看 xy(暂不考虑多层桥)，不判建筑，水面不影响。**限制**：后建的 route 避让先建的，先建的不会为后建的让位；本 route 之后新建的路网/建筑也不再检查。
- **放不放**：候选点 `topZ - SampleHeight < PIER_MIN_HEIGHT`(0.05=0.5m，贴地/隧道内/过山抬升段)不放墩，但 `s` 照样前进(此时不做障碍检测)。
- **墩底不存**：UE 画时取当时地形，所以地形贴合后高度变了也对得上；水面不影响，贴水底。

## 依赖关系

- 依赖：`Core/map/map.h`、`Core/traffic/station.h`、`Core/traffic/vehicle.h`、`traffic/route_mod.h`/`route_factory.h`。
- 被谁依赖：`Core/traffic/traffic.cpp`（`InitRoutes`/`InitTransitVehicles`/`Tick`）、`traffic.cpp`、`Forever/Framework/ForeverTrafficFrameworkComponent.cpp`（调试线/铺轨/公交物理接管）、`Forever/UI/MapWidget.cpp`。

## 手动线路（2026-11-23）

`Route::Build` 在 `LayoutRoute` 之前把 `map->GetTransit()` 通过 `RouteMod::SetManualTransit` 交给 mod（只读指针），`BuildTrack` 之后以空指针撤销；每个 `RouteStationInfo` 带 `presetIndex`（`Map::GetPresetIndexOfBuilding(station->GetBuilding())`，非预设建筑=-1）。mod 带 `--skip` 时据此从线路环找站，规划见 `route_mod.md`"手动线路"。Core 的规划没有为手动线路单开分支：extern 途经点和停靠都走同一套 `PlanGraphLine`；过站不停是经过同下标的进站口->停靠位->出站口，不再有站内直通边（见"规划"）。

## 线路显示名(2026-12-21)

`Route::lineDisplays`(和 `mod->lines` 一一对应)：`Build` 在 `LayoutRoute` 之后从 `mod->lineDisplays` 拷到 Core 自己的堆上，`Assemble` 填进 `RouteLine::display`。存档时跟在每条线路的条目后面写一个字符串，读档直接读回(不经过 mod)。
