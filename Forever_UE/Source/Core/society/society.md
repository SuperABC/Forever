# society.h / society.cpp

## 职责

`Society`：Job+Organization域的聚合入口。不引入Calendar（"哪几天上班/几点
上下班"）——直接写进具体`JobMod`子类的`DailyPlan`里，详见`job.md`。三件事：

0. **`AssignShareholders`**：新开局给每个组织选股东，见下"股东与岗位"。
1. **`Init(components)`**：按地图里所有`Component`加权随机分配`Organization`
   （每个`Organization`自己遍历claimed components设计Job），算法见
   `organization.md`"组织分配算法"一节。
2. **`RecruitCitizens(citizens, now)`（now按生日算年龄；开局传1月1日7点(`Player::kStartHour`)）**：把成年市民随机匹配到还空缺的
   Job上，见`organization.md`"招聘"一节。
3. **`GenerateEmploymentHistory(citizens, currentYear)`**：反推入职历史+生成
   同事关系，见下"四类人际关系生成：同事关系"一节。

## 关键设计

### 持有方式

和`Map`/`Populace`/`Story`一样，直接挂在`AForeverFrameworkActor`身上
（`Society* society`成员，`EnsureSocietyGenerated()`里`new`+`Init`+
`RecruitCitizens`一次做完，`EndPlay`/析构函数里`delete`）。
`EnsureSocietyGenerated()`假定`map`/`populace`都已经生成好
（`map->GetAllComponents()`/`populace->GetCitizens()`/
`populace->GetCurrentYear()`），调用方（`AForeverFrameworkActor::
BeginPlay()`）负责保证`EnsureMapGenerated()`/`EnsurePopulaceGenerated()`已经
先跑过。

`Society`不知道`Map`/`Populace`的存在——`Init`只接收一份
`vector<Component*>`（由`AForeverFrameworkActor::EnsureSocietyGenerated()`调
`map->GetAllComponents()`拍平得到），`RecruitCitizens`只接收
`vector<Citizen*>`+年份，和`Populace::Init`只接收一个`int accommodation`同一个
解耦方向。

### Factory引用成员

绑定`Registry::Get()`对应的三个Factory引用成员（`OrganizationFactory&`/
`JobFactory&`/`ScriptFactory&`），mod dll的发现/注册（`LoadLibrary`+
`RegisterConcept`）只在整个UE进程生命周期里发生一次，归`Registry`全局管，和
`Map`/`Populace`/`Story`的写法一致，见`Source/Core/common/registry.md`。

### Job的timer在Populace，Organization的timer在Society——两套独立timer

**Job的调度由`Populace::Tick`驱动**（`Populace`持有`jobTimerSet`，遍历
`Citizen::GetJob()`，见`job.md`"驱动方式"一节）；**Organization自己的调度由
`Society::Tick`驱动**（`Society`持有`organizationTimerSet`，遍历
`organizations`，见`organization.md`"Organization自己的DailyPlan/ExecNode"
一节）。两者的每帧处理上限（`kMaxJobTimersPerTick`/
`kMaxOrganizationTimersPerTick`，都是16）互不共享。

`AForeverFrameworkActor::Tick`每帧分别调用`populace->Tick(...)`和
`society->Tick(...)`，两个回调都是`(实体指针, const vector<Change*>&)`签名，
产出的`Change*`所有权全部留在产出它们的`JobMod`/`OrganizationMod`实例身上，
回调只读值使用、不`delete`，见`job.md`"跨DLL数据传递约束"一节。两个`Tick`都有
一个`RequestHandle* request`末位参数，由`AForeverFrameworkActor::Tick`现场构造一个
`RequestImplement`传入、原样透传到`Organization::DailyPlan/ExecNode`再到
`OrganizationMod`，供mod按需查citizen家/工位地址，见`job.md`"按需查地址：
RequestHandle参数"一节（`ShopOrganization`不重写`DailyPlan`/`ExecNode`，用不上
这个参数，但接口和`JobMod`保持对称）。回调体本身只构造per-entity的
`ScriptContext`（`context.self = organization->GetScript()`），然后对每个
`Change*`转发给`AForeverFrameworkActor::ApplyChange`统一消费，不自己手写
`dynamic_cast` dispatch，见`Source/Forever/Framework/
ForeverFrameworkActor.md`"统一的Change消费入口：`ApplyChange`"一节。

### 四类人际关系生成：同事关系（`GenerateEmploymentHistory`）

`AForeverFrameworkActor::EnsureSocietyGenerated()`里`RecruitCitizens(...)`
之后立刻调用一次——依赖`RecruitCitizens`已经把当前在职citizen分配进`Job`，也
依赖`Citizen::GetLastGraduationYear()`（`Populace::Init()`里
`GenerateEducations()`已经算好，见`populace.md`"四类人际关系生成"一节）。

**入职历史反推——逐年往回推、递归到底，不是只反推一层前任**：每个当前有人在
职的`Job`维护一条"待定链条"：链条头是"目前认为占着这个职位的citizen"+"这个人
干到哪一年"（初始是"当前在职者，`-1`表示至今仍在干"）。从`currentYear`起逐年
往回推，每年对每条链条做一次概率判定（`kHireEventChancePercent`，15%，对应
平均约6-7年一任）——"这位是不是恰好这一年入职的"：
- 命中就写一条`JobExperience`（`beginYear`=判定到的年份，`endYear`=链条已知
  的"干到哪一年"），然后从空闲成年人池（没有当前工作、年满18岁的citizen）里
  随机挑一个满足"在接任前一年就已年满18岁"的前任接上链条，继续往更早的年份
  判定；挑不到前任就中断链条（这个人就是这个职位链条能追溯到的最早一任）。
- 没命中就把年份继续往前推一年，下次再判定同一个人。
- 链条头被推到自己"满18岁/最后一次毕业年份"（`GetLastGraduationYear()`，没
  上过学的成年人退化成18岁）这个硬下限时也直接终止，不再继续找前任。

循环的外层年份下限（`floorYear`）取所有初始在职者硬下限里最早的一个——持续到
"空闲成年人池被榨干找不到下一个前任"或者"链条头推到硬下限"为止，一个职位背后
可能挂出好几任前任。前任和继任者的任期没有重叠，不算同事，不生成
`JobExperience`/`acquaintances`，只在推导过程中占用/腾出空闲成年人池的名额，
让"职位数量长期不变"这个假设看起来合理。

**同事关系——从上面"一"的JobExperience派生出"多"**：所有`JobExperience`写完
后，对每个`Organization`收集当前在职者列表，两两组合按固定概率
（`kColleagueChancePercent`，40%）互相`AddAcquaintance`+随机`Relation`数值
（familiarity/trust中等，competing比同学/亲属更高一些，体现职场竞争）——不是
全组织互相认识，同一个组织里的人不一定都互相认识，和同学关系"全班互相认识"
（见`populace.md`）形成密度差异。两个citizen互为同事的"证据"是各自都有一条
`JobExperience`指向同一个`Organization`且任期重叠（现在都是ongoing，天然
重叠），不靠额外`new`的`Experience`表达这层"多"的关系，见`experience.md`
"关键设计"一节。

### `ApplyChange`

`Society::ApplyChange(const Change*, const ScriptContext&)`恒返回false（Society域目前没有自己认识的Change子类；
七个域都不认识时由`AForeverFrameworkActor::ApplyChange`统一打"未实现"警告）。

## 服务需求(2026-12-11)

`Society`构造时按启用的service mod各建一个`Service`实例并按大类分组(`GetServiceCategories`)，持有到析构；按姓名稳定分配(`AssignedService`)、
需求初始值(`GetServiceDemand`)、财富(`WealthOf`)、按财富等比例分摊一户开销(`SplitByWealth`)、玩家的服务状态推进(`TickPlayerServices`/`GetPlayerServicePercent`)和`SatisfyService`都在这里，
每天的需求累积和购买在`Economy::RunServices`。设计见`service.md`。

## 政府资产列表

政府没有独立的类（`Holder::Government()`只是个值），资产列表放在`Society`：`AddGovernmentAsset`/`SetGovernmentAssets`/
`GetGovernmentAssets`，只存`Estate`/`Vehicle`的`Asset*`，不拥有所有权、不存档。目前只有`stated`(公有)的不动产，
由`ForeverFrameworkActor::EnsureAssetsGenerated`把`Map::GetStatedEstateAssets()`整体交进来；暂无政府载具。

## 依赖关系

- 依赖：`Dependence/society/organization_mod.h`/`organization_factory.h`、
  `Dependence/society/job_mod.h`/`job_factory.h`、`Core/story/script_factory.h`、
  `Core/society/organization.h`/`job.h`、`Core/map/component.h`、
  `Core/populace/citizen.h`、`Core/populace/experience.h`（`JobExperience`，
  `GenerateEmploymentHistory`用）、`Core/common/registry.h`、`Dependence/society/service_factory.h`+`Core/society/service.h`（服务需求）。
- 被谁依赖：`Core/common/implement.h`（`RequestImplement`构造函数）、
  `Source/Forever/Framework/ForeverFrameworkActor.h/.cpp`（持有+`Tick`驱动，
  `ApplyChange`转发）。
- 存档`SocietySaveCodec`依赖：`society/*`、`populace/*`、`story/script.h`（`SetValue`）、`common/save.h`。
- `SocietySaveCodec`被谁依赖：
  - `common/save.cpp`；
  - `Forever/Framework/ForeverFrameworkActor.cpp`（`EnsureSocietyGenerated`）；
  - `Forever/Mod/ForeverSaveSubsystem.cpp`（`Forever.SaveRoundTrip`）。

## 股东与岗位（Step 4）
- `AssignShareholders`：新开局为每个组织选股东——mod的`shareholders`占股比例归一化，随机选对应数量个**不同的**
  成年市民；成年人不够时有多少选多少并重新归一化，再按`Organization::SplitShares`换算成股数（总数`kTotalShares`=10000，
  最后一位补齐余数）。之后持股随股市成交变化，没被市民持有的是库存股。股东名单和持股数随社会段存档。
- 岗位按房间容纳量的一半定员：商店房间10→5个店员，仓库房间2→1个管理员，工坊房间20→10个工人。

## 倒闭（Step 6）
企业资金为负即倒闭，员工全部裁掉（变失业者）；股东凑齐资金后重启，岗位恢复满编并由每天的再就业（`Society::MatchUnemployed`）重新招人，规则见`economy.md`。`MatchUnemployed`每天把在场的成年无工作者随机配对到开放空缺（`Job::IsOpen()`），`RecruitCitizens`是它的开局入口。`Organization`的倒闭标记和重启后更新的股东名单随社会段存档。

## 资金（Step 3）
- `Society`持有一个`Ledger`（`ledger.h`，全城账户，总和恒为0）、一个指向`GovernmentPolicy`的绑定指针（`polit/policy.h`；政策值由政治域`Polit`持有并在`Bind`时经`Society::BindPolicy`绑定，没有绑定时退回Society内部的兜底实例，所以econ等不建Polit的测试照常运行；`GetPolicy()`始终返回当前生效的那份，调用点不用改，见`polit/polit.md`）、政府负债簿`Treasury`（存款/国债，`treasury.h`）和股市`Market`（`market.h`）。`GovernmentNetRatio()`=政府净头寸/开局注资，负反馈用它。
- `OwnerOf(room)`：房间所在Component被哪个组织claim，就归哪个组织；没有组织占用的房间归政府。结算货款时用它把
  Industry流水里的仓库/工坊对应到付款方，索引按`organizations`惰性重建。
- 开局注资和货款结算见`settlement.md`。账本余额写进社会段（市民/组织按下标引用）。

## 招聘
`RecruitCitizens`只招成年人（18岁以上、未到退休年龄60岁）：未成年人和老年人不工作。

## 单人求职与反查
- `HireCitizen(citizen, organization, preferred, controlled)`：指定入职(`hire_npc`)，先看指定房间再看整个组织，有空岗用空岗、没有就随机顶替一名普通员工，规则见`Dependence/story/change.md`"hire_npc"。
- `RecruitCitizen(citizen, now)`：给一个没有工作、年龄在[18, 退休年龄)的市民随机安排一个开放的空缺岗位，成功返回true；已有工作、年龄不符或没有空岗返回false。`spawn_npc`写了`simulation:true`时和迁入者(`Immigration::Daily`)用，只设`Job`，不生成`JobExperience`。
- `FindJobByScript(script)` / `FindOrganizationOfJob(job)`：由Job脚本反查岗位和所属组织，`pay_wage`/`open_shop`用。
- `Citizen::IsInSimulation()==false`的市民不参与股东分配和招聘。

## HasDueTimers
`HasDueTimers(now)`：是否还有已到时但没处理的组织timer，用法同`Populace::HasDueTimers`。

## 存档(SocietySaveCodec)

社会域的存档读写，类名 `SocietySaveCodec`，写成一个二进制段 `world.society`。内容：
- 组织：类型、占用的 Component、mod 状态、mod 名字、股东名单（市民下标+持股数）、倒闭标记、当前总股数(I64)；
- 每个组织的 Job：类型、工位房间、在职市民、mod 状态、mod 名字；
- 组织定时器；
- 账本：城市外/政府余额、市民和组织余额（按下标引用）、累计流水 `flowTotals`、开局注资 `initialInjection`；
- `lastMonthKey`（月结进度）；
- 政府负债簿 `Treasury`：天序号、存款表（市民下标升序）、国债表（持有人、本金、年利率基点、到期天序号）；
- 股市 `Market`：每支股票的价格系数和每股分红（组织下标升序）。挂单是当天的临时数据，不存档。

存档系统总说明见 `Source/Core/common/save.md`，人口部分见 `Source/Core/populace/populace.md`。

### 关键设计

- **存结果**：读档时不跑 `Society::Init`、`RecruitCitizens`、`GenerateEmploymentHistory`。
- **重建组织**：用"空 Component 列表"调用原来的构造函数。这样只创建 mod 和 Script，不会按 Component 重新设计岗位。之后把存档里的 Component 和 Job 原样填回去。
- **重建 Job**：用原来的构造函数（注册 id + 工位房间），再调用 `SetOccupant`/`Citizen::SetJob` 连回在职市民。
- **mod 名字**：
  - Job 和组织脚本里的 `$$self.name` 是 mod 自己的 `GetName()`（按命名计数器生成）。
  - 读档时重新创建的 mod 会拿到新名字，所以存档里另存一份，读档后用 `script->SetValue("name", …)` 改回存档时的名字。
  - mod 内部的名字仍是新的。Core 只在脚本变量里用到这个名字。
- **引用编码**：
  - 市民按 `populace->GetCitizens()` 的下标引用，所以必须和人口段一起恢复；`AForeverFrameworkActor` 只在人口也是按存档恢复的时候才读社会段。
  - Component 和房间用 `common/save.h` 里的（Building 名字, 下标）编码。
- **工作经历**：读完后，把人口段留下的 `JobExperience` 连上组织（`JobExperience` 把这个类声明成 friend）。
- **定时器顺序**：组织定时器按 (时间, 组织下标, 节点名) 排序后写出，原因同人口段。
- `Load` 用 `unique_ptr<Society>` 暂存新建的 `Society`，失败路径（段截断、异常）自动析构，成功才 `release`；析构之前先把市民身上的岗位改回读之前的值，见 `Core/common/save.md`"读档失败的回收"。

### 补充说明
- 组织和 Job 的 Script 状态由 `story/script` 恢复（键 `org:<i>`、`job:<i>:<k>`）。

### 岗位相关字段（追加，不升版本）

每个Job记录末尾追加`U8 closed`；组织记录在`I64 totalShares`之后追加`I64 lastSettledBalance`和一个字符串——mod岗位计划`vacancies`，由基类虚函数`OrganizationMod::SaveVacancies`写成JSON文本（`[room,type,room,type,...]`），读档时`LoadVacancies`在mod一侧还原，Core不碰`vacancies`的内存。
