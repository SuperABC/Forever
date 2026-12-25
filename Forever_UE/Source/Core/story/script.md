# script.h / script.cpp

## 职责

剧情作者只编辑json就能表达全部逻辑，C++ mod只用于json表达不了的复杂逻辑。`Script`承担两件事：

1. **`Container`变量池**：`Script : public Container`，`self.`前缀路由的目标就是`this`（见
   `Dependence/story/expression.md`"ScriptContext"一节）。
2. **`Script -> Milestone -> Event/Dialog/Change`架构的调度者**：`ReadMilestones`从json建图
   （顺序解锁），`MatchEvent`拿一个运行时`Event`去匹配所有`actives`里的`Milestone`，命中的
   `Milestone`的`Dialog`/`Change`汇总成`vector<ScriptAction>`返回。

`Script`可以在任意地方单独`new`出来（构造函数只需要一个`ScriptFactory*`+mod id），不假设自己是
全局唯一实例——`Story`域持有的`mainScript`只是"当前唯一在用"的实例，不是"唯一能存在"的实例，
Citizen/Elevator等可以各自持有自己的`Script*`。

## 关键设计

- **`WrapScript`转调`mod->WrapScript`**：`Script::WrapScript`直接把参数原样转给
  `mod->WrapScript`，mod侧默认实现原样透传。`MatchEvent`收尾时调用一次`WrapScript`。
- **`ListensTo(eventType)`**：这个脚本现在对这种事件有没有可能有反应。带ScriptMod的总是true(mod的`WrapScript`每个事件都要过一遍)，否则看`actives`里有没有里程碑带这种类型的触发器(`Milestone::HasTriggerOfType`)。返回false时`MatchEvent`一定什么都不产出，广播给全部脚本时先用它跳过。
- **一个里程碑的触发条件是一个可以整体跳过的操作**：`MatchEvent`对每个里程碑的`MatchTrigger`用`GuardData`接数据错误(触发条件里的表达式写错)，接住后打一条警告、当作这次没触发，别的里程碑不受影响；mod错误和内部错误照常往外抛。`ReadScript`读文件时登记`ErrorScope(kErrorScopeFile, path)`，脚本语法错的报告里带文件路径。见`common/error.md`。
- **`WrapScript`/`MatchEvent`都带`RequestHandle* request`参数**：`Script::WrapScript`原样转给
  `mod->WrapScript`；`Script::MatchEvent`把自己收到的`request`原样转给`WrapScript`，二者都只是
  单纯透传，不在`Script`这一层解读`request`的内容——真正使用`request`的是mod侧
  （`ScriptMod::WrapScript`重载），见`Dependence/story/script_mod.md`。`Story::
  BroadcastGameStart`是这条链路最外层的调用方，构造`request`并往下传，见`Core/story/story.md`。
- **JSON根节点固定是`{"milestones": [...]}`这一种对象格式**，`caches`的value类型是一个
  `FileCache`结构体（见下"主线剧情.script新增三个顶层字段"一节）。
- **`BuildDialogs`**：普通台词读`speaker`/`content`/`label`/`voice`(语音：UE资产路径或resource_paths里的.wav/.ogg文件名，见`Dependence/story/dialog.md`"语音")，可选`background`(秒，大于0为后台对话，见`Dependence/story/dialog.md`)。
- **`BuildEvent`识别`"game_start"`/`"option_dialog"`(name/option)/`"citizen_decease"`(name/reason，留空=不限)/`"speaking_finish"`(label，留空=不限)/`"time_up"`(name，留空=不限)/`"enter_zone"`/`"leave_zone"`(zone)/`"enter_building"`/`"leave_building"`(zone/building)/`"enter_room"`/`"leave_room"`(zone/building/room，都留空=不限)/`"global_message"`(message，留空=不限)，
  `BuildChanges`识别`"set_value"`/`"place_holder"`/`"debug_print"`/`"global_message"`(message/可选category：接收方脚本类别，逗号分隔)/`"for_range"`(var/from/to/step/do，
  含两端，循环变量默认在`$$local.<var>`、写成`self.user.xxx`才写进脚本变量，由`AForeverFrameworkActor::ApplyChange`递归执行)/`"npc_teleport"`(name/destination，destination是房间地址；有Actor就瞬移并打断正在走的路，没有就只改逻辑位置，被玩家占有的不动)/`"spawn_npc"`(name/gender/birthday，可选scheduler/home，见`story.md`"spawn_npc")/`"create_timer"`(name/time，可选category/label)/`"remove_timer"`(name，计时器见`story.md`"计时器")/`"launch_elevator"`(building/elevator/command/可选floor，command和floor至少给一个，
  由Map执行，见`Source/Core/map/cabin.md`)/`"add_option"`/`"remove_option"`(name/option/可选category：citizen/vehicle/door/elevator/asset，指定后不再各域各找一遍)/
  `"start_puzzle"`(puzzle + 可选param，param是表达式，启动时经`PuzzleMod::SetParam`交给小游戏，跟config.json `puzzle_mods`的静态args无关)/`"enter_vehicle"`/`"set_door"`(name/access)/`"register_door"`(name/citizen/pass)/`"npc_navigate"`(name/destination=房间地址)/
  `"change_control"`(name)**——`set_door`的`access`、`register_door`的`pass`是布尔表达式，JSON里写`true`/`false`
  或者`"true"`/`"false"`都行(`AsString()`把JSON布尔转成字符串，执行时`EvaluateExpressionBool`求值，也可以写
  `$$self.xxx`这类表达式)：`access`为true=常开、false=常锁；`pass`为true=允许这个人通过、false=不允许，省略按true，
  按人登记优先于门的常开/常锁，见`Source/Core/map/door.md`；`remove_option`对门/市民/车辆都生效；`npc_navigate`的name/destination先按原样查，
  查不到再当表达式求值(mod在C++里生成的是现成的姓名/地址，脚本里可以写`$$self.name`这类表达式)。不认识的事件`type`抛
  `THROW_EXCEPTION(DataException, "Unknown event type")`(2026-11-28起每种事件和Change都有解析分支)，见
  `Dependence/story/event.md`/`change.md`"JSON分发"一节。`"place_holder"`分支
  `new PlaceHolderChange(obj["label"].AsString())`——`PlaceHolderChange`是一个"占位符"结构性
  节点，本身不代表任何真正的游戏效果，作用是在`sample.script`里标记一个位置，供`ScriptMod::
  WrapScript`用`FindLabel`按标签找到并原地替换成mod自己持有的真实`Change`（见
  `Dependence/story/script_mod.md`"典型用法"一节）——如果这个占位符没有被任何`WrapScript`
  重载替换掉，它会原样出现在`MatchEvent`的返回值里，
  `AForeverFrameworkActor::ApplyChange`遇到`PlaceHolderChange`直接跳过(不转给各域，也不打"未实现"日志)。
- **`Change`/`Event`/`Dialog`各字段统一是`std::string`（DSL源码文本），不预先`Parse`成
  `Expression`对象再存成员**——`Expression`树若被一个模块构造、另一个模块求值会导致跨模块
  堆损坏崩溃，完整原因见`Dependence/story/change.md`"字段类型是`std::string`"一节；所有
  调用点直接用`obj["xxx"].AsString()`取原始字符串，求值前才现场`Parse`。
- **`MatchEvent`收尾的拷贝顺序**：`WrapScript`返回的是mod堆上`actionStack`一层的引用，必须先拷贝进Core自己的
  vector再`AutoPop`，`AutoPop`之后引用失效。
- **`ReadMilestones`**：按`subsequences`建图（`premise`计数），`premise==0`的节点进`actives`；`caches`按路径缓存(`ClearCache()`每局开始清一次，见下)，
  同一文件只解析一次，多个Script实例共享里程碑本体（不持有所有权）。
  一个Script可以读多个文件(主线的`story_scripts`、mod的`milestoneNames`列表)，按里程碑名合并进同一张表，`subsequences`可以跨文件指。
  **跨文件重名**：后读的覆盖先读的(先读的那个从此不会触发，指向这个名字的前驱也连到后读的那个，存档按名字记的状态跟着胜出的那个)，打Warning写明名字和两个文件；
  几千个市民各自构造Script会把同一组文件读几千遍，所以每组(名字, 先读文件, 后读文件)只警告一次，`ClearCache`时清掉重新检查。同一个文件再读一遍不算重名。
  只警告不报错：重名是剧情写错，不会崩也不漏内存。共用脚本的里程碑名加前缀避开(`citizen_common.script`的`common_`)。同一个文件里的重名见下"载入失败的回收"(保留先出现的)。
- **`ClearCache()`**：释放`caches`里全部`Milestone`并清空，下次`ReadScript`重新读盘。UE在每局的"加载模组"阶段
  和菜单`ValidateAndStartGame`里各调一次，所以编辑器不重启、改过的`.script`下一局就生效。缓存里的`Milestone`被
  活着的`Script`裸指针引用，所以用`liveCount`(构造+1、析构-1)把关：还有`Script`活着时什么都不做并返回`false`。
- **`MatchEvent`的触发条件检查在`Milestone::MatchTrigger`内部完成**，不是`Script`这一层单独
  维护的循环，见`Core/story/milestone.md`"MatchTrigger"一节。

`BuildChanges`的分派(2026-11-25)：先用`FindChangeKind`把JSON的`type`换成`ChangeKind`(名字表在`Dependence/story/change.cpp`，不认识的名字抛`Unknown change type`)，再`switch (kind)`，每种一个`case`。以前是43个分支的`type == "..."`字符串比较链。每个种类都有`case`；`default`只在新加了`ChangeKind`却忘了加解析分支时走到，抛`InternalException`。
## 主线剧情.script的三个顶层字段

主线剧情`.script`文件（`Config::GetMainStoryScriptPaths()`列出的每一个，不是Job/Organization/Scheduler
各自读取的那些）额外支持三个和`"milestones"`平级的顶层字段（`name_reserve`还接受别名`names`，两者合并），均为可选（不写就是空/默认值，不影响老`.script`文件）：

- **`name_reserve`**：字符串数组，剧情作者显式列出脚本里会用到的姓名，
  `Populace::InitNames()`在生成市民之前把这些名字喂给`Name::ReserveName`占位，姓名生成器
  之后不会再生成同名结果，避免"脚本里写死的角色名"和"随机生成的市民名"撞名。
- **`global_settings`**：对象，任意键，值是JSON标量(布尔/整数/小数/字符串，对象/数组/null警告跳过)，
  `AForeverFrameworkActor::EnsurePlayerGenerated()`在新开局时逐个写进全局设置字典(`player/settings.md`)，
  多个主线脚本后者覆盖前者。Core自己认的键(目前只有`time_flow_ratio`，游戏时钟流速，默认`10.0`)会校验，不合法的警告并忽略。
- **`mod_dependences`**：字符串数组，元素是mod id(任意字符串，如`"building_residence_high"`)，
  声明主线剧情脚本依赖哪些mod。校验时不看id的格式，直接问全部Factory。
  `AForeverFrameworkActor::ValidateMainStoryDependencies()`在`BeginPlay()`最前面
  （生成任何东西之前）对`Registry::CheckModRegistered(id)`做全局OR匹配（20个Factory各查
  一次`CheckRegistered`），只要有一个id没被任何concept注册就`THROW_EXCEPTION`，交给
  `BeginPlay()`统一的`try/catch`处理（打日志+退出游戏，见`ForeverFrameworkActor.md`）。
  已知边界情况：多个concept注册了同名id(比如都叫`"empty"`)时，全局匹配下必然"通过"——现在各concept的占位id习惯写成`<concept>_empty`，实际不撞名，
  这是"id不带concept信息"这个前提本身带来的局限，不是bug。

**读取时机**：`name_reserve`必须在生成市民之前读到，但milestone的正式加载时机
（`EnsureStoryGenerated()`）在`EnsurePopulaceGenerated()`之后——这三个新字段都是纯JSON
数据，不需要等`ScriptMod`/`Story`对象就绪，`ReadScript`一次性把milestones+这三个字段
一起解析进`FileCache`（存进`caches`这份静态缓存），`GetNameReserve`/`GetGlobalSettings`/
`GetModDependences`三个静态方法各自"先`ReadScript`（命中缓存直接返回，不重复读盘/解析）
再取对应字段"，供`BeginPlay()`/`Populace::InitNames()`/`EnsurePlayerGenerated()`在
`Story`对象/milestone真正加载之前就能查询。

## 依赖关系

- 依赖：`Dependence/story/{expression,event,dialog,change,script_mod,script_factory}.h`、
  `Dependence/common/handle.h`（`RequestHandle`，`WrapScript`/`MatchEvent`透传）、
  `common/{utility,error,json}.h`、`Core/story/milestone.h`。
- 被谁依赖：`Core/story/story.h`（`Story::mainScript`/`systemScript`/`globalScript`，
  `Story::BroadcastGameStart`构造`request`传进`MatchEvent`）、
  `Forever/Framework/ForeverStoryFrameworkComponent.cpp`（间接通过`Story`）、
  `Core/populace/populace.cpp`（`InitNames()`调`GetNameReserve`）、
  `Forever/Framework/ForeverFrameworkActor.cpp`（`ValidateMainStoryDependencies`调
  `GetModDependences`，`EnsurePlayerGenerated`调`GetGlobalSettings`）。
- 存档`ScriptSaveCodec`依赖：`Script`（friend）、各个持有者的公开接口、`common/save.h`。
- `ScriptSaveCodec`被谁依赖：
  - `common/save.cpp`（`BuildArchive`，传入完整的 `SaveWorld`）；
  - `Forever/Framework/ForeverFrameworkActor.cpp`；
  - `Forever/Mod/ForeverSaveSubsystem.cpp`（`Forever.SaveRoundTrip`）。

## 没有ScriptMod的Script

`Script`的内容有两个来源：`.script`文件里的里程碑(数据)，和`ScriptMod`(一段C++钩子，`WrapScript`在匹配出一批动作之后有机会改写它们)。钩子是可选的：`Script(factory, id)`的`id`为空时不创建mod，`mod`成员是空指针，`GetType()`是空串，`WrapScript`把动作原样放行，存档里这条脚本的类型记成空串、没有mod状态。`id`非空但那个mod没注册/没启用时仍然抛`DataException`——点了名的mod拿不到是配置错误，不会悄悄变成"没有mod"。

所以Core不依赖任何具体的脚本mod：`Forever_Mod/Empty`的`script_empty`可以不启用。这是只对脚本这个concept做的决定——别的concept的mod就是那个东西的定义，必须存在；脚本的mod只是附加逻辑。(Core里另有两种对象也可以没有mod：内置物品`EstateAsset`/`VehicleAsset`、工坊内部的缓存`Storage`。)

## 载具/公交相关解析
`BuildEvent`解析`enter_stop`/`leave_stop`(stop)、`enter_vehicle`/`leave_vehicle`(vehicle/mode)；`BuildChanges`解析`board_vehicle`、`leave_vehicle`、`force_leave`。详见`Dependence/story/event.md`/`change.md`。

## 本次新增解析
`npc_revive`(name必填，health可选，缺省满血)；`create_timer`新增可选`mode`(absolute/relative/real/next)；`citizen_decease`触发条件见`Dependence/story/event.md`。

## MakeScript：script可为空
`MakeScript(factory, scriptModName, milestoneNames)`：两者都空返回nullptr(这个实例没有脚本，`GetScript()==nullptr`，也不挂弹选项的触发盒)；`scriptModName`为空但有里程碑时创建一个**没有ScriptMod的Script**(见下)。Vehicle/Job/Scheduler/Organization/Asset用它；`VehicleMod/JobMod/SchedulerMod/OrganizationMod/AssetMod::scriptModName`默认值是`""`。Room/Building/Zone的`MakeEntityScript`、Door/Cabin本来就是“没有里程碑/交互名则无脚本”。
新增解析：Event `get_asset`/`lose_asset`(过滤字段`asset_type`、`result`，JSON的`type`已是事件类型)；Change `pick_asset`(asset，缺省=所属资产)、`grant_asset`/`deduct_asset`/`drop_asset`(asset_type、count缺省1)。

## 玩家与经济相关的事件/Change
- 事件`npc_arrive`(name, address，空=不限)、`puzzle_result`(无过滤字段，结果字段用`$$local.<展平名>`读，见`event.md`)。
- Change `open_shop`(无参数)、`pay_wage`(amount表达式，单位分)；`spawn_npc`的`simulation`表达式(缺省false)。

- Change`jump_time`(`time`必填，`mode`可选)：解析为`JumpTimeChange`，见`Dependence/story/change.md`。

## 2026-11-16

`BuildEvent`新增`execute_task`/`task_complete`/`task_failed`，`BuildChanges`新增`assign_task`(`vehicles`是JSON数组，每项载入时按表达式做语法检查)(见Dependence/story的change.md/event.md)；表达式支持变量名内嵌`$$(...)`(expression.md)。

## throw_asset / spawn_effect / destroy_asset（2026-11-17）

`BuildEvent`新增`throw_asset`(`asset_type`可省略)；`BuildChanges`新增`spawn_effect`(`effect`/`scale`/`asset`都可省略)、`destroy_asset`(`asset`可省略)、`spawn_actor`(`assetPath`/`position`必填，`direction`/`scale`/`animPath`可省略，2026-11-18，2026-12-20改名)、`sound_effect`(`sound`/`position`/`asset`/`volume`/`pitch`，除`sound`外可省略，2026-11-18)。详见`Dependence/story/event.md`/`change.md`。

## weapon_fire / single_damage / area_damage（2026-11-17）

`BuildEvent`新增`weapon_fire`(`weapon_type`可省略)(当时还有弹射物专用的`projectile_hit`，2026-12-10换成通用的`actor_event`)；`BuildChanges`新增`single_damage`(`target`/`damage`/`source`/`weapon`/`part`)、`area_damage`(`position`/`radius`/`damage`/`occlusion`/`power`/`source`/`weapon`)，
`spawn_effect`多读`position`/`normal`。`ScriptOwnerKind`新增`Weapon`：`Weapon::EnsureScript`创建的武器脚本(稳定键`weapon:<武器id>`，不进存档)。详见`Dependence/story/event.md`/`change.md`。

## use_asset / satisfy_service（2026-11-18，2026-12-11 add_satiety换成satisfy_service）

`BuildEvent`新增`use_asset`(无过滤字段)，`BuildChanges`新增`satisfy_service`(`target`省略=玩家当前操控的市民，`category`，`count`)。详见`Dependence/story/event.md`、`change.md`。

`BuildEvent`新增`citizen_injured`/`flee_start`/`flee_end`，`BuildChanges`新增`citizen_flee`(缺name/from抛异常)。
2026-11-27：`BuildEvent`新增`player_decease`/`player_revive`(只有`name`过滤字段，可省略)，见`Dependence/story/event.md`。

## 短信与党首事件的解析(2026-11-28)
`BuildEvent`：`receive_sms`(from/to/label)、`party_leader_elected`/`party_leader_ended`(party/name)，都可省略。`BuildChanges`：`send_sms`(from/to必填，content/options/label可省略，options是表达式数组)。见`Dependence/story/event.md`、`change.md`。

## 存档(ScriptSaveCodec)

全部 Script 的运行时状态的存档读写，类名 `ScriptSaveCodec`，写成二进制段 `world.scripts`（段名定义在 `common/save.h`）。每个 Script 存：
- 每个里程碑的 `premise`；
- 活动里程碑列表 `actives`，按名字记，保持原顺序；
- 变量 `variables`，`ValueType` 按类型下标加值写出；
- ScriptMod 自己的状态。

### 关键设计

- **不在这里创建 Script**。读档时，各个持有者已经按原来的方式建好了 Script：
  - 门：Door 构造函数；
  - 组织、岗位：Organization/Job 构造函数；
  - Scheduler、车辆：各自的构造函数；
  - 主线：`Story::Init`。

  它们读的是同样的 `.script` 文件。这里按持有者的稳定键找到对应的 Script，把状态覆盖回去：

  | 持有者 | 键 |
  |---|---|
  | 主线、系统变量池、全局变量池 | `story.main`、`story.system`、`story.global` |
  | 门 | `door:<门id>` |
  | 电梯轿厢、电梯门口 | `elevator_cabin:<交互名>`、`elevator_front:<交互名>` |
  | 建筑、园区、房间 | `building:<名>`、`zone:<名>`、`room:<房间地址>` |
  | 资产（玩家身上/地上/房间里带脚本的，含容器内容） | `asset:<资产名>` |
  | 组织 | `org:<组织下标>` |
  | 岗位 | `job:<组织下标>:<岗位下标>` |
  | Scheduler | `scheduler:<市民下标>` |
  | 车辆 | `vehicle:<车名>` |

  按键排序写出。找不到持有者、或者持有者现在用的 ScriptMod 类型和存档时不同的条目跳过并打警告。
- **读档跳过 game_start**。这一段存在时，`AForeverFrameworkActor::EnsureStoryGenerated` 不再广播 game_start：脚本已经在存档时的进度上，game_start 里做过的事在存档里都已经是结果，包括：
  - 给市民、车辆、门加交互选项；
  - 随机交给玩家一个市民；
  - 各个 milestone 的推进。

  对应地：
  - 门、市民、车辆的交互选项改为由地图、人口、交通段按存档恢复；
  - 玩家操控谁由 UE 段恢复（`AForeverFrameworkActor::RestoreControlledPawn`）。
- **里程碑结构不存**。里程碑本身（触发、对话、后续）来自 `.script` 文件缓存。这里只存每个节点的 `premise`，`subsequents` 指针由 `ReadMilestones` 重新建好。

### 补充说明
- 对话队列进行中、谜题进行中时拒绝保存（P6），因为这些中间状态不存。
- 段末尾在 Story 计时器之后是对话历史（`DialogHistory::Save/Load`，2026-12-13），见 `dialog_history.md`"存档"。

## request_get / request_post 的解析(2026-11-28)
`BuildChanges`读`request`(必填，载入时对照`RequestImplement::GetTypes`/`PostTypes`检查类型和方法)、`params`(可选，必须是对象，字符串叶子逐个检查表达式语法，`WriteCompact`存成源码)、`variable`(可选)。`remove_value`多读一个可选的`recursive`(布尔表达式)。
`Script::RemoveValue(name, recursive)`：不递归只删这一个键；递归时遍历变量表，删掉`name`本身和以`name.`/`name[`开头的键。见`Dependence/story/change.md`。

## 载入失败的回收(2026-11-28)
剧情写错(不认识的事件/Change类型、`request_get`请求类型不对等)时解析函数抛`DataException`，这时已经`new`出的本体都要释放，否则每次载入失败漏一整份里程碑。
`script.cpp`匿名命名空间里的`DeleteOnThrow<T>`(托管一个`vector<T*>`)和`OptionsGuard`(托管分支段还没交给`Dialog`的选项及其嵌套内容)负责，交给持有者后置`released`：
- `BuildEvent`/`BuildChanges`/`BuildDialogs`各托管自己的结果；`BuildDialogs`里`Dialog`一`new`就进结果列表(已加进去的分支段由`Dialog::~Dialog`连带释放)，每个选项的嵌套changes/dialogs先各自托管、进了`options`归`OptionsGuard`。
- `ReadScript`逐个建triggers/changes/dialogs再构造`Milestone`(不写成构造参数：参数求值顺序不定，后一个抛异常时无从回收前一个)，已建好的`Milestone`由局部的`MilestoneGuard`托管到存进`caches`为止，失败的文件不进缓存。
- 同名里程碑只保留第一个，后面的直接释放并打Warning(原来是悄悄漏掉)。
CoreTest `save`套件`CheckScriptLoadFailureCleanup`把一份在第二个选项的嵌套Change里写错的脚本连续载入2000次，看进程私有内存(去掉回收时涨约95MB)。

## actor_event（2026-12-10）

`BuildEvent`新增`actor_event`(`name`可省略)→`ActorEvent`，说明见`Dependence/story/event.md`；`projectile_hit`删除。`spawn_actor`多读两个可选字段`speed`/`lifetime`。

`Script::ParseChanges(root)`(public static)：把一个JSON数组(条目写法同"changes")解析成`Change`，返回的对象归调用方。给不经过脚本文件、直接执行Change的调用方用(UE层`UForeverChangeLibrary::ApplyChange`)。内部就是`BuildChanges`，未知type/缺字段照样抛`DataException`。

## 运行时补发game_start(2026-12-13)

- **为什么**：game_start只在开局广播一次(读档不广播)，之后运行时新建的带脚本对象——迁入/出生/`spawn_npc`的市民(Scheduler脚本)、
  组织扩招新建的岗位(Job脚本)、`grant_vehicle`新分配的载具(Vehicle脚本)——原来永远收不到game_start，脚本里game_start做的事
  (加交互选项、建上下班计时器、分配私家车……)都不会发生。
- **队列在Core**：`Script`的静态`startQueueEnabled`+`pendingStarts`(deque)。`SetStartQueueEnabled(true)`之后**构造**的每个Script都登记进队尾，
  析构时自动摘掉(所以队列里永远没有悬空指针)；`SetStartQueueEnabled(false)`清空。`PopPendingStart()`逐个取出最早的一个。
  不管是哪种对象的脚本都登记，跳不跳过由取的一方决定；队列不存档(登记到补发之间最多隔一帧)。
- **开关时机**：UE开局`UForeverStoryFrameworkComponent::BroadcastGameStart`广播完全部脚本后打开；读档成功恢复脚本状态(`ScriptSaveCodec::Load`)后打开
  (存档里的脚本都收过game_start)；`Story::~Story`关掉(一局结束，静态状态不留到下一局)。开局广播之前建的脚本(地图、组织、市民、开局分配的车)不登记，
  它们由开局广播覆盖——开局广播里`grant_vehicle`新建的车也是：载具排在组织/市民之后遍历，那时已经在表里了。
- **补发**：`UForeverStoryFrameworkComponent::StartPendingScripts`，`AForeverFrameworkActor::Tick`和跳时间的每一步都在`StepWorld`之后调。
  逐个`PopPendingStart`、发`GameStartEvent`给它自己(`BroadcastToScript`)；补发时新建的脚本排到队尾、同一次接着补发(上限10万个防死循环)。
  物品脚本跳过(物品有自己存档的`scriptStarted`，`StartAssetScript`补发)；武器脚本跳过(开局也不发)。
- CoreTest：`CheckScriptStartQueue`(suite_save)测登记顺序、析构摘除、关闭清空。测试世界不打开队列(没有运行时补发)。

## 对话的record解析和Dialog→Milestone对照表(2026-12-13)

- `BuildDialogs`读三处`"record"`(Dialog、台词、选项，JSON字面量，缺省true)，含义见`Dependence/story/dialog.md`"历史记录"。台词的`label`/`voice`可以不写(缺字段=空)。
- `FindDialogMilestone(const Dialog*)`(静态)：顶层Dialog(milestone的dialogs里那几段，不含选项分支里嵌套的)属于哪个Milestone，不是脚本文件里的(mod注入的)返回nullptr。`ReadScript`登记每个成功加入缓存的milestone的顶层Dialog，`ClearCache`清空。UE层`ProcessScriptActions`按它把同一个milestone一次触发的几段对话归成对话历史里的一组，见`dialog_history.md`。

## 菜单只读依赖与脚本销毁通知

- `TryReadModDependences(path, deps, error)` 只解析 JSON 根节点并校验 `mod_dependences`，不构造里程碑、不写 `caches`、不抛数据异常。菜单依赖锁定使用它；完整开局校验仍用 `ReadScript`。
- `SetDestroyedCallback`/`ClearDestroyedCallback` 给宿主一个按 Script 指针身份清理的回调点（当前只有 UE 对话系统用）。`~Script` 先通知再释放 mod，回调不得解引用该 Script。
