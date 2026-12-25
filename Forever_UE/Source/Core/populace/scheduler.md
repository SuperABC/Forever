# scheduler.h / scheduler.cpp

## 职责

`Scheduler`：每个市民独占持有一个的行为调度器（`Citizen::GetScheduler()`），负责
citizen**下班之后**的行为。市民上班的行为由`Citizen::GetJob()`负责
（`Populace::Tick`驱动`Job::DailyPlan`/`ExecNode`，见`job.md`）。结构上是
`Core/society/job.h`的照抄，只是所有权归属和分配时机不同（见下）。`SchedulerBasic::
DailyPlan`留空，不产出任何调度节点，和`EmptyJob::DailyPlan`同一个"占位，不产生
任何调度"做法。

## 关键设计

### 和`Job`的差异：所有权归属+分配时机

`Job`由`Organization`持有所有权，构造时不一定已经绑定occupant。`Scheduler`没有
类似"组织"这样的自然归属者——最自然的归属就是它服务的那个市民自己：

- **`Citizen`自己独占持有`Scheduler*`**（不是`Populace`/某个"SchedulerOrganization"），
  `Citizen`因此有一个真正的析构函数`~Citizen() { delete scheduler; }`，见
  `citizen.md`。
- **`Scheduler`从`new`出来那一刻就唯一绑定一个`Citizen`**，构造函数直接收
  `Citizen* citizen`参数，不需要`Job`那样的`SetOccupant`事后绑定——`citizen`只是
  一个不持有所有权的裸指针，供`DailyPlan`/`ExecNode`/`SelectService`前经`SetOccupantName`同步`occupantName`用(虚函数，见`Dependence/common/mod.md`"跨DLL的内存")（和`Job::
  occupant`用途一样，只是`Job`是先有Job后有occupant，`Scheduler`是先有citizen后
  有Scheduler）。
- **分配时机**：`Populace::AssignSchedulers()`在`GenerateCitizens(target)`跑完、
  `citizens`列表已经就绪之后调用一次，`Populace::Init()`结尾统一编排，见
  `populace.md`"AssignSchedulers"一节。

### 加权随机分配

对所有已注册的Scheduler类型累加权重建CDF，对每个citizen roll一个随机数选中一个
类型、`new`一个`Scheduler`实例。权重接口是`OrganizationFactory`同款的
`RegisterOrganization(id, creator, deleter, PowerFunc power)`+`GetPower(id)`
单个查询（`Source/Dependence/society/organization_factory.h`），`Society::Init`
已经在用这个接口跑同一套"建CDF、roll随机数选中"逻辑。`SchedulerFactory`照这个
写法补齐`PowerFunc`/`GetPower`，`Populace::AssignSchedulers()`的CDF算法和
`Society::Init`是同一套写法，见`populace.md`。

`SchedulerBasic::GetPower()`返回`1.f`。`PickSchedulerId`把`GetPower`夹到[0,1]后建CDF；
全部类型的权重都是0时退化成均匀随机（并先排除声明了保底人数的类型）。当前
`config.json`的`"scheduler_mods"`启用`scheduler_basic`和`scheduler_sample`，两者的
`GetPower()`都是`1.f`，所以剩下的人约各分到一半。

### 保底人数（2026-12-16）

mod可以声明"开局先保证N个人分到我"(`SchedulerFactory::GetCount`/`AcceptCitizen`)，和权重互不影响：权重0=恰好N个，权重>0=至少N个，
规则见`Dependence/populace/scheduler_factory.md`，实现见`populace.md`"AssignSchedulers"。不用额外存档：每个市民是哪个scheduler本来就存了，保底只在开局做一次。

### 选档`SelectService`（2026-12-16）

`Economy::RunServices`替一个市民选好去哪一档买之后，经`Scheduler::SelectService`问他的mod要不要改。返回值在这里检查，越界打警告、按Core选的。
Core的随机数先抽好再问，所以mod改不改都不影响随机流。接口见`Dependence/populace/scheduler_mod.md`，选档规则见`Core/society/economy.md`。

### Script配置：和`JobMod`/`OrganizationMod`同一个模式

`SchedulerMod`有`scriptModName`/`milestoneNames`两个普通成员字段（默认都
为空），具体子类在`SetProperty()`里填，`Scheduler`的构造函数先调`mod->SetProperty()`，
再据此用`MakeScript`建`Script`，和`Job`/`Organization`同一套模式，
见`job.md`"Script配置"一节。`SchedulerBasic::SetProperty()`不指定`scriptModName`，设
`milestoneNames = { "schedule_empty", "citizen_common" }`——`Resource/Story/schedule_empty.script`
是一个空的`{"milestones": []}`，纯粹是为了让"Mod指定Script类和script脚本文件"
这条约定在Scheduler这个concept上也有一个可以指向的真实文件，不代表要跑通任何
milestone内容；`citizen_common`见下节。`script->SetValue("name", ...)`填的是`citizen->GetName()`（不是
`mod->GetName()`）——`Scheduler`从构造起就唯一绑定一个citizen，直接用citizen自己
的名字给`$self.name`更贴切，和`Job`用`mod->GetName()`（因为一个Job类型可能有多个
实例，需要mod自己的计数器区分）语义不同。

### `Populace::Tick`里独立的第二套timer

和`Job`（`jobTimerSet`）、`Organization`（`organizationTimerSet`，在
`Society::Tick`里）平行的独立timer——`schedulerTimerSet`，放在
`Populace::Tick`里（`Scheduler`和`Job`一样挂在`Citizen`身上，`Populace`本来就要
遍历所有citizen），结构、每帧处理上限（`kMaxSchedulerTimersPerTick`）、驱动方式
（`crossedDay`时生成今天的调度表、每帧弹出到期节点执行）都和`jobTimerSet`那一段
逐字照抄，只是换成`citizen->GetScheduler()`，共用同一个`onActions`回调——回调
签名本来就是通用的`(Citizen*, const vector<Change*>&)`，不关心Change是Job产的
还是Scheduler产的，最终都统一走`AForeverFrameworkActor::ApplyChange`消费，见
`ForeverFrameworkActor.md`。

## 依赖关系

- 依赖：`Dependence/populace/scheduler_mod.h`/`scheduler_factory.h`
  （`SchedulerMod`/`SchedulerFactory`）、`Core/story/script.h`/
  `story/script_factory.h`（`Script`）、`common/config.h`
  （`Config::GetScriptPath()`）、`Core/populace/citizen.h`
  （`Citizen::GetName()`）。
- 被谁依赖：`Citizen`（持有所有权，`~Citizen()`里delete）、
  `Populace::AssignSchedulers()`（构造时`new Scheduler(...)`）、
  `Populace::Tick`（驱动调度）。

## 公共脚本 citizen_common（2026-11-19）
`Resource/Story/citizen_common.script`是所有市民共用的基础事件响应(里程碑名`common_`前缀，避免同名覆盖)：`common_injured`(逃离攻击者)、`common_flee_start`(记要回到的房间)、`common_flee_end`(导航回去)、`common_decease`(清状态)、`common_meeting_start/end`(党代会去/回会议室，见`polit.md`)、`common_grant_car`(game_start给成年市民50%概率发一辆car)。
Scheduler mod在`SetProperty`里把`"citizen_common"`加进`milestoneNames`即可(`SchedulerBasic`已加)，自己独立的逻辑照常写在自己的脚本里。

## 基础属性（2026-12-22）

`Scheduler::SetCitizen()`：市民的性别、生日已定时调mod的`SetCitizen(female, born)`，让它按性别年龄填属性；调之前切到这个mod实例的随机流(`RandomScope`，mod在里面可以`GetRandom`)并同步`occupantName`。只在新建市民时由`Populace::ResolveAttributes`调一次，读档构造`Scheduler`时不调。
`GetGender`/`GetBirthday`/`GetHeight`/`GetWeight`/`GetAvatar`原样返回mod声明的值(空/0=没指定)，怎么用见`populace.md`"基础属性"。
