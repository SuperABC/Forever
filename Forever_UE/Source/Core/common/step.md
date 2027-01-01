# step

## 职责
世界按时间推进一步的唯一实现（`WorldStep::Step`）：电梯行程→地图→人口→社会→玩家服务→产业物流→每日经济链→政治→交通→剧情。UE 层 `AForeverFrameworkActor::StepWorld` 和各 CoreTest 套件调用同一份，保证测试跑的就是线上逻辑。

## 关键设计
- `WorldDomains` 持有 map/populace/society/industry/traffic/story/player/polit 八个域指针；未生成的域为空，对应步骤跳过。没有 player（世界时钟）时 `Step` 直接返回默认日报、不推进任何域。
- 每一步的实际顺序是：同步人口的当前年份→`Map::AdvanceElevators(deltaSeconds)`→`Map::Tick`→`TickPopulace`→`TickSociety`→`Society::TickPlayerServices`→`Economy::SyncIndustry`（倒闭企业的房间停业）→`Industry::Tick`→跨天时跑每日经济链→`Polit::Step`→`Traffic::Tick`→`Story::Tick`。政治每步都推进（不受 `crossedDay` 限制，党代会按小时级时间窗口走）；每日经济链只在 `crossedDay` 且产业/社会/地图/人口都存在时执行。
- 每日经济链的顺序是 `Economy::Daily`→`hooks.onDeparted`→`Traffic::FlushPendingVehicleRemovals`→`Demography::Daily`（自然死亡/出生/怀孕/配对结婚同居/成年搬出，见 `populace/demography.md`，整份报告交给 `hooks.onDemography`，也可由 `Step` 的 `demographyOut` 带回给调用方）→`Immigration::Daily`→`hooks.onImmigrated`。人口推进放在离城之后、迁入之前，使死亡和搬家腾出的房间当天就能住进迁入者。每日经济链的 `DailyReport` 返回给调用方；`economyRan` 只在真正跑了经济链时为 true。离城者的车在`Economy::Daily`里由`Emigration`登记为待删，UE在`onDeparted`拆完场景对象后，Step在这里统一删Core的`Vehicle`，防止保留原始`Vehicle*`的Actor/Controller悬空。
- Core 看不到 UE，UE 特有的部分通过 `WorldStepHooks` 注入：市民/组织的 Change 应用、离城/迁入/每日人口报告的处理、公交停站事件转发（`onTrafficTicked`，紧跟在 `Traffic::Tick` 后）、党代会通知转发（`onPoliticsTicked`，紧跟在 `Polit::Step` 后，UE 用 `Polit::ConsumeMeetingNotices` 取走）。测试程序不注入就等于忽略这些事件。
- 调用方负责先把 `Player` 时钟推进到本步时间并算好 `crossedDay`；`Step` 在开头同步人口的当前年份，让年龄相关逻辑当天就用新年龄。`Step` 最后一个参数是本步经过的时长：UE正常帧传`DeltaTime`，跳时间传这一段的`stepSeconds`，CoreTest直接传要模拟的秒数；因为电梯积分在Core里，不依赖UE楼的Tick，旧测试省略这个参数时为0。
- **开局第一步**：开局当天时钟刚设好，不会天然跨天，UE 层在新开局的第一帧把 `crossedDay` 强制传 true，当天的岗位/日程/组织计划、`self.age` 初值和整套日结都照跑一次（全城物流配货在产业那一步里，不跑第一天卡车没货可送）。读档的局不强制：计时器、库存、账目都在存档里，再跨一次天会重复日结、并立刻重跑已经过了的计划节点。
- **两个“玩家的人”**：`controlledCitizen` 是玩家正在操控的市民（UE 用 `GetControlledCitizen`，开车/坐公交时也算），只用于扣清醒度；`protectedCitizen` 是玩家所扮演的市民（UE 用 `GetPlayerCitizen`，比前者多一种：死亡后等复活期间），离城判定、人口推进、每日服务需求都跳过它，空时取 `controlledCitizen`。每步在 `TickSociety` 之后调 `Society::TickPlayerServices`，按经过的游戏秒数扣其各服务大类的百分数并写回需求值，跳时间走同一条路径。
- **强制睡觉**：`TickPopulace` 在 `Populace::Tick` 之后取 `ConsumeForcedSleepers()`（清醒度掉到 0、已经被强制睡下的市民）。只有被玩家操控的市民扣清醒度（`Populace::Tick` 收 `hooks.controlledCitizen`），所以名单里最多就他一个；世界跟着跳过这 `Citizen::kForcedSleepHours` 小时——Core 现场构造一条 `PlayerSleepChange`，交给 `hooks.onCitizenChanges` 由 UE 层执行跳时间。这条逻辑不经过脚本。
- **跳时间的步法**：`NextTimeSkipStop(now, target)` 给出下一站 = `kTimeSkipMaxStepHours`（1 小时）后、下一个 0 点、target 中最早的一个。0 点单独成站，保证每天的日结恰好跑一次；单步短于任何循环计时器的间隔。UE 的 `AForeverFrameworkActor::RunTimeSkipBudget` 和测试的按小时步进共用它。`TickPopulace`/`TickSociety` 单独暴露，供跳时间时在同一时刻反复 Tick 排空到期计时器；批数上限为 `kTimeSkipMaxDrainRounds`（256），UE 和 CoreTest 都用这个常量防死循环。
- **分段计时**：`hooks.profile`（`WorldStepProfile*`）非空时累加各域墙钟秒数（populace/society 含调用方应用 Change 的时间），并计 `Step`/`TickPopulace`/`TickSociety` 次数和每日经济链次数。UE 跳时间和 CoreTest 的 perform 套件用它。

## 依赖关系
- 依赖：Map、Populace、Society、Polit、Industry、Traffic、Story、Player 各域，`Economy`、`Demography`、`Immigration`、`RequestImplement`。
- 被谁用：`Source/Forever/Framework/ForeverFrameworkActor.cpp`、`Source/Test/Core`。
