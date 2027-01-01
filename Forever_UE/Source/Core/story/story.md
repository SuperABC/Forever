# story.h / story.cpp

## 职责

`Story` 是 Script → Milestone → Event/Dialog/Change 架构的聚合入口：持有主线 Script、系统/全局变量池、游戏时间/现实时间计时器和对话历史，负责 `GameStart` 广播、本域识别的 `Change` 执行、计时器存储和脚本请求的执行。全局消息的广播/队列不在这里。

## 持有的脚本与初始化

- `Story()` 在初始化列表把 `ScriptFactory& scriptFactory` 绑定到 `Registry::Get().GetScriptFactory()`。mod 的发现/注册由 `Registry` 管理：Registry/Factory 是进程单例，mod DLL 在开局加载、一局结束卸载（见 `common/registry.md`），`Story` 不自己加载 mod。
- `Init()` 从 `Config::GetMainStoryScriptModName()` 读 `main_story`。该字段为空、或它指向的 ScriptMod 没有注册/启用时抛 `DataException`，不创建任何池，也不允许无主线运行；菜单开局校验会先拦截这种情况，这里是无 UE 测试和直接进关卡的 Core 兜底。主线有效时创建 `systemScript`、`globalScript`、`mainScript`，三者都用同一个主线 ScriptMod，然后对 `Config::GetMainStoryScriptPaths()`（`story_scripts` 列表，按顺序）里的每个文件调 `mainScript->ReadMilestones`，把所有文件的里程碑合并进这一个主线 Script。没有配置列表就是没有主线里程碑，不兜底到固定名字的脚本；`main_story` 只决定 ScriptMod，不决定读哪些文件。没有 ScriptMod 的脚本规则见 `script.md`“实例、所有者与脚本缓存”。
- `systemScript`：`system.` 前缀路由的目标，脚本只读、只由 C++ 写；不加载里程碑，只是 `Container` 变量池。只对它打开 `Script::SetRandomSource(true)`：读 `$$system.random` 每次都从 `core.story` 随机流取一个新的非负整数 `[0, 2^30)`（CoreTest 同种子可复现；UE 里事件顺序有扰动，不保证每次一致）。表达式没有取整/补零函数，脚本用 `%` 取范围；要两处用同一个随机值就先 `set_value` 存进 `self.` 变量。`system.adult_age` 是Core固定成年年龄`kAdultAge`，和C++判断同源，在`Story::Init`创建系统池时写入。
- `globalScript`：没有前缀的变量（`$$x`、`set_value` 的变量名等）路由到这里，脚本可读可写。
- `DialogHistory dialogHistory`：一局的对话历史，UE 层排队对话时写入，随 `world.scripts` 存档，见 `dialog_history.md`。`GetDialogHistory()` 暴露读写引用。

## `BroadcastGameStart`

```cpp
void BroadcastGameStart(const std::function<void(const std::vector<ScriptAction>&,
    const ScriptContext&)>& onActions, RequestHandle* request);
```

`mainScript` 为空时直接返回、不调用回调。否则构造栈上的 `GameStartEvent` 和 `ScriptContext`（`self=mainScript`、`system`/`global` 两个池、`local=&event`），`mainScript->MatchEvent` 后**同步**调用回调交出动作和 context。用回调而不是返回值，是因为 `context.local` 指向函数栈上的 `GameStartEvent`：返回值若被调用方留到函数返回后处理，`local` 就是悬垂指针；在事件对象仍活着的调用帧内处理完，同类的其他有字段事件广播也可照此模式写。

`request` 自己不在 `Story` 解读，只是原样转发给 `script->MatchEvent(..., request)`，再透传到 `mod->WrapScript`；要查询 Core 的 mod 通过它拿 `RequestHandle`（UE 调用方现场构造 `RequestImplement`，见 `common/implement.md`）。

## `ApplyChange`

按种类分派（`ChangeCast`），`Story` 认识：

> 注意：统一执行入口已经搬到 `ScriptRuntime::ApplyChange`（见 `runtime.md`）：condition、`for_range`、`global_message`、`hire_npc`、`transfer_money`、请求、计时器、七域转发和 host 效果分派都在那里；本函数只保留 `Story` 自己的变量修改。
- `SetValueChange`：变量名按 `ResolveVariableName`（和读 `$$x` 同一条规则）决定写到哪；`self.user.xxx` 写 `context.self` 当前脚本自己的变量，没有前缀的写 `context.global`；`system.`、`local.` 和 `self.` 下除 `user.` 外的程序维护名（`name`/`address`/`task` 等）只读，警告并忽略。值用 `EvaluateExpression(setValue->GetValue(), context)` 现场求值。
- `RemoveValueChange`：同一套前缀规则，把变量从变量池里整个去掉；`recursive` 为真时连同展平出的 `x.a`、`x[0].b` 等子变量一起删（只按前缀加 `.`/`[` 匹配，不误删 `x_y`/`xy` 这类同前缀变量）。
- `DeactivateMilestoneChange`：停用执行它的脚本自己的同名里程碑，之后可被别的里程碑的 `subsequences` 重新激活(正常`drop`的里程碑是永久完成，不会被重新加回)。

其余类型返回 `false`。`Change` 是纯数据类；UE 的 `AForeverFrameworkActor::ApplyChange` 是统一消费入口，依次转发给 map/populace/society/industry/traffic/story/player 七个域各自的认识分支，都不认识时由框架 Actor 写“未实现”警告，见 `Forever/Framework/ForeverFrameworkActor.md`。`ApplyChange` 只收 `Change*` 和 `ScriptContext`，不发请求。

## `ApplyGetRequest` / `ApplyPostRequest`

`static void ApplyGetRequest(const RequestGetChange&, const ScriptContext&, RequestHandle&)` 和 `static void ApplyPostRequest(const RequestPostChange&, const ScriptContext&, RequestHandle&)` 分别执行 `request_get`/`request_post`：`params` 源码里的字符串叶子按 `context` 求值成 JSON 标量，调用句柄的 `Get`/`Post`，拿到状态码和响应。接收变量（`variable`）按和 `set_value` 相同的可写规则找目标；可写时先 `RemoveValue(key, true)` 清掉上次结果，再把状态码写到 `key`，响应用 `FlattenJson` 展平成 `key.xxx` 等子变量。接收变量为空只发请求不写；不可写的名字警告后不写。请求句柄由调用方给（UE 现场构造 `RequestImplement`，测试可给假的），所以不放进 `ApplyChange`。字段和展平规则见 `Dependence/story/change.md`“request_get / request_post”。

## `Tick`

空实现，保持“每个 Core 域都有 Tick”的形状：`WorldStep::Step` 在最后调用它，`Story` 域目前没有需要按步处理的核心逻辑。GameStart 广播走 `BroadcastGameStart`；计时器的归属解析、到点取事件并给所属脚本发 `TimeUpEvent` 都在 Core 的 `ScriptRuntime`（`runtime.md`），这里只保留计时器本体存储和 `PopExpiredTimers`。

## 计时器

`Story` 持有 `StoryTimer{target, name, ownerKey, realTime, remaining}`。游戏时间计时器放在按 `target` 排序的 `multimap<Time, StoryTimer>`（`gameTimers`），另有 `(name, ownerKey) -> 迭代器` 的 `timerIndex` 索引，保证同一归属脚本下同名计时器只留一个，创建/删除 O(log n)；现实时间计时器数量少，另放 `vector<StoryTimer> realTimers`。`ownerKey` 是 `ScriptSaveCodec` 的稳定键（`story.main`、`scheduler:<i>`、`vehicle:<名>` 等），不存 `Script*`：持有者可能被销毁或读档重建，到时按键查脚本，查不到就丢弃。

Core 接口与脚本语义：

- `CreateTimer(name, target, ownerKey)` 设置/改写一个游戏时间计时器；`RemoveTimer(name, ownerKey)` 只删该 owner 下同名的一个；`CreateRealTimer(name, seconds, ownerKey)` 创建现实时间计时器；`AdvanceRealTimers(deltaSeconds)` 每帧从 `remaining` 扣现实秒；`PopExpiredTimers(now, maxCount=SIZE_MAX)` 取出并删除所有已到期项。
- `PopExpiredTimers` 先处理现实时间计时器（按 `remaining` 从小到大，已到期的全取，**不占 `maxCount`**），再按到时时刻顺序取游戏时间计时器，最多 `maxCount` 个，其余留在队首下次再取。现实计时器优先是因为整点成千上万个岗位计时器同时到期会占满每帧名额，现实计时器排在后面会被饿住；它们数量少。UE 的 `FireExpiredTimers` 每帧先 `AdvanceRealTimers`，再按 `kMaxStoryTimersPerFrame`（16）取游戏时间计时器；跳时间循环也会调 `PopExpiredTimers`。
- `GetTimers()` 返回全部计时器（游戏时间按到时先后在前，现实时间在后），`ClearTimers()` 清空，`RestoreTimer()` 逐个还原，供 `ScriptSaveCodec` 读写。

脚本层的 `create_timer`/`remove_timer` 解析在 UE 层（`UForeverStoryFrameworkComponent::ApplyCreateTimer/ApplyRemoveTimer`），因为要解析归属和模式：

- **归属**：省略 `category` 时归执行这个 change 的脚本自己。`category` 可以指定 `global`/`main`（全局/主线）、`citizen`（名叫 `label` 的市民的 Scheduler）、`vehicle`/`door`/`elevator`（名叫 `label` 的车辆/门/电梯交互名）、`zone`/`building`/`room`（园区/建筑/房间自己的脚本，`label` 写名字或地址）。目标脚本找不到时写警告不建。`remove_timer(name)` 只删执行它的脚本自己名下的同名计时器。
- **`mode`**（表达式，缺省 `absolute`）决定 `time` 怎么解释：
  - `absolute`：游戏内绝对时刻，必须带完整日期（`Time::TryParse` 能识别的写法）；已经过去（`<= now`）的忽略并警告，只写钟点无效（用 `next`）。
  - `relative`：游戏内相对时长，在**当前游戏时间**上加 `time`（如 `"00:00:04"` 或 `"0年1月1日0时0分4秒"` 都是 4 游戏秒后）。
  - `real`：现实相对时长，`time` 换算成现实秒交给 `CreateRealTimer`，由每帧的 `AdvanceRealTimers` 扣；没有“现实绝对时间”。游戏时间约为现实的 120 倍，需要几秒现实延时就用 `real`。
  - `next`：游戏内未来某天的某个钟点。日期部分按“相对 0 年 1 月 1 日的天数”解释（支持 `2月10日`=40 天、`1月40日`=39 天，日期不限范围），时间部分是绝对钟点；钟点**不晚于**当前钟点（早于或正好等于）则天数再加一，结果总在未来。例：现在 10 点，`1日8点`=明天 8 点、`2日8点`=后天 8 点、`1日11点`=当天 11 点、`1日10点`=明天 10 点；只写钟点 `"08:00:00"` = 下一次 8 点。等于也算明天，避免在 `time_up` 里用 `next` 重设同一钟点时，跳时间恰好落在整点导致同一时刻无限重复触发。写脚本注意：随机抽时刻的计时器到点后不要在同一个窗口里给自己重抽 `next`（抽到更晚的当天会再触发），要让另一个计时器重建它。
  `relative`/`real`/`next` 的时间文本由 `ParseTimerOffset` 解析（`[Y年]M月D日[ H:M:S或H时M分S秒]`、`YYYY-MM-DD[ H:M:S]`、`H:M:S`），不走会校验日期范围的 `Time`；解析失败警告并忽略。
- `time_up` 事件只发给归属脚本（`name` 留空 = 这个脚本的任何计时器），脚本里用 `local.name` 读计时器名；到时后计时器即删除，要重复就在 `time_up` 里再建。
- 计时器随 `world.scripts` 段保存：在全部 Script 状态之后、对话历史之前，记录 name、ownerKey、target、`realTime` 标志和 `remaining`。
- `jump_time` 和 `create_timer` 共用 `ResolveTimerTarget`：过去的 `absolute`、`relative` 算出不晚于现在的目标都静默不执行；`jump_time` 不支持 `real`（警告并忽略）。跳时间期间到时的游戏时间计时器、每日经济/工业/移民、月结、天气、公交等照常发生；`jump_time` 的 `next` 规则同上。写脚本时注意：跳期间会话/小游戏等 UI 被黑屏盖住，不要在会被跳过的 timer 里弹对话；循环计时器间隔不要小于单步上限（1 游戏小时）。

## `spawn_npc`

运行中新增一个市民，`AForeverFrameworkActor::ApplySpawnNpc` 处理（需要 Populace/Map 等域，属于 UE 层分支）：

- 必填 `name`，重名跳过并警告。`gender`/`birthday`/`height`/`weight`/`avatar` 是基础属性，都是表达式、都可省略：不写时用他的日程 mod 声明的值（`Dependence/populace/scheduler_mod.md`“基础属性”），写了覆盖日程 mod。性别和生日在脚本与日程 mod 两边都没有时就不创建并警告。`gender` 写 `male`/`男` 或 `female`/`女`（其它非空值按女性处理并警告）；`birthday` 要带日期（`Time` 能识别的写法），写了但解析不了就跳过并警告。
- `height` 是成年身高（厘米）、`weight` 是成年体重（公斤），数字；空或非正数 = 未指定，两边都没指定时主程序按性别的标准值随机。身高体重按年龄从成年值推算，见 `Core/populace/citizen.md`“身高体重”。
- `avatar` 是头像图片或骨骼网格路径，语义见 `Citizen::GetAvatar`：`/` 开头是 UE 贴图或骨骼网格，否则是 `Resource/Avatars/` 下不带扩展名的相对路径（对应 `...png`）；都不指定是默认小白人 + 按性别的自动头像。图片由 UE 的 `UForeverAvatarSubsystem` 加载，找不到会回退自动头像并警告。
- 可选 `scheduler`（Scheduler 类型 id；省略时和开局一样按权重随机）、`home`（房间地址，住进去并把家和当前位置都设成这里，见 `Map::SettleCitizen`）、`exclusive`（独占 `home` 的布尔表达式，真=先把那里的普通住户搬走，剧情角色不赶）、`simulation`（是否参与社会模拟，缺省 false；参与才求职/领补助/结婚等，见 `Citizen` 文档）。
- `deposit` 是存款金额表达式（数字，单位元，转成分）：省略、不是数字或为负数时使用随机开局资金；账户无论是否 simulation 都开（被玩家操控时直接有钱用）。
- 省略 `home` 的市民没有位置，不会在场景里出现，要用 `npc_teleport` 把他放到某个房间。`scheduler` 的脚本和他自己的其他脚本一样，若在补发队列开启之后构造会排队收到 `game_start`（见 `script.md`“运行时补发game_start”）。
- `nick`/`phone`/`jobs` 能被解析到 `SpawnNpcChange`，但目前 `ApplySpawnNpc` 不使用，不写进市民。新市民追加在 `Populace::citizens` 末尾、随存档保存。脚本里要用的名字最好写进主线脚本的 `names`（`name_reserve`），避免和随机生成的市民重名。

## 剧本文件路径

`.script` 文件的实际目录由 `config.json` 的 `resource_paths` 决定，`Config::AddResourcePath` 按扩展名扫描；按 bare 文件名（不含路径和扩展名）用 `Config::GetScriptPath` 反查实际路径，见 `config.md`“资源目录、脚本与布局”。主线脚本文件由 `story_scripts` 另外明确列出，经 `Config::GetMainStoryScriptPaths` 取得（可以不在 `resource_paths` 里）。`main_story` 只选主线 ScriptMod。

## 依赖关系

- 依赖：`script.h`、`script_factory.h`、`common/registry.h`、`common/config.h`（`GetMainStoryScriptModName`/`GetMainStoryScriptPaths`/`GetScriptPath`）、`common/handle.h`（`RequestHandle`）、`story/event.h`（`GameStartEvent`）、`story/change.h`（`SetValueChange`/`RemoveValueChange`/`DeactivateMilestoneChange`/`RequestGetChange`/`RequestPostChange`）、`common/utility.h`、`common/json.h`。
- 被谁依赖：`Forever/Framework/ForeverFrameworkActor.cpp`（持有 `Story*`，生命周期同 Map/Populace；调用 Init/BroadcastGameStart/Step 等）、`Forever/Framework/ForeverStoryFrameworkComponent.cpp`（广播并转发动作、计时器、请求等）、`Core/common/step.cpp`（`Story::Tick`）、`Core/story/script.cpp`（`ScriptSaveCodec` 读写计时器和对话历史）。
