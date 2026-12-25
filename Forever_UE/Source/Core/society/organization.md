# organization.h / organization.cpp

## 职责

`Organization`：一份具体组织的实体（比如一家商店）。独占持有一个
`OrganizationMod*`（`Dependence/society/organization_mod.h`定义，具体类型如
`ShopOrganization`）+一份自己的`Script*`（构造方式和`Job::Job()`同一套机制，见下
"Script配置"一节），可以占多个`Component`（也可以要多种不同类型的`Component`，
具体由mod的static `GetRequirements()`决定）。构造时调`DesignJobs(false)`让mod往
`vacancies`(岗位计划，`{房间名,类型}`)追加，再由`ReconcileJobs`按计划创建/重开/关闭`Job`。
`Job`的分配/释放全程在Core侧（`OrganizationMod`所在的`Dependence`层看不到`Job`
这个Core类型，见下"分层约束"）。

## 关键设计

### 分层约束：Dependence不能反过来依赖Core

`OrganizationMod`定义在`Dependence/society/`，`Job`/`Component`/`Room`是
`Core`层的类——`Dependence`绝对不能出现这些Core类型的引用（`Core`依赖
`Dependence`，反过来不行）。照抄`BuildingMod::Layout`/`Assign`只出现`Quad`/
`Road`/`Lot`这几个`Dependence`层类型的既有模式，`OrganizationMod`的接口只用
字符串/int/`Time`/`Change*`表达"要什么""配什么"：

```cpp
static const unordered_map<string, pair<int,int>>& GetRequirements(); // 注册时交给工厂，不是实例方法
virtual void DesignJobsForRoom(const std::string& componentType, const std::string& componentName,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) = 0; // 追加进this->vacancies，reset先清空；roomTag=建筑按tag分配时的tag
```

真正的`Component`/`Room`遍历和`new Job(...)`全部在`Organization`（Core侧代码）
里做。构造函数先调`DesignJobs(false)`：遍历每个claimed `Component`的`Component::GetRooms()`，
对`IsWorkspace()`的room调
`mod->DesignJobsForRoom(component->GetType(), component->GetName(),
room->GetType(), room->GetTag(), room->GetName(), room->WorkspaceCapacity(), reset && first)`。
`reset`只在`DesignJobs(true)`时有效，而且只传给第一个房间；`vacancies`由mod自己在这个回调里清空/追加
（Core不清，里面的`std::string`在mod的堆上）。

然后`ReconcileJobs()`按`mod->vacancies`对账：
- 键是(房间名, 岗位类型)。`vacancies`里房间不存在、或这个房间的计划数已达到
  `max(1, WorkspaceCapacity()) × kMaxOvercrowd`(2)的条目被忽略。
- 计划比现有开放岗位多：先重开这个房间这个类型已关闭的`Job`，不够再
  `new Job(jobFactory, scriptFactory, 类型, room)`追加到`jobs`末尾（已有下标不变）。
  **需要判空**：如果这个类型对应的`JobMod`未启用（没在`config.json`的`"job_mods"`里列出，
  见`Source/Core/common/registry.md`"`CheckModRegistered`"一节），`Job::GetType()`返回空串；
  这时直接`delete`这个新`Job`，不留在`jobs`里，否则会占着一个岗位名额却永远不产出任何`Change`。
- 计划比现有开放岗位少：先关闭空缺岗位，不够再随机裁在岗的（`SetOccupant(nullptr)`、
  员工`SetJob(nullptr)`变失业）；不裁`IsInSimulation()==false`的剧情角色，只剩他们时会少关几个。
- `Job`只增不删，关闭用`Job::SetClosed(true)`（存档下标和脚本键`job:i:k`依赖顺序）。
  `LayOffAll()`用于倒闭：关闭全部岗位、清空占岗者；`ReopenInitial()`=`DesignJobs(true)`+
  `ReconcileJobs()`，让mod重新给出满编计划，空缺由`Society::MatchUnemployed`补上。

### 跨DLL数据传递约束

同`job.md`的原则：`OrganizationMod::vacancies`/`plans`/
`changes`都是mod自己的成员字段，`DesignJobsForRoom`/
`DailyPlan`/`ExecNode`是mod自己重写的虚方法直接写自己的成员字段；
`Organization`只读，不`delete``mod->changes`里的指针（见`ExecNode`）。`Job*`
对象则完全不存在这个问题——它们从头到尾就是`Organization`（Core）自己
`new`/`delete`的，`OrganizationMod`所在的`Dependence`层根本不知道`Job`这个
类型的存在。

### 组织分配算法（`Society::Init`）

```
// 第一步：直接读各已注册组织类型的static GetRequirements()，不构造mod实例——
// 这里直接操作organizationFactory，不经过Organization这层Core包装(包装类构造函数会
// 立刻尝试从components设计Job，这一步还没有分配到任何component，不适用)。
requirementsByType: map<组织类型id, unordered_map<Component类型, pair<min,max>>>
for id in organizationFactory.GetRegisteredIds():
    requirementsByType[id] = &factory.GetRequirements(id)

componentsByType = 按GetType()把所有传入的Component*分组

loop:
    筛出"每种要求类型在componentsByType里剩余数量都>=min"且requirements非空的候选类型
    候选为空 -> 结束循环
    按organizationFactory.GetPower(id)加权CDF随机选一个候选类型
    对它的每种需求(type,[min,max])：实际数量=min+GetRandom(max-min+1)，clamp到剩余
    数量；从池子里摘取这些Component(移除)
    organizations.push_back(new Organization(...)) // 构造函数内部自己完成Job设计
```

候选类型集合空了自然停止循环，每次成功分配都会让至少一个类型的剩余数量减少，
不会死循环，不需要固定次数的重试上限。**`requirements`为空的组织类型（比如
`Forever_Mod/Empty`里纯占位的`EmptyOrganization`）会被跳过、不当候选**——这种
类型永远"满足"、永远不消耗任何Component，会让循环死循环。

### ShopOrganization（`Source/Basic/society/organization_shop.h/.cpp`）

用来测试"一个组织随机占1~2个`component_shop`"：

```cpp
const unordered_map<string, pair<int, int>>& ShopOrganization::GetRequirements() {
	static const unordered_map<string, pair<int, int>> requirements = { { "component_shop", { 1, 2 } } };
	return requirements;
}

void ShopOrganization::DesignJobsForRoom(const std::string& componentType, const std::string&,
	const std::string& roomType, const std::string& roomTag, const std::string& roomName, int workspaceCapacity, bool reset) {
	if (reset) vacancies.clear();
	if (componentType != "component_shop") return;
	if (roomTag == "shop" || roomType == "room_shop") {
		for (int i = 0; i < workspaceCapacity; i++) vacancies.push_back({ roomName, "job_shop_saler" });
	}
}
```

**`component_shop`里`roomTag=="shop"`或类型为`room_shop`的workspace room按`WorkspaceCapacity()`配满编的店员**，
接口同样支持"一个room配多种不同类型Job"。`MonthlySettle`还会按利润/吃紧情况调整`vacancies`里的人数。
`GetPower()`固定返回`1.f`；组织类型之间的权重由各mod的`GetPower()`决定。

### Script配置：和Job同一套`scriptModName`/`milestoneNames`机制

`OrganizationMod`有`scriptModName`/`milestoneNames`两个字段（默认都
为空，和`JobMod`完全一样的模式，见`job.md`"Script配置"一节）。
`ShopOrganization`构造函数设`milestoneNames =
{"organization_shop"};`，用来验证Organization的game_start广播链路。
`Organization`构造函数在`mod = factory->CreateOrganization(id);`成功之后
（`mod`为空直接`return`，`script`保持`nullptr`——`Organization`构造函数在mod为空时整个提前
返回）：

`script = MakeScript(scriptFactory, mod->scriptModName, mod->milestoneNames)`（都空则没有脚本），随后
`script->SetValue("name", mod->GetName())`，供milestone脚本里`$$self.name`引用。

`~Organization()`里`delete script;`。`GetScript() const`供`Organization`所在
的`Script`被外部（`UForeverStoryFrameworkComponent::BroadcastGameStart`）拿到
并广播一次`game_start`，见`ForeverStoryFrameworkComponent.md`——**这个广播
编排逻辑完全在Forever层，`Society`/`Organization`本身不提供任何"广播给所有
下属Script"的聚合方法**，`Society`只需要已有的`GetOrganizations()`/
`Organization::GetJobs()`/`GetScript()`这几个纯访问器就够了。

### 招聘（`Society::RecruitCitizens`）

`RecruitCitizens`直接转调`MatchUnemployed`：收集所有`organizations`里
`IsOpen() && GetOccupant()==nullptr`的`Job*`到`vacancies`，收集
`IsActive()`、`IsInSimulation()`、`GetJob()==nullptr`且年龄在[18, `policy.retirementAge`)(默认60)的
`Citizen*`到`adults`，两边各自用项目统一的`GetRandom(n)`做Fisher-Yates洗牌，按
`min(size)`一一配对（`vacancies[i]->SetOccupant(adults[i])`+
`adults[i]->SetJob(vacancies[i])`），效果等价于随机配对。每天`Economy::Daily`在倒闭处理之后
也会调一次`MatchUnemployed`再就业。`RecruitCitizen(citizen, now)`是给单个市民
（`spawn_npc`的`simulation:true`、迁入者）随机挑一个开放空缺岗位的版本。

### Organization自己的DailyPlan/ExecNode + timer（`Society::Tick`）

和`Job`结构对称，但驱动方是`Society`而不是`Populace`——两套完全独立的timer，见
`job.md`"驱动方式"一节。`Society`持有`organizationTimerSet`
（`std::set<std::tuple<Time, Organization*, std::string>>`），
`kMaxOrganizationTimersPerTick`(16)是这一份的独立上限。`DailyPlan`/`ExecNode`
也和`JobMod`同步带`RequestHandle* request`参数（见`job.md`"按需查地址：RequestHandle
参数"一节）——保持接口对称，即使目前没有具体组织类型真的用到。`ShopOrganization`
不重写`DailyPlan`/`ExecNode`（用基类默认空实现），这套设施目前没有真正产出任何
Change，是为将来"组织级调度"（比如发工资）预留的接口，不是死代码。

## 资产

`AddAsset/RemoveAsset/GetAssets`：只存`mobility`为`Estate`/`Vehicle`的`Asset*`，不拥有所有权（`VehicleAsset`归`Traffic`），不存档。
组织不能拥有不动产（房产`owner`只能是市民，`stated`=政府），载具由组织脚本发`grant_vehicle`分配：在组织所有组合
(`Component`)所在的建筑里找空闲车位，现在是汉堡厂和仓储公司开局各3~6辆truck(`organization_trucks.script`)，见`traffic.md`"载具分配"。

## 依赖关系

- 依赖：`Dependence/society/organization_mod.h`/`organization_factory.h`、
  `Core/society/job.h`（构造函数`new Job(...)`）、`Core/map/component.h`/
  `room.h`（遍历`GetRooms()`/`IsWorkspace()`/`WorkspaceCapacity()`）、
  `Core/story/script.h`/`story/script_factory.h`（`Script`）、
  `common/config.h`（`Config::GetScriptPath()`）。
- 被谁依赖：`Society`（持有所有权，`Society::Init`构造）、
  `UForeverStoryFrameworkComponent::BroadcastGameStart`（`GetScript()`+
  `Organization::GetJobs()`遍历广播game_start，见.md"Script配置"一节）。

## 股份
- 每个组织开局发行`Organization::kTotalShares`（10000）股，当前总股数是`GetTotalShares()`（增发会抬高它，倒闭重启时复位，随社会段存档）。`shareholders`是`{市民, 股数}`列表，没被市民持有的是库存股（`TreasuryShares`=总股数−市民持股）。
- `SharesOf`/`AdjustShares`查询和调整某个市民的持股（归零时移出列表，不检查总量，由`Market`保证不超发）；`SplitShares`按权重把总股数分给一组市民（人数不够时重新归一化，最后一位补齐余数）。
- 开局由`Society::AssignShareholders`按mod占股比例分配，之后随`Market`成交变化；分红按持股数，见`economy.md`/`market.md`。
