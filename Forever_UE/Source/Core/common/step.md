# step

## 职责
世界按时间推进一步(`WorldStep::Step`)的唯一实现：地图→人口→社会→政治(每步，不受crossedDay限制)→产业物流→每日经济链(含离城→人口推进→迁入)→交通→剧情。UE层`AForeverFrameworkActor::StepWorld`和自动化测试(`Source/Test/Core`的econ/save/perf套件)调用同一份，保证被测的就是线上跑的。

## 关键设计
- Core看不到UE，所以UE特有的部分通过`WorldStepHooks`注入：脚本Change的应用(`onCitizenChanges/onOrganizationChanges`)、离城/迁入市民的Actor处理、交通停站事件的转发(`onTrafficTicked`，夹在Traffic::Tick和Story::Tick之间，顺序与原StepWorld一致)、党代会开始/结束通知的转发(`onPoliticsTicked`，紧跟在`Polit::Step`之后；UE层用`Polit::ConsumeMeetingNotices`取走并发给党员脚本)。`WorldDomains::polit`为空(没有政治域)时整段跳过。测试程序不注入就等于忽略Change。
- 调用方负责先把`Player`时钟推进到本步时间并算好`crossedDay`；`Step`自己同步人口的当前年份。
- **开局第一步**：开局当天时钟刚设好，不会天然跨天，UE层在新开局的第一帧把`crossedDay`强制传true，当天的岗位/日程/组织计划、`self.age`的初值和整套日结都照跑一次(全城物流配货在工业那一步里，不跑第一天卡车没货可送)。读档的局不强制：计时器、库存、账目都在存档里，再跨一次天会把日结多跑一遍、把已经过了的计划节点立刻重跑。
- **人口推进**(2026-11-27)：跨天段里`Economy::Daily`(及`onDeparted`)之后、`Immigration::Daily`之前调`Demography::Daily`(自然死亡/出生/怀孕/配对结婚同居/成年搬出，见`populace/demography.md`)，整份报告交给`hooks.onDemography`；`Step`的可选参数`demographyOut`把报告带回给调用方(UE写日汇总日志、测试统计)。
- **两个"玩家的人"**：`controlledCitizen`=玩家正在操控的市民(UE用`GetControlledCitizen`，2026-12-15起开车/坐公交时也算，所以开车时清醒度照样往下掉)，只用于扣清醒度；`protectedCitizen`=玩家所扮演的市民(UE用`GetPlayerCitizen`，比前者多一种：死亡后等复活期间)，离城判定、人口推进、每天的服务需求都跳过他，空时取`controlledCitizen`。
- **玩家的服务状态**(2026-12-11)：每步在`TickSociety`之后调`Society::TickPlayerServices(protectedCitizen, now)`，按经过的游戏秒数扣他各服务大类的百分数并写回需求值，见`society/service.md`。跳时间走同一条路径。
- 经济链只在`crossedDay`且产业/社会/地图/人口都在时才跑。账本总和校验留给调用方(UE打日志，测试做断言)。
- `TickPopulace/TickSociety`单独暴露，跳时间"同一时刻反复Tick排空到期计时器"要用，批数上限`kTimeSkipMaxDrainRounds`(256)。
- **跳时间的步法**(2026-11-29)：`NextTimeSkipStop(now, target)`给出下一站=`kTimeSkipMaxStepHours`(1)小时后、下一个0点、target里最早的(0点单独成站，保证每天的每日体恰好跑一次；单步要短于任何循环计时器的间隔)。UE的`AForeverFrameworkActor::RunTimeSkipBudget`、CoreTest econ套件前3天的按小时步进、perform套件的`skip15`都调它，改步长只改这一处。
- **强制睡觉**(2026-11-26)：`TickPopulace`在`Populace::Tick`之后取`ConsumeForcedSleepers()`(清醒度掉到0、已经被强制睡下的市民)。
  只有玩家正在操控的市民扣清醒度(`Populace::Tick`收`hooks.controlledCitizen`)，所以名单里最多就他一个，世界要跟着跳过这16小时：Core现场构造一条`PlayerSleepChange("16")`交给`hooks.onCitizenChanges`，
  UE层执行它时跳时间。这条逻辑不经过任何脚本。

- **分段计时**(2026-11-27)：`hooks.profile`(`WorldStepProfile*`)非空时，各域耗时(墙钟秒)累加进去，populace/society含调用方应用Change的时间；还计Step/TickPopulace/TickSociety次数和跑了几次每日经济链。UE跳时间和CoreTest perform套件(`skip15.*`)用它。

## 依赖关系
- 依赖：Map/Populace/Society/Polit/Industry/Traffic/Story/Player各域、Economy、Immigration、RequestImplement。
- 被谁用：`Source/Forever/Framework/ForeverFrameworkActor.cpp`、`Source/Test/Core`。
