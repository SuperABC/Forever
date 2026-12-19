# scheduler_mod.h / scheduler_mod.cpp

## 职责

`SchedulerMod`：每个市民挂一个的行为调度器定义，负责**下班之后**的行为。上班行为完全由`Citizen::GetJob()`负责(`Populace::Tick`驱动`Job::DailyPlan`/`ExecNode`)。

## 关键设计

- 结构和`JobMod`一致：`DailyPlan(currentTime, request)`生成今天的调度表，直接写进`this->plans`(节点名->今天触发的具体时间)；`ExecNode(node, request)`执行一个到期节点，直接`new Change*`写进`this->changes`(所有权留在这个mod实例身上，不转移给调用方)。这套调度机制和milestone/JSON完全独立，见`Core/society/job.md`"DailyPlan/ExecNode"一节。
- **`plans`/`changes`是mod实例自己的成员字段**：分配/写入/析构全程在同一侧，Core侧只读、不`delete`里面的`Change*`，和`BuildingMod::floors/singles/rows`同一个跨DLL安全模式。
- **`occupantName`**：当前绑定的市民姓名，由`Scheduler`在调用`DailyPlan`/`ExecNode`/`SelectService`前经`SetOccupantName`(同`JobMod`，见`common/mod.md`"跨DLL的内存")同步进来，mod只读，供构造需要知道"是谁"的`Change`使用，和`JobMod::occupantName`同一个用途。
- **`SelectService(category, options, wealth, assigned)`**(2026-12-16)：决定自己这个市民今天去哪一档买服务(吃饭：餐厅/路边摊/超市)。他今天在某个大类里真的要买东西时Core问一次，排在当天的`DailyPlan`之后，当天生效；每天重新问，不存档。
  - `options`：今天全城有供应的各个质量档(`ServiceOption`：这一档的最低单价、质量)，按质量从低到高；同一档有很多家时，具体去哪家仍由Core按各家份数分。`wealth`是他自己的资产(账户余额+存款+国债本金，分，可以为负)。`assigned`是Core已经按规则替他选好的下标(买得起的档里按质量加权随机，见`Core/society/economy.md`"选档")。
  - 返回要去的下标，默认原样返回`assigned`=不改；越界时Core打警告、按`assigned`。可以选买不起的档，钱照扣，账户会变负。选的档卖完了，Core先退到更低的档，再放宽到买得起的最高档(选的档更高就以它为准)。
  - 不会问：玩家正在操控的市民(他不自动买)、今天全城没有供应的大类、今天不用买。每天吃多少、预算怎么算归service mod，这里改不了。
  - 例：省钱的人总去最便宜的一档，`return 0;`；有钱(超过10万元)才去最好的，`return wealth > 10000000 ? (int)options.size() - 1 : assigned;`。
- **分给多少人**由注册时的几个static函数决定(权重`GetPower`、保底人数`GetCount`、保底条件`AcceptCitizen`)，见`scheduler_factory.md`。
- **`SetProperty()`两段式**：具体子类在这里填`scriptModName`/`milestoneNames`，不在构造函数里赋值。Script配置和`JobMod`/`OrganizationMod`同一套"mod自己声明意图，Core只读"的字段模式。
- `request`(`RequestHandle`)：向Core发起查询的句柄，同`JobMod::DailyPlan`，不需要这个能力可以忽略。

## 依赖关系

- 依赖：`common/mod.h`、`common/utility.h`(`Time`)、`common/handle.h`、`Change`(前向声明)。
- 被谁依赖：`scheduler_factory.h`创建它；`Core/populace/scheduler.h`消费它；具体实现在`Source/Basic/populace/scheduler_basic.*`。
