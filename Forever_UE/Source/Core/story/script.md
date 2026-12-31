# script.h / script.cpp

## 职责

剧情作者编辑 JSON 就能表达大部分逻辑，C++ mod 只用于 JSON 表达不了的复杂逻辑。`Script` 承担两件事：

1. **`Container` 变量池**：`Script : public Container`，`self.` 前缀路由的目标就是 `this`（见 `Dependence/story/expression.md` 的 `ScriptContext`）。
2. **`Script -> Milestone -> Event/Dialog/Change` 架构的调度者**：`ReadMilestones` 从文件读里程碑建图（顺序解锁），`MatchEvent` 拿一个运行时 `Event` 匹配所有 `actives` 里的里程碑，命中的里程碑的 `Change`/`Dialog` 汇总成 `vector<ScriptAction>` 返回。

`Script` 可以在任意地方单独 `new`（构造函数只需要一个 `ScriptFactory*` + mod id），不假设自己全局唯一——`Story` 的 `mainScript` 只是“当前主线在用”的实例，Citizen/Job/Scheduler/Vehicle/Door 等都可以各自持有 `Script*`。

## 实例、所有者与脚本缓存

- 构造函数 `id` 为空表示**没有 `ScriptMod`**：mod 是空指针，`GetType()` 返回空串，`WrapScript` 把动作原样放行，存档里这条脚本的类型记成空串、没有 mod 状态。`id` 非空但 mod 没注册/没启用时抛 `DataException`（点了名的 mod 拿不到是配置错误，不会悄悄变成“没有 mod”）。`~Script` 先调用宿主设置的销毁回调，再销毁 mod、减 `liveCount`、从待补发队列里摘掉自己。
- **所有者**：`SetOwner(ScriptOwnerKind, owner, parent)` 记录创建脚本的对象，供“对自己操作”的 Change（`add_option`/`remove_option`/`assign_task`/`open_shop`/`pay_wage` 等）直接取得所有者，不用按名字全图查找。种类是 `Door`/`ElevatorCabin`/`ElevatorFront`/`Citizen`/`Vehicle`/`Asset`/`Organization`/`Job`/`Weapon`/`None`；`parent` 只有 Job 用来记所属 Organization。`GetStableKey()`/`SetStableKey()` 保存持有者在创建脚本时直接设的稳定键；`SetStableKey`同时维护全局 `stableKey -> Script*` 索引，`Script::FindByStableKey` O(1) 查找，析构时摘除。`ScriptSaveCodec::AssignStableKeys` 在新局/读档后兜底把所有脚本的键登记一遍，`CollectScripts` 只读已有键不再重新拼。计时器、小游戏归属和存档按它引用脚本。
- `ReadScript(path)` 读并缓存一份 `.script` 文件：空路径直接返回；已缓存则不重复读盘；文件不存在写 Warning 后返回；打不开/语法错抛 `DataException`（并写日志）。解析结果放进静态 `caches[path]`，是一份 `FileCache`：`milestones`、`name_reserve`（含别名 `names`）、`global_settings`、`mod_dependences`。同一文件里重名里程碑只保留第一个并写 Warning；解析中途抛异常时已建的本体全部释放，失败的文件不进缓存。
- `ReadMilestones(path)` 先 `ReadScript`，清空本实例的活动列表和旧图，再把该文件里的里程碑合并进本实例：一个 `Script` 可以读多个文件（主线的多个 `story_scripts`、mod 的 `milestoneNames`），`subsequences` 可以跨文件指。**跨文件重名时后读的覆盖先读的**（先读的那个从此不会触发，指向这个名字的前驱连到后读的那个，存档按名字记的状态也跟着胜出的那个），写 Warning 说明名字和两个文件；同一组 `(名字, 先读文件, 后读文件)` 只警告一次，`ClearCache` 时清掉重新检查。同一个文件重复读不算重名。合并后按 `subsequences` 建 `premise` 计数（每个被指向的节点 `premise++`），`premise==0` 的节点进 `actives`。共用脚本的里程碑名应加前缀避开。
- `ClearCache()` 释放 `caches` 里的全部 `Milestone` 并清空缓存、重名警告表和顶层 Dialog 对照表，下次 `ReadScript` 重新读盘；所以编辑器不重启、改过的 `.script` 下一局就生效。缓存里的 `Milestone` 被活着的 `Script` 以裸指针引用，所以 `liveCount`（构造 +1、析构 -1）大于 0 时什么都不做、写 Warning 并返回 `false`。UE 在每局的“加载模组”阶段和菜单 `ValidateAndStartGame` 里调用它。
- `MakeScript(factory, scriptModName, milestoneNames)`：`factory` 为空返回 nullptr；`scriptModName` 和 `milestoneNames` 都为空返回 nullptr（这个实例没有脚本，`GetScript()==nullptr`，也不挂选项触发盒）；`scriptModName` 为空但有里程碑时创建一个**没有 ScriptMod 的 Script**；有里程碑时逐个用 `Config::GetScriptPath(milestoneName)` 解析路径后 `ReadMilestones`。Vehicle/Job/Scheduler/Organization/Asset 等用它；各 mod 的 `scriptModName` 默认是空串。Room/Building/Zone 的 `MakeEntityScript`、Door/Cabin 是“没有里程碑/交互名则无脚本”。

## 匹配、WrapScript 与事件

- `WrapScript(event, actions, context, request)` 把参数原样转给 `mod->WrapScript`，返回 mod 的 `actionStack` 顶层引用（不能按值返回，跨 DLL 堆）；没有 mod 时原样拷贝到 `passThrough` 并返回它。调用方读完必须 `AutoPop()`。`MatchEvent` 在收尾时先拷贝成 Core 自己的 `vector<ScriptAction>` 再 `AutoPop()`：`AutoPop` 之后 mod 那层的引用就失效。`request` 在 `Script` 这一层不解读，只透传给 `ScriptMod`（`Story::BroadcastGameStart` 等最外层调用方构造它，见 `story.md`）。
- `ListensTo(eventType)`：这个脚本现在对这种事件有没有可能有反应。带 `ScriptMod` 的恒为 true（每个事件都要过 `WrapScript`），否则看 `actives` 里有没有里程碑带这种类型的触发器（`Milestone::HasTriggerOfType`）。返回 false 时 `MatchEvent` 一定什么都不产出，广播给大量脚本时可先跳过。
- `MatchEvent(event, context, request)`：先强制 `context.self = this`；如果所有者是已离城/被移除（`IsDeparted()`/`IsRemoved()`）的市民则直接返回空（死亡市民仍响应，脚本要能计时复活自己）。遍历 `actives` 时对每个里程碑的 `MatchTrigger` 用 `GuardData` + `ErrorScope(kErrorScopeScript, milestoneName)` 包住：触发条件里的数据错误（如表达式写错）只让这个里程碑本次不匹配并写 Warning，不影响别的里程碑；mod 错误和内部错误照常往外抛。命中的里程碑只在后继 `premise>0` 时递减；`premise==0` 且不在 `actives`、也不在本次待加入 `tmps` 里才加入，所以可重复触发的前驱不会把同一个后继插多份。动作按先 Changes、后 Dialogs 的顺序收集；`DropSelf(context)` 为真则从 `actives` 移除并把它的 `premise` 设为 -1(永久完成，前驱以后再触发也不加回)；`deactivate_milestone` 只移除不改成 -1，所以仍能被后面的 `subsequences` 重新激活。最后经 `WrapScript`、拷贝、`AutoPop` 返回结果。

## JSON 解析

- `ReadScript` 的根节点固定是对象，含 `"milestones"` 及下面“主线脚本顶层字段”的字段。
- `BuildEvent` 用 `FindEventKind` 把 `type` 换成 `EventKind`（封闭词表来自 `Dependence/story/event.h` 的 `FOREVER_EVENT_LIST`），再调 `Event::ParseJson(kind, obj)`；不认识的 `type` 抛 `DataException("Unknown event type: ...")`。当前 39 种：
  - 核心/对话/消息：`game_start`、`option_dialog`、`speaking_finish`、`global_message`；
  - 位置与移动：`enter_zone`、`leave_zone`、`enter_building`、`leave_building`、`enter_room`、`leave_room`、`enter_stop`、`leave_stop`、`enter_vehicle`、`leave_vehicle`、`npc_arrive`；
  - 资产/战斗/玩家：`get_asset`、`lose_asset`、`use_asset`、`throw_asset`、`weapon_fire`、`actor_event`、`puzzle_result`、`citizen_decease`、`citizen_injured`、`flee_start`、`flee_end`、`player_decease`、`player_revive`、`player_sleep`；
  - 任务/载具/会议/政治/天气/短信/计时：`task_complete`、`task_failed`、`execute_task`、`vehicle_arrive`、`meeting_start`、`meeting_end`、`time_up`、`weather_change`、`receive_sms`、`party_leader`（用字面量`action`过滤`elected`/`ended`，省略=都匹配）。
  各过滤字段大多可省略（空 = 不限）；字段名和匹配语义以 `Dependence/story/event.md` 为准，每个事件类的`ParseJson`只读取可由 JSON 指定的过滤字段。`BuildEvent`把可选的`condition`表达式文本设置到事件上。
- `BuildChanges` 先用 `FindChangeKind` 把 `type` 换成 `ChangeKind`（名字表的唯一来源是 `Dependence/story/change.cpp`，不认识的名字抛 `DataException("Unknown change type: ...")`）。`ChangeKind` 当前 60 种；普通Change交给`Change::ParseJson(kind, obj)`按种类switch到子类自己的`ParseJson`，`Script::BuildChanges`只特殊处理三类：`for_range`的`do`递归`BuildChanges`；`request_get`/`request_post`在载入时用`RequestImplement::GetTypes()`/`PostTypes()`检查请求类型和方法是否匹配，`params`必须是对象且每个字符串叶子都通过表达式语法检查（`WriteCompact`保存为源码文本），`variable`可选，并分别new独立的`RequestGetChange`/`RequestPostChange`。每条Change都读可选的`condition`。字段级行为与解析规则以`Dependence/story/change.md`为准；解析阶段只存表达式源码、不求值。
- `ParseChanges(root)` 是公开的静态包装：把一个 JSON 数组（元素写法同 milestone 的 `"changes"`）解析成 `Change*`，返回对象归调用方；给不经过脚本文件、直接执行 Change 的调用方（UE 的 `UForeverChangeLibrary::ApplyChange`）用。内部就是 `BuildChanges`。
- `BuildDialogs` 解析 `dialogs` 数组。每个 Dialog 有 `condition`、`record`（可选 JSON 布尔，默认 true）和 `list`；`list` 的每个对象是一条台词，读 `speaker`/`content`/`label`/`voice`（可选，不写为空）、`background`（秒，大于 0 是后台对话）、`interrupt`（可选布尔）和 `record`；`list` 的每个数组是选项段，元素有 `condition`/`option`/`record`（默认 true）、嵌套 `dialogs` 和 `changes`。`record` 控制是否记入对话历史，外层与内层按“与”组合，语义见 `Dependence/story/dialog.md`。
- `Dialog`、`Event`、`Change` 的表达式字段统一存 `std::string`（DSL 源码文本），不预解析成 `Expression` 成员：一个模块构造的 `Expression` 树若被另一个模块求值，会跨模块堆而崩，详见 `Dependence/story/change.md`“字段类型是 `std::string`”。解析时用 `obj["xxx"].AsString()` 取文本，求值时现场 `Parse`。

## 主线脚本顶层字段

`Config::GetMainStoryScriptPaths()` 列出的每个 `.script` 文件和 `"milestones"` 平级支持三个可选字段（不写就是空/默认值）：

- **`name_reserve`**（别名 `names`，两者合并）：字符串数组。`Populace::InitNames()` 在生成市民之前把它们逐个喂给 `Name::ReserveName` 占位，姓名生成器不会再生成同名结果，避免脚本写死的角色名和随机市民撞名。
- **`global_settings`**：对象，键任意，值必须是 JSON 标量（布尔/整数/小数/字符串）；对象/数组/null 在 `ReadScript` 时写 Warning 并跳过。`Script` 只把解析结果放进 `FileCache`；UE 的 `EnsurePlayerGenerated()` 在新开局时逐个写进全局设置字典（`player/settings.md`），多个主线脚本后者覆盖前者；Core 认识的键（当前只有 `time_flow_ratio`，游戏时钟流速，默认 `1.0`）由使用方校验，非法值警告并忽略。
- **`mod_dependences`**：字符串数组，元素是 mod id（任意字符串）。校验时不看 id 格式，直接问全部 24 个 Factory：`AForeverFrameworkActor::ValidateMainStoryDependencies()` 在 `BeginPlay()` 最前面（生成任何东西之前）对每个 id 调 `Registry::CheckModRegistered(id)`，只要任意 Factory 认得就算通过；有 id 没有任何 concept 注册就抛异常，交给 `BeginPlay()` 的 `catch` 处理。id 按约定全局唯一（`AGENTS.md` 第 5 节）。

这三个字段和 milestones 是纯 JSON 数据，不需要等 `ScriptMod`/`Story` 就绪。`ReadScript` 一次把整份 `FileCache` 解析好；静态方法 `GetNameReserve(path)`/`GetGlobalSettings(path)`/`GetModDependences(path)` 各自先 `ReadScript(path)`（命中缓存直接返回）再取字段，供 `BeginPlay()`/`Populace::InitNames()`/`EnsurePlayerGenerated()` 在 `Story` 对象和里程碑正式加载之前查询。文件缺失或字段缺失返回空。

菜单只读依赖用 `TryReadModDependences(path, outDependences, error)`：只解析 JSON 根节点并校验 `mod_dependences` 是字符串数组，不构造里程碑、不写 `caches`、数据错误以返回值报告而不抛异常；完整开局校验仍走 `ReadScript`。

## 运行时补发game_start

`game_start` 只在开局广播一次（读档不广播）。之后运行时新建的带脚本对象——迁入/出生/`spawn_npc` 的市民（Scheduler 脚本）、扩招新建的岗位（Job 脚本）、`grant_vehicle` 新分配的载具（Vehicle 脚本）——需要补收 `game_start`，否则脚本里在 `game_start` 做的事（加交互选项、建上下班计时器、分配私家车……）永远不会发生。

- **队列在 Core**：`Script` 的静态 `startQueueEnabled` + `pendingStarts`（`deque<Script*>`）。`SetStartQueueEnabled(true)` 之后**构造**的每个 Script 都登记进队尾，析构时自动摘掉（队列里不会留悬空指针）；`SetStartQueueEnabled(false)` 清空队列。`PopPendingStart()` 逐个取出最早的一个，没有返回 nullptr。登记不区分所有者种类，取的一方决定跳过哪些。
- **开关时机**：UE 开局 `UForeverStoryFrameworkComponent::BroadcastGameStart` 在主线广播完、全员广播的快照收集前打开（主线阶段新建的脚本会被全员广播覆盖；全员广播阶段新建的脚本不在快照里，但会入队补发）；读档成功恢复脚本状态（`ScriptSaveCodec::Load`）后打开（存档里的脚本都收过 `game_start`）；`Story::~Story()` 关闭（一局结束，静态状态不留到下一局）。开局广播之前建的脚本（地图、组织、市民、开局分配的车）不登记，由开局广播覆盖。
- **补发**：`UForeverStoryFrameworkComponent::StartPendingScripts()` 在 `AForeverFrameworkActor::Tick` 和跳时间的每一步 `StepWorld` 之后调用，逐个 `PopPendingStart` 后向该脚本发 `GameStartEvent`；补发时新建的脚本排到队尾、同一次继续补发，上限 10 万个防死循环。物品脚本跳过（物品有自己的 `scriptStarted`，由 `StartAssetScript` 补发）；武器脚本跳过（开局也不发）。队列不存档，登记到补发之间最多隔一帧。CoreTest 的 `CheckScriptStartQueue` 测登记顺序、析构摘除和关闭清空。

## 存档（ScriptSaveCodec）

`ScriptSaveCodec::CollectScripts` 从各持有者的公开接口收集 `(稳定键, Script*)`，按键排序。键表：

| 持有者 | 键 |
|---|---|
| 主线、系统变量池、全局变量池 | `story.main`、`story.system`、`story.global` |
| 门 | `door:<门 id>` |
| 电梯轿厢、电梯门口 | `elevator_cabin:<交互名>`、`elevator_front:<交互名>` |
| 建筑、园区、房间 | `building:<名>`、`zone:<名>`、`room:<房间地址>` |
| 资产（玩家身上/地上/房间里带脚本的，含容器内容） | `asset:<资产名>` |
| 组织 | `org:<组织下标>` |
| 岗位 | `job:<组织下标>:<岗位下标>` |
| Scheduler | `scheduler:<市民下标>` |
| 车辆 | `vehicle:<车名>` |

这些键同时用于计时器归属和运行时按脚本查找（武器脚本不进这个表）。`Save` 写 `world.scripts` 段（段名在 `common/save.h`），每个 Script 依次写：稳定键、`type`（ScriptMod 的 `GetType()`，无 mod 为空串）、mod 状态（`SaveRefs::WriteModState`）、按名字排序的全部里程碑及其 `premise`、`actives`（按名字保持顺序）、按名字排序的变量（`ValueType` 的类型下标 + 值）。之后写 Story 计时器（全部字段见 `story.md`），最后写 `DialogHistory`。

`Load` 不创建 Script：读档时各持有者已经在各自构造流程里建好了 Script（门/组织/岗位/Scheduler/车辆等读同样的 `.script` 文件）；这里按稳定键找到对应 Script，把状态覆盖回去。找不到持有者、或当前 `ScriptMod` 类型和存档时类型不同的条目跳过并最后汇总 Warning；mod 状态文本解析失败不覆盖 mod 状态，其余状态照常恢复。计时器读回后交给 `Story::RestoreTimer`，归属脚本不在了也没关系（到时按 key 查不到就丢弃）；段末尾恢复对话历史。段截断/读失败返回 `false` 并写 `error`。

存档读回时**跳过开局的 `game_start` 广播**：脚本进度已经是存档时的结果；门/市民/车辆的交互选项由地图/人口/交通段按存档恢复，玩家操控谁由 UE 段恢复。里程碑结构和 `subsequents` 不存，由缓存重新建；只存每个节点的 `premise` 和活动列表(读回时对旧存档里重复的活动节点去重；负的 `premise` 是永久完成标记)。对话队列进行中、谜题进行中拒绝保存，因为这些中间状态不存。

## 没有ScriptMod的Script

`Script` 的内容有两个来源：`.script` 文件里的里程碑（数据），和 `ScriptMod`（一段 C++ 钩子，`WrapScript` 在匹配出一批动作之后有机会改写它们）。钩子是可选的：`Script(factory, id)` 的 `id` 为空时不创建 mod，`mod` 成员是空指针，`GetType()` 是空串，`WrapScript` 原样放行，存档里这条脚本的类型记成空串、没有 mod 状态。`id` 非空但那个 mod 没注册/没启用时仍抛 `DataException`——点了名的 mod 拿不到是配置错误，不会悄悄变成“没有 mod”。

所以 Core 不依赖任何具体的脚本 mod：`Forever_Mod/Empty` 的 `script_empty` 可以不启用。这是只对脚本这个 concept 做的决定——别的 concept 的 mod 就是那个东西的定义，必须存在。Core 里另有几种对象也可以没有对应 mod：内置物品 `EstateAsset`/`VehicleAsset`、工坊内部的缓存 `Storage`、`Asset` 的固定物品形式（见 `AGENTS.md` 第 5 节）。各 concept 的 `scriptModName` 默认值都是空串；`MakeScript` 在 `scriptModName` 为空但 `milestoneNames` 非空时创建不带 ScriptMod 的 Script。

## 载入失败的回收

剧情写错（不认识的事件/Change 类型、`request_get` 请求类型不对等）时解析函数抛 `DataException`，这时已经 `new` 出的本体都要释放，否则每次载入失败漏一整份里程碑：

- `script.cpp` 匿名命名空间的 `DeleteOnThrow<T>` 托管一个 `vector<T*>`，未 `released` 就析构其中全部元素；`OptionsGuard` 托管分支段还没交给 `Dialog` 的选项及其嵌套 dialogs/changes。
- `BuildEvent`/`BuildChanges`/`BuildDialogs` 各自用 guard 托管结果；`BuildDialogs` 里 `Dialog` 一 `new` 就进结果列表（已加进去的分支段由 `Dialog::~Dialog` 连带释放），每个选项的嵌套本体先各自托管、进了 `options` 归 `OptionsGuard`。
- `ReadScript` 逐个建 triggers/changes/dialogs，再用 `MilestoneGuard` 托管已建好的 `Milestone` 直到存进 `caches`；失败的文件不进缓存。同一文件同名里程碑只保留第一个，后面的直接释放并写 Warning。

CoreTest 的 save 套件 `CheckScriptLoadFailureCleanup` 把一份在第二个选项的嵌套 Change 里写错的脚本连续载入 2000 次，检查进程私有内存不随重试上涨。

## 对话历史的辅助接口

- `FindDialogMilestone(const Dialog*)`（静态）：顶层 Dialog（`milestone.dialogs` 里那几段，不含选项分支里嵌套的）属于哪个 `Milestone`；不是脚本文件里的（mod 注入的）返回 nullptr。`ReadScript` 登记每个成功加入缓存的里程碑的顶层 Dialog，`ClearCache` 清空。UE 的 `ProcessScriptActions` 按它把同一个 milestone 一次触发的几段对话归成对话历史里的一组，见 `dialog_history.md`。
- `SetDestroyedCallback`/`ClearDestroyedCallback`：给宿主一个“`Script` 即将析构”的回调点（当前只有 UE 对话系统用，按指针身份取消属于该脚本的待选项/执行中选项）。回调不得解引用该 Script；CoreTest/ModTest 不设置时无操作。

## 依赖关系

- 依赖：`Dependence/story/{expression,event,dialog,change,script_mod,script_factory}.h`、`Dependence/common/handle.h`（`RequestHandle`）、`common/{utility,error,json,config,random,path}.h`、`common/implement.h`、`Core/story/milestone.h`。
- 被谁依赖：`Core/story/story.{h,cpp}`（持有三个主线/系统/全局 Script，`BroadcastGameStart`）、`Forever/Framework/ForeverStoryFrameworkComponent.cpp`、`Core/populace/populace.cpp`（`InitNames` 调 `GetNameReserve`）、`Forever/Framework/ForeverFrameworkActor.cpp`（`ValidateMainStoryDependencies` 调 `GetModDependences`/`TryReadModDependences`，`EnsurePlayerGenerated` 调 `GetGlobalSettings`）、`Core/common/save.cpp`（`BuildArchive` 传 `SaveWorld`）。
- `ScriptSaveCodec` 被 `common/save.cpp`、`Forever/Framework/ForeverFrameworkActor.cpp`、`Forever/Mod/ForeverSaveSubsystem.cpp` 使用。
