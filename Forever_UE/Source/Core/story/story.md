# story.h / story.cpp

## 职责

`Story`是Script->Milestone->Event/Dialog/Change架构的聚合入口，负责GameStart广播、
`SetValueChange`执行、计时器和对话历史。不包含全局消息队列等功能（见"待办"）。

## 持有的内容

- `ScriptFactory& scriptFactory`：引用成员，构造函数初始化列表里绑定
  `Registry::Get().GetScriptFactory()`——mod dll的发现/注册只在整个UE进程生命周期里跑一次，
  统一挂在`Registry`（见`Source/Core/common/registry.md`），不是每个`Story`实例各自持有一份。
  用哪个ScriptMod由`config.json`的`main_story`决定(必须在`"script_mods"`里启用)；没指定ScriptMod的
  实体脚本就是不带mod(`script.md`"没有ScriptMod的Script")，不依赖任何具体的脚本mod。
- `Script* mainScript`：主线剧情Script——一份剧本只能由一个Script表示，`Init()`从
  `Resource/Story/test.script`读取。
- `Script* systemScript`：`system.`前缀路由的目标（见`Dependence/story/expression.md`"ScriptContext"一节），
  脚本只读、只由C++写；不加载任何milestone，纯粹当`Container`变量池用。
  **`$$system.random`**(2026-12-12)：每读一次返回一个新的非负整数[0, 2^30)，从`core.story`种子流取(`Script::SetRandomSource`，只对systemScript打开)。CoreTest同种子可复现；UE里事件先后有扰动，不保证逐次一致。表达式没有取整/补零函数，脚本里用`%`取范围，要两处用同一个随机值就先`set_value`存进`self.`变量。例：上下班随机时刻见`Resource/Story/job_*.script`。
- `Script* globalScript`：全局变量池，没有前缀的变量(`$$x`、`set_value`的`variable`)路由到这里，脚本可读可写。
- 计时器：`gameTimers`/`timerIndex`/`realTimers`，见下"计时器"。
- `DialogHistory dialogHistory`(2026-12-13)：一局的对话历史，UE层排队对话时写入，随`world.scripts`存档，见`dialog_history.md`。

## `ScriptModName`从`config.json`的`"main_story"`字段读

`Story::Init()`从`Config::GetMainStoryScriptModName()`（读`config.json`的`"main_story"`
字段）拿到`scriptModName`，字段缺失或对应ScriptMod没有注册时跳过初始化（`mainScript`等保持nullptr）。
否则用它创建`systemScript`/`globalScript`/`mainScript`三个`Script`，再对`Config::GetMainStoryScriptPaths()`
的每个文件调`mainScript->ReadMilestones`（见文末"主线读取全部 story_scripts"）。

## `BroadcastGameStart`用回调而不是直接返回`vector<ScriptAction>`

```cpp
void BroadcastGameStart(const std::function<void(const std::vector<ScriptAction>&,
    const ScriptContext&)>& onActions, RequestHandle* request);
```

`request`自己不解读，只是原样转发给每个`script->MatchEvent(&event, context, request)`（进而透传到
`mod->WrapScript`）——mod侧要用`RequestHandle`向Core发起查询（唯一的例子是"随机挑一个citizen"，
见`Dependence/story/script_mod.md`），必须先能拿到这个句柄，`Story`这一层只是编排调用的中间人，
不需要关心`request`具体指向哪个`RequestHandle`实现（调用方`UForeverStoryFrameworkComponent::
BroadcastGameStart`现场构造一个`RequestImplement`传进来，见`Core/common/implement.md`）。

用回调而不是返回值，是因为`ScriptContext.local`指向函数栈上的局部`GameStartEvent`——如果把
`vector<ScriptAction>`和`ScriptContext`直接返回给调用方、让调用方以后再处理，`local`就会变成
悬垂指针（`GameStartEvent`随函数返回被析构），一旦剧情内容用到`local.xxx`就是use-after-free。
改成回调、在`GameStartEvent`还活着的这个函数调用帧内**同步**处理完，从根源上避免这个问题；
`GameStartEvent`当前没有字段，这次用不用回调都不出问题，但任何有字段的事件（比如
`GlobalMessageEvent`）一旦被用同样的模式广播就会踩到这个坑，所以统一按这个模式写。

`mainScript`为空（`Init()`没有成功创建，比如`main_story`没配对）时`BroadcastGameStart`
直接返回，不调用`onActions`。

## `ApplyChange`

按种类分派(`ChangeCast`)，目前只有`SetValueChange`分支真正执行：变量名按`ResolveVariableName`
(和读`$$x`同一条规则)决定写到哪——`self.`前缀写`context.self`(当前脚本自己的变量)，没有前缀写
`context.global`(全局变量)；`system.`(系统变量，只由C++写)和`local.`(事件字段)脚本不能写，忽略并打警告；值是`EvaluateExpression(setValue->GetValue(),
context)`——`GetValue()`返回的是`std::string`（DSL源码文本，不是预先解析好的`Expression`
对象），`EvaluateExpression`现场`Parse`+求值一步到位，原因见`Dependence/story/change.md`
"字段类型是`std::string`"一节。
`RemoveValueChange`同一套前缀规则，`recursive`为真时连同展平出来的子变量一起删；`DeactivateMilestoneChange`停用执行脚本自己的里程碑。
其余类型返回`false`(不认识)。这个分派函数是`Story`的方法而不是`Change`类自己的虚方法——`Change`是
纯数据类。`AForeverFrameworkActor::ApplyChange`是统一的Change消费入口，转发给`map`/`populace`/`society`/
`industry`/`traffic`/`story`/`player`七个域各自的`ApplyChange`，每个域返回自己认不认识这个类型，七个域都不
认识时由FrameworkActor打一条"未实现"警告(`UE_LOG`)，详见
`Source/Forever/Framework/ForeverFrameworkActor.md`"统一的Change消费入口：`ApplyChange`"一节。

## `Tick`：占位，保持"每个Core域都有Tick"的形状一致

空实现——`AForeverFrameworkActor::Tick`每帧会挨个调用`map`/`populace`/`society`/`industry`/
`traffic`/`story`六个域各自的`Tick`，`Story`域目前没有需要每帧处理的逻辑（GameStart广播走
`BroadcastGameStart`，只在开局调用一次，不是每帧），等Story域真的有每帧要处理的东西（比如
milestone超时之类）时再补内容。

## 计时器

`Story`持有`StoryTimer{target, name, ownerKey, realTime, remaining}`。脚本里这样用：

- `create_timer`(name、time必填，category/label可选，都是表达式)：
  - **time**：带日期(如`"2024-05-01 08:00:00"`)是绝对时刻；只写时间(`"08:00:00"`，必须是时:分:秒)是下一次到这个钟点——今天还没过就是今天，已经过了(含正好等于现在)就是明天。和老工程一致，到时只触发一次，要每天重复就在`time_up`里再建一次。
  - **归属**：省略category时计时器归执行这个change的脚本自己。category可以指定别的脚本：`global`/`main`=主线，`citizen`=名叫label的市民的Scheduler，`vehicle`/`door`/`elevator`=名叫label(交互名)的车辆/门/电梯。`zone`/`building`/`room`=园区/建筑/房间自己的脚本，label写名字(`$$self.name`)或地址(`$$self.address`)都行。
  - 同一个归属脚本下同名的计时器只保留一个，再建一次就是改到时时刻。
  - 实现：游戏时间计时器放在按到时时刻排序的`multimap`(红黑树)里，`PopExpiredTimers`每帧只弹队首，不扫全表；`(name, ownerKey)`索引保证同名只留一个，创建/删除O(log n)。现实时间计时器少，另放vector，`PopExpiredTimers`先弹它们且不占每帧名额(2026-11-19：之前排在游戏时间计时器后面，整点几千个岗位脚本到时把名额占满，手雷引信会延迟爆炸好几秒)。归属脚本的查找(`FindScriptByKey`/`FindScriptKey`)对岗位脚本直接按键解析，不重建全部脚本。每帧最多弹出16个到时的游戏时间计时器(`PopExpiredTimers`的maxCount，常量`kMaxStoryTimersPerFrame`)，其余留到后面几帧。
- `remove_timer`(name)：只删执行这个change的脚本自己名下的同名计时器。
- `time_up`(name可选，留空=这个脚本的任何计时器)：到时**只发给归属脚本**，不广播。脚本里用`local.name`读计时器名。

实现分工：
- 归属用`ScriptSaveCodec::CollectScripts`的稳定键记录(`story.main`/`scheduler:<i>`/`vehicle:<名>`/...)，不存`Script*`，持有者被销毁或读档重建都不会悬垂，到时按键查不到就丢弃。
- 解析归属要用到全部域，所以`create_timer`/`remove_timer`在`AForeverFrameworkActor::ApplyChange`的UE层分支里转给`UForeverStoryFrameworkComponent::ApplyCreateTimer/ApplyRemoveTimer`。
- `AForeverFrameworkActor::Tick`在`Story::Tick`之后调`FireExpiredTimers`，按到时先后发`time_up`。
- 存档写在scripts段末尾(`script`)。

## spawn_npc

运行中新增一个市民，`AForeverFrameworkActor::ApplySpawnNpc`处理(要用到Populace/Map/PopulaceFramework三方，放在UE层分支)：

- 必填`name`。`gender`/`birthday`/`height`/`weight`/`avatar`是这个人的基础属性，都是表达式、都可以不写：**不写的用他的日程mod声明的**(`Dependence/populace/scheduler_mod.md`"基础属性")，写了的覆盖日程mod的，所以可以造出和日程mod声明不一样的人。性别或生日两边都没有就不建这个人并警告。
- gender写`male`/`男`或`female`/`女`(其它非空值按女性处理并警告)；birthday要带日期，`Time`能识别的写法都行(如`"2000-08-31"`、`"2000年8月31日"`)，写了但解析不了就跳过并警告。重名也跳过。
- `height`是成年身高(厘米)、`weight`是成年体重(公斤)，数字；两边都没指定时主程序按性别的标准值随机。现在的身高体重按年龄从成年值推算，见`Core/populace/citizen.md`"身高体重"。
- 可选`scheduler`(Scheduler类型id，省略时按权重随机，和开局一样)、`home`(房间地址，住进去，家和当前位置都设成这里，见`Map::SettleCitizen`)、`exclusive`(独占`home`，先把那里的普通住户搬走)、`simulation`(是否参与模拟)，后两个见`Dependence/story/change.md`。
- 省略home的市民没有位置，场景里不会出现，要用`npc_teleport`把他放到某个房间。
- `avatar`是头像图片或骨骼网格：图片写`Resource/Avatars/`下不带扩展名的相对路径，如`"custom/hero"`，对应`Resource/Avatars/custom/hero.png`(128x128 PNG)，或`/`开头的UE贴图；`/`开头且是骨骼网格时直接当角色(骨骼要和主程序的人物骨架一致)。两边都没指定=小白人加自动头像(随机编号，按性别取`male/`或`female/`目录里的图)。存进`Citizen::avatar`，见`Citizen::GetAvatar`。图片本身由UE侧`UForeverAvatarSubsystem`加载，文件找不到时回退自动头像并警告。
- `nick`/`phone`/`jobs`能解析但目前不生效——Citizen还没有这些字段。
- 新市民追加在`Populace::citizens`末尾，随存档保存；他的Scheduler脚本不会补发game_start；不登记任何人际关系。脚本里要用的名字最好写进主线脚本的`names`(name_reserve)，避免和随机生成的市民重名。

## 剧本文件路径

`Resource/Story/*.script`，实际存放位置由`config.json`的`"resource_paths"`决定，按bare文件名经
`Config::GetScriptPath`反查，`Config::AddResourcePath`只按`.script`扩展名扫描（见`config.md`）。

## 依赖关系

- 依赖：`script.h`、`script_factory.h`、`common/registry.h`（`Story`构造函数绑定
  `scriptFactory`，见`registry.md`）、`common/config.h`（`Config::
  GetMainStoryScriptModName()`/`GetScriptPath()`）、`event.h`（`GameStartEvent`）、
  `change.h`（`SetValueChange`）、`Dependence/common/handle.h`（`RequestHandle`，
  `BroadcastGameStart`透传给`Script::MatchEvent`）。
- 被谁依赖：`Forever/Framework/ForeverFrameworkActor.cpp`（持有`Story*`，生命周期管理方式和
  `Map*`/`Populace*`完全一致）、`Forever/Framework/ForeverStoryFrameworkComponent.cpp`
  （展示`BroadcastGameStart`的结果，现场构造`RequestImplement`作为`request`参数传入；这个函数
  还会遍历`Society`下所有`Organization`/`Job`各自的`Script`广播一次game_start，见
  `ForeverStoryFrameworkComponent.md`）。

## 主线读取全部 story_scripts

主线 Script 不再固定读 `test.script`：`Story::Init` 对 `Config::GetMainStoryScriptPaths()`（`config.json` 的
`story_scripts` 列表，按顺序；列表为空就没有主线里程碑，不兜底）里的每个文件调
`ReadMilestones`，所有文件的里程碑合并进同一个主线 Script。顶层字段也一并合并：`name_reserve`（和别名
`names`，老工程写法）由 `Populace::InitNames` 逐个文件读取并占位，`global_settings` 由
`AForeverFrameworkActor::EnsurePlayerGenerated` 按顺序遍历（后面的覆盖前面的同名设置）。
`main_story` 仍然只决定主线 Script 用哪个 ScriptMod，不决定读哪些文件。

## 计时器：mode
`create_timer`的`mode`(表达式，缺省absolute)决定`time`怎么解释：
- `absolute`：游戏内绝对时刻，必须带年月日(如`"2024-05-01 08:00:00"`)；已经过去则无效(打警告)。只有钟点的写法在这里无效，用`next`。
- `relative`：游戏内相对时长，从“0年1月1日0时”起算，如`"00:00:04"`、`"0年1月1日0时0分4秒"`=4个游戏秒后。
- `real`：现实相对时长，写法同relative，按现实秒走(存`StoryTimer::realTime/remaining`，每帧`Story::AdvanceRealTimers(dt)`扣减)。游戏时间约为现实的120倍，几秒的现实延时要用`real`。没有“现实绝对时间”。
- `next`：游戏内未来某天的某个钟点。日期是相对天数(年月日减0年1月1日，支持`2月10日`=40天、`1月40日`=39天，日期不限范围)，时间是绝对钟点；钟点不晚于当前钟点(早于**或正好等于**)则天数再加一，所以结果总在未来。例：现在10点，`1日8点`=明天8点，`2日8点`=后天8点，`1日11点`=当天11点，`1日10点`=明天10点；只写钟点`"08:00:00"`=下一次8点。等于也算明天：脚本可能在`time_up`里用`next`重设同一个钟点的计时器，而跳时间每步正好落在整点，算成"此刻"会在同一时刻无限重复触发。`jump_time`的`next`同理。写脚本注意：时刻是随机抽的计时器，到点后不要在同一个窗口里给自己重抽`next`(抽到更晚的时刻当天会再触发)，要由另一个计时器来重建它(见`Core/society/job.md`的上下班)。
relative/real/next的time由`ParseTimerOffset`解析(`[Y年]M月D日[ H:M:S或H时M分S秒]`、`YYYY-MM-DD[ H:M:S]`、`H:M:S`)，不走`Time`类(它会校验日期范围)。存档计时器记录追加`U8 realTime`+`F32 remaining`。

## jump_time(跳过游戏时间)
把游戏时钟快进到目标时刻，期间到时的计时器(game型，real型不推进)、Job/Scheduler/组织计划、每日经济/工业/移民、月结、天气、公交都按顺序发生。
目标解析与`create_timer`共用(`ResolveTimerTarget`)：过去的absolute、relative偏移<=0、next恰好等于此刻，都静默不执行。
写脚本注意：跳期间会话/小游戏等UI被黑屏盖住，别在会被跳过的timer里弹对话；循环计时器的间隔不要小于1游戏小时(单步上限)。

## 脚本发请求(`ApplyRequest`，2026-11-28)
`static void ApplyRequest(const RequestChange&, const ScriptContext&, RequestHandle&)`执行`request_get`/`request_post`：params源码里的字符串叶子按`context`求值 → 按种类`Get`/`Post` →
接收变量可写时`RemoveValue(key, true)`清掉上一次的结果、`SetValue(key, 状态码)`、`FlattenJson(key, 响应)`逐个`SetValue`。请求句柄由调用方给(UE层现场构造`RequestImplement`，CoreTest也可以给一个假的)，
所以不放进`ApplyChange`(那里只有`change`和`context`)。字段和展平规则见`Dependence/story/change.md`"request_get / request_post"。
