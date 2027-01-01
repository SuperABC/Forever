# change.h / change.cpp

## 职责

`Change`是纯数据类——没有`Apply`之类的虚方法，执行逻辑在调用方按**种类**(`GetKind()`)分派。基类有
`kind`（`ChangeKind`，构造时由子类传入、之后不变）+ `condition`（控制条件，`std::string`，`GetCondition`/`SetCondition`）。
目前共有60种具体Change(`ChangeKind`的60个枚举值；`request_get`/`request_post`各自是独立的`RequestGetChange`/`RequestPostChange`，直接继承`Change`)。每个子类有字段 + getter/setter + 一个静态常量`Kind`；普通Change还声明并实现自己的静态`ParseJson(const JsonValue&)`。`GetType()`返回的snake_case字符串就是JSON里的`type`，由种类展开得到。

## 种类(`ChangeKind`，2026-11-25)

- **为什么**：以前执行处是一条`dynamic_cast`的if链(UE那边39种，后面再过Core七个域)，一个Change最坏要试五十多次；
  `dynamic_cast`每次都要查运行时类型信息，对象来自别的dll时(mod可以自己`new` Change)还会退化成比较类型名字符串。
  现在每个对象带一个整数标签，执行处`switch (change->GetKind())`，编译器编成跳转表，一步到位。
- **封闭清单**：`change.h`开头的`FOREVER_CHANGE_LIST(X)`一行定义一个`ChangeKind`和脚本类型名，顺序和类的声明顺序一致。它只展开枚举、`ChangeKindName`的名字表和`FindChangeKind`反查(不承载解析或业务代码，也不开放给Mod扩充)，不引入JSON schema或代码生成器。子类写
  `static constexpr ChangeKind Kind = ChangeKind::X;`，构造函数的初始化列表第一项是`Change(Kind)`。标签和类在这里绑死，
  所以执行处`case ChangeKind::X:`之后`static_cast<const XChange*>`是安全的。
- **名字表只有一张**：`change.cpp`用`FOREVER_CHANGE_LIST`展开`kChangeKindNames`，下标就是枚举数值。`GetType()`=`ChangeKindName(kind)`；解析时`FindChangeKind(name, kind)`把JSON的`type`换成种类。个数由`static_assert`核对。
- **两种用法**：要处理多种的地方用`switch`(`AForeverFrameworkActor::ApplyChange`、`Map`/`Player`/`Populace`/`Traffic`的
  `ApplyChange`、`ScriptRuntime::ApplyChangeUnguarded`)；只认一两种的地方用`ChangeCast<XChange>(change)`(种类对得上返回子类指针，否则nullptr，
  用法同`dynamic_cast`但只比较一个整数)。
- **枚举数值不稳定**(中间插入新种类后面的都会变)，不要写进存档；需要持久化的地方用`GetType()`的名字。
- **新增一种普通Change**：①`FOREVER_CHANGE_LIST`加一项(自动有枚举、类型名和反查)；②`change.h`加类(带`Kind`和`ParseJson`声明)；③`change.cpp`写构造函数/getter/字段和这个类的`ParseJson`，并在`Change::ParseJson(kind, obj)`的switch加一个case；④执行处(`ScriptRuntime::ApplyChangeUnguarded`或某个域的`ApplyChange`)加一个case，需要UE表现时再加宿主分支。不再改`Script::BuildChanges`的大switch或独立名字表。

## 执行分派（谁来执行哪个Change）

入口是`AForeverFrameworkActor::ApplyChange`（先求`change->GetCondition()`，为假直接丢弃）：

1. 只有UE能做的先在这里拦截：`StartPuzzle`/`OpenShop`/`PayWage`/`TransferMoney`/`HireNpc`/`EnterVehicle`/`BoardVehicle`/`LeaveVehicle`/`ForceLeave`/
   `VehicleCommand`/`ChangeControl`/`DebugPrint`/`GlobalSetting`/`GlobalMessage`/`CreateTimer`/`RemoveTimer`/
   `SpawnNpc`/`NPCRevive`/`NPCTeleport`/`NPCNavigate`/资产四种/`ForRange`等（Core不认识Actor/Controller/GEngine）。
2. 其余转发给各域`ApplyChange`，谁认识谁处理：`Map`（`AddOption`/`RemoveOption`/`LaunchElevator`/`SetDoor`/`RecordObject`/
   `RegisterDoor`）、`Player`（`ChangeWeather`/`Music`/资产上的`AddOption`/`RemoveOption`）、`Populace`/`Traffic`（各自对象上的选项）、
   `Story`（`SetValue`/`RemoveValue`/`DeactivateMilestone`）。`RequestGet`/`RequestPost`在UE层拦截：现场构造`RequestImplement`后分别交给Core的`Story::ApplyGetRequest`/`ApplyPostRequest`(见下"request_get / request_post")。
3. `PlaceHolderChange`没有任何执行效果；它是留给`ScriptMod::WrapScript`替换的锚点（见下）。没被替换就原样落到这里，不崩溃但等于
   剧情作者忘了配对应的mod逻辑。

## JSON分发

普通Change的JSON解析由各自类的`ParseJson(const JsonValue&)`负责，声明在`change.h`、实现在`change.cpp`(和构造/getter放在一起)；必填检查、表达式语法检查、字面量枚举校验都在自己的`ParseJson`里。`Change::ParseJson(ChangeKind kind, const JsonValue& obj)`只做一个按种类的switch分派，未知/不归它处理的种类抛`InternalException`。
`Core/story/script.h`的`Script::BuildChanges`只保留三个特殊种类：`for_range`因为`do`要递归调用`BuildChanges`且子项由`ForRangeChange`持有，留在`BuildChanges`里解析；`request_get`/`request_post`因为请求名要对照Core的`RequestImplement::GetTypes()`/`PostTypes()`校验，也留在`BuildChanges`里解析，`params`仍检查为对象、递归检查字符串叶子的表达式语法并`WriteCompact()`保存源码，然后分别new独立的`RequestGetChange`/`RequestPostChange`。没有`ChangeParseContext`。不认识的`type`仍直接抛`DataException`。
**解析阶段不求值**：`ParseJson`只用`AsString()`读字段、做形状/语法检查，字段里的表达式源码原样存进Change，等实际执行Change时才求值；`for_range`的`from/to/step/until`和子Change字段、`request`的`params`字符串叶子都是这个规则。`ApplyChange`链上没人认识的Change则只是不生效（运行时每次匹配后都会走，比解析阶段宽松）。
2026-11-28删掉了从没实现过的13种(`game_end`/`play_video`/`bank_transaction`/`give_estate`/`remove_estate`/`give_vehicle`/`remove_vehicle`/
`player_injured`/`player_cured`/`player_ill`/`player_recover`/`change_time`/`change_wanted`)，实现了`remove_value`/`deactivate_milestone`/`remove_npc`/`teleport_player`。

`music`(2026-11-27实现，替换了从没实现过的`play_bgm`/`stop_bgm`)：按轨道名控制音乐，`{ "type": "music", "track": "\"bgm\"", "op": "\"play\"", "asset": "\"冰心月光.mp3\"", "loop": "true" }`。字段都是表达式：`track`轨道名、`op`是play/pause/resume/stop/seek、`asset`(只有play要)以`/`开头是UE声音资产，否则是resource_paths里的音频文件名(wav/ogg/mp3)、`loop`求值为true/1才循环、`position`(只有seek要)秒。由`Player::ApplyChange`改Core的`MusicTracks`，UE的`UForeverMusicFrameworkComponent`每帧对照着播，见`Core/player/music.md`。和post handle的`music`是同一套操作。

`player_sleep`(2026-11-26实现)：玩家操控的市民睡觉，`{ "type": "player_sleep" }`。`hour`(表达式，游戏小时)可选：省略=按清醒度算要睡多久
(`Citizen::SleepHoursFor`；清醒度还在80%以上时不困、不睡，只提示一句)，给了就睡那么久。UE层执行：`BeginTimeSkip`成功后才`Citizen::BeginSleep`，醒来清醒度回满。
Core在清醒度掉到0时自己构造一条`hour=16`的发给UE(`Core/common/step.md`)。

## 字段类型是`std::string`（DSL源码），不是`Expression`

所有字段统一是`std::string`（原始DSL源码文本，不预先解析），唯一的`vector`字段是`SpawnNpcChange::jobs`
（`vector<string>`）。`Expression::Parse`+求值延后到真正要用的那一刻，用`expression.h`的
`EvaluateExpression(source, context)`/`EvaluateExpressionBool(source, context)`现场完成。

**原因（一次真实崩溃换来的教训，不要再把这类字段改回预先`Parse`好的`Expression`对象）**：
`Expression`树的求值是虚函数调用，走的是节点对象自己的vtable，vtable由构造它的那个模块钉死；
如果一个模块（如`Basic.dll`）构造`Expression`树、另一个模块（如`Forever.dll`）对它求值，
虚调用实际执行的是构造方模块的机器码，返回值的堆分配也发生在构造方的CRT堆，但UE给
`UnrealEditor-Forever.dll`单独重载了全局`operator new`/`delete`走`FMemory`——字符串在
`Basic.dll`的CRT堆分配、在`Forever.dll`侧被`FMemory`释放，堆损坏崩溃（PIE里复现过：
`NPCNavigateChange::destination`装了真实房间地址，超出`std::string`的SSO阈值才第一次踩上）。
只要`Expression`树被一个模块构造、被另一个模块求值就有这个风险，是"把预先解析好的`Expression`对象当存储字段"
这个设计本身的通病；改成`std::string`之后，`Parse`+`Evaluate`永远发生在同一次函数调用里，`Expression`树从不跨模块存活。

`NPCNavigateChange`特殊：Basic的Job构造时传入的是已经算好的姓名/房间地址（不是表达式），脚本里的`npc_navigate`写的
可能是表达式（如`$$self.name`），所以执行端先按原样查，查不到再当表达式求值后查。
`npc_navigate`另有可选`speed`字段(走路速度倍率表达式，1.0=按基准速度180走，下限0无上限，省略=1.0，每次导航都重设)；`assign_task`的`speed`同理，作用于任务里员工的所有走路段。

## 所有权：`ForRangeChange`

`ForRangeChange::changes`（循环体）是`ForRangeChange`自己持有的本体，析构时逐个`delete`（`Script::BuildChanges`解析`do`
时`new`出来的）。其余Change的本体都由`Milestone::changes`持有（`OBJECT_HOLDER`）；`Option::changes`引用的嵌套Change
由包含该分支段的`Dialog`析构时回收，见`dialog.md`；载入`.script`中途抛异常时，已`new`出的Event/Change/Dialog/Milestone(含分支选项的嵌套内容)都由`Script`解析函数里的guard释放，见`Core/story/script.md`"载入失败的回收"。

## `SetValueChange`

`variable`（要被赋值的变量名本身，不是内容，规则见`expression.md`的`ResolveVariableName`；只有`self.user.xxx`和全局变量能写，写别的打Warning并忽略）+
`value`（DSL源码，求值后赋给对应变量池）。`Story::ApplyChange`里调`context.self->SetValue(...)`。

## `PlaceHolderChange`

只有一个`label`字段（DSL源码，可能引用变量）。它不是给玩家看的内容，是留给`ScriptMod::WrapScript`在`actionStack`里按标签查找、
原地替换成mod自己持有的真实`Change`的"锚点"（`ScriptMod::FindLabel`，见`script_mod.md`）。

## `ChangeControlChange`（change_control）

把玩家操控权切到指定姓名（`name`，表达式）的市民。Core不知道`AActor`/`APlayerController`，所以由Forever层拦截处理
（`UForeverStoryFrameworkComponent::ApplyControlChange`：求值姓名 → `FindOrSpawnCitizenByName` → `Possess`），
见`Forever/Framework/ForeverStoryFrameworkComponent.md`。玩家正在开车/坐车时先强制下车再切换，原来的角色自己走回家(2026-12-15)。典型用法是剧情`.script`里放`{"type":"place_holder","label":"control"}`，
`EmptyScript::WrapScript`向Core要一个随机citizen姓名后构造`ChangeControlChange`替换占位（`Forever_Mod/Empty/Cpp/Empty/empty_mods.h`）；
被替换进去的对象必须由mod长期持有（`EmptyScript`的成员），不能是每次现场`new`的临时对象。

## `DebugPrintChange`（debug_print）

只带`message`（DSL源码）。语义是开发期调试输出，不是游戏内广播，所以不复用`GlobalMessageChange`。打印要调用
`GEngine::AddOnScreenDebugMessage`，所以在Forever层（`ForeverFrameworkActor.cpp`）拦截，`EvaluateExpression`后打印到屏幕左上角。
`Resource/Story/job_shop_saler.script`/`organization_shop.script`的`game_start`里程碑用它验证Job/Organization的Script能否广播
`game_start`、`$$self.name`能否取到唯一的`GetName()`。

## `RecordObjectChange`（record_object）

`{"type":"record_object","object":"\"building\"","kind":"\"building_wxdj\"","policy":"\"first\"","variable":"wxdj_home"}`
——脚本里拿园区/建筑/房间地址的唯一途径，不用C++ mod发`Get "building list"`。`object`(表达式)是类别，目前
`zone`/`building`/`room`，以后可扩展；`kind`是mod type(留空不限)；`policy`是`first`(默认，候选地址排序后取第一个)、`random`或`nearest`(2026-12-11：离玩家最近的，按平面直线距离；玩家坐标取UE每帧同步的`system.player.position`，还没同步过就退化成`first`并打警告；园区/建筑按中心、房间按房间中心算)；
`variable`是结果变量(规则同`set_value`)，值为`GetAddress()`，找不到写空串并打警告。执行在`Map::ApplyChange`。
房间地址用隐式拼接：`$$wxdj_home + " 00001"`。
- **结果展平**(2026-11-29，规则同`request_get`)：写之前先把`variable`整棵清掉(`RemoveValue(recursive)`)，`variable`本身是地址，附加字段挂在它下面，不同`object`字段不同。目前只有`room`有附加字段：
  - `<variable>.floor`：显示楼层，1楼=1、2楼=2…，地下B1=-1，和电梯选项"前往N层"的N一致(`Room::GetLayer()`，地上+1)。
  - `<variable>.number`：本层门牌序号(`Room::GetSequence()`，门牌号最后4位)。
  - `<variable>.residents`：住在这里的市民(活着、没离城，按户依次)名字数组，`<variable>.residents`本身是人数，`<variable>.residents[i]`是名字。
  - `<variable>.reserved`：有没有剧情角色(不参与模拟的人)住在这里，布尔值(2026-12-22)。给剧情挑住处时写`"condition": "!$$tut_try.reserved"`避开。
  - 没有筛选参数：要"2楼以上的空房"就在脚本里用`for_range`反复`policy:"random"`取，按`floor`/`residents`判断(新手教学`tutorial.script`开场的写法)。

## 载具相关Change

- `enter_vehicle`(vehicle)：驾驶某辆载具。
- `board_vehicle`(vehicle)：搭乘线路上的公交——不是驾驶：玩家Possess公交Pawn后只有鼠标视角、WASD无效，车自己跑。UE层执行
  （`UForeverTrafficFrameworkComponent::ApplyBoardVehicle`）。
- `leave_vehicle`(vehicle)：玩家下车(驾驶和搭乘都行)；驾驶者要过下车点遮挡判定，搭乘者不判定。vehicle非空时只在玩家正在这辆里才执行。
- `force_leave`(vehicle，可空)：强制下车(比如公交收班)，驾驶和搭乘都生效，不做遮挡判定(驾驶者在车周围找一个站得下人的空位落脚，和长按Q强制下车同一套)；留空=玩家当前所在的任何载具。
- `vehicle_command`(vehicle, command)：`"run"`=随机选一条环线的随机站，先导航过去再沿环线循环；`"stop"`=刹停并保持，本来挂在线路上的载具同时退出
  时刻表（`StartVehicleLineRun`/`StopVehicleLineRun`）。
- `vehicle_navigate`(vehicle, destination)：让载具由Controller开到`destination`（房间地址表达式；字面量`"random"`=随机一个有车行节点的地下室房间，目前只有工厂）。
  到达后给这辆车自己的script发`vehicle_arrive`事件，在该事件里再发`vehicle_navigate`就是连续随机导航（可用来写随机导航压力测试）。
  UE层`UForeverTrafficFrameworkComponent::NavigateVehicle`执行：请求入队、每帧按`maxVehicleSpawnsPerFrame`处理，必要时生成车辆Actor。
- `visualize_navigation`(address)：把玩家的导航目标设成这个地址(先按原文、不行再当表达式求值)，房间、绿化区、建筑、园区都行；建筑/园区导航到它的一个行人出入口。玩家步行按人行道画，开车按车道画（车到不了的画到出入口/外部连接点附近的车道），其它Pawn（公交乘客等）不画；切换操控自动刷新，到达后消失。和M地图点建筑、手机导航app是同一个导航目标(`Player::SetNavigationTarget`)，后设的替换先设的。UE层见`ForeverTrafficFrameworkComponent.md`"玩家导航线"。
- 以上全部只能在UE层执行，`AForeverFrameworkActor::ApplyChange`里按种类`switch`转发给对应Component。
- `grant_vehicle`(category，表达式，如`"\"car\""`)：给发出它的脚本的主人分配一辆这个种类的载具，见下"grant_vehicle"。
- **注意**：同名的`enter_vehicle`/`leave_vehicle`也是事件类型（见`event.md`），事件是"发生了"的通知，Change是"去做"的指令，
  `BuildEvent`/`BuildChanges`各自识别，互不冲突。

## 市民相关

- `spawn_npc`：字段全是表达式；`gender`/`birthday`/`height`/`weight`/`avatar`不写时用日程mod声明的(`populace/scheduler_mod.md`"基础属性")；`simulation`（布尔表达式，空=false）决定是否参与社会模拟：不参与的(剧情角色)不自动找工作、不领补助、不理财、不结婚、不自然死亡、不投票，住进`home`也不付房租、不买服务，只由脚本安排，见`Core/populace/citizen.md`；`jobs`是职业mod id列表，`scheduler`是调度mod id。
  - `home`(房间地址)：参不参与模拟都真的住进去，算那间房的一户，房子不再是空房，迁入和婚后找房的人不会再被分进来。
  - `exclusive`（布尔表达式，空=false，2026-12-22）：独占`home`。住进去之前先把那里的**普通住户**整户搬到别的空房(没有空房就去和别的普通住户合住)；
    钱、工作、房产都跟着人不变。剧情角色和玩家所在的户不赶，所以几个剧情角色可以都写`exclusive`先后住进同一间。只在这一刻赶人，不是长期的锁。
  - 挑住处时用`record_object`的`.reserved`避开别的剧情已经占了的房子(见上面"RecordObjectChange")。
  目前真正生效的字段见`Core/story/story.md`"spawn_npc"。
- `npc_revive`(name, health可选，留空=满血)：UE层`AForeverFrameworkActor::ApplyReviveNpc`执行。只对已死亡的市民生效；复活后没有房间和位置，
  需接`npc_teleport`。被武器打死的市民死的时候已经结算过(遗产过户、丢工作、移出住户，`Core/populace/demography.md`"被打死和复活")，
  所以复活后没有钱、没有工作，按规则重新入户；地上的尸体同时撤掉(2026-12-23)。
- `npc_teleport`(name, destination)：destination写`"home"`=该市民的家(`Citizen::GetRoom()`)。

## 资产Change

- `pick_asset`(asset可选，缺省=执行脚本所属的资产，即`$$self.name`)：捡起地上(房间根/室外)的资产。顺序：没背包且它可背
  (`GetBackpack`、Object、count==1)就背上；有背包且放得下(size*count，堆叠整体算)放包里；否则右手空放右手、再左手(手只收count==1的单件)；
  都不行失败，资产保持原状。堆叠资产整体考虑，不会只捡一部分。
- `grant_asset`(asset_type、count缺省1、slot可省略)：凭空给资产（没有场景里的Actor要删），放置顺序同上，多个作为一个堆叠整体，放不下整体失败。`slot`(表达式，2026-11-25加)指定放到哪——`Player::AddByPath`认的路径：`"leftShoulder"`/`"rightShoulder"`(只收武器)、`"back"`(只收背包)、`"left"`/`"right"`(手，单件)或容器路径；那个位置放不了就失败，不退回自动放置。开局装备就是用它发的(先给背包、武器挂肩膀，其余不写slot自动进背包)。
- `deduct_asset`(asset_type、count)：递归左右手和背包(不含肩膀)里指定类型够数才扣并销毁，否则整体失败。
- `drop_asset`(asset_type、count)：同样判定，够数就把它们放到玩家附近地面(在房间里进房间，否则进`Player::worldAssets`)，否则整体失败。
- 结果通过`get_asset`/`lose_asset`事件发回执行Change的脚本，见`event.md`。
- JSON里的`type`是Change类型本身，资产类型字段叫`asset_type`（C++侧的getter是`GetAssetType()`，因为`GetType()`已被Change类型占用）。
  UE层执行：`UForeverAssetFrameworkComponent::ApplyPickAsset/ApplyGrantAsset/ApplyDeductAsset/ApplyDropAsset`。

## 天气和风(change_weather、change_wind)

`change_weather`(weather、intensity，都是表达式)：强制换天气，同时**重置系统自动换天气的倒计时**(重新抽一个"均值2天、标准差半天"的间隔)。
- weather的结果是天气名`cloudy`/`rain`/`snow`；intensity的结果是0~1的强度(超出的夹回来)，**可以不写，按0.5**。
  强度的含义见`Core/player/weather.md`：`cloudy`是云量(0晴空、0.5刚铺满、1最厚最暗)，`rain`/`snow`是雨雪的大小(自带`0.5+0.5×强度`的云)。
- 写法`{"type":"change_weather","weather":"\"rain\"","intensity":"0.8"}`；晴天是`{"type":"change_weather","weather":"\"cloudy\"","intensity":"0"}`。
- 由`Player::ApplyChange`执行(`Player::SetWeather`)，名字非法打警告忽略，不受冬季才下雪的限制。天气真的变了(类型或强度)就广播`weather_change`事件
  (见`event.md`)，风也马上按新天气重抽一次。

`change_wind`(intensity，表达式，结果是0~1的风力：0没风、0.15微风、0.5中等风、1狂风)：直接设风力，同时重置自动变风的倒计时。
写法`{"type":"change_wind","intensity":"0.7"}`。由`Player::ApplyChange`执行(`Wind::Set`)，不发事件。风之后仍会自己变(到点，或者天气变了)，
所以要同时指定天气和风时**先写`change_weather`再写`change_wind`**。见`Core/player/wind.md`。

## 门禁

- `set_door`(name, access)：`name`是门的交互名(表达式)；`access`是布尔表达式，true=常开(任何人都能过)，false=常锁；JSON里可写布尔字面量
  （`AsString()`转成`"true"`/`"false"`）。
- `register_door`(name, citizen, pass)：按人登记例外，优先于门本身的常开/常锁/仅主人；`pass`布尔表达式，留空按true。
- 都在`Map::ApplyChange`执行。

## 计时器与电梯

- `create_timer`(name, time, category, label, mode)：`category`/`label`省略时计时器归创建它的脚本自己。`time`/`mode`都是表达式，`mode`留空=`absolute`：
  `absolute`=游戏内绝对时刻（带年月日，已过去则无效），日期里的`-`会被表达式当成减法，所以`time`要写成字符串字面量：JSON里`"time": "\"2024-05-01 08:00:00\""`（或单引号`"time": "'2024-05-01 08:00:00'"`）；`relative`=游戏内相对时长，在当前游戏时间上加`time`，`"00:00:04"`=4个游戏秒后；`real`=现实相对时长，写法同relative；`next`=游戏内未来某天的某个钟点（日期部分是相对天数，支持`"2月10日"`、`"1月40日"`写法，时间部分是绝对钟点，不晚于当前钟点(早于或恰好等于)则天数再加一）。见`Core/story/story.md`"计时器"。
- `remove_timer`(name)。
- `launch_elevator`(building, elevator, command, floor)：`elevator`是电梯轿厢或门口的交互名(`$$self.name`，门口名按它关联的轿厢发车)，
  `building`只用于日志。`floor`可选，是层号表达式(0=1楼，负数=地下)，给了就直接按它发车；没给才把`command`解析成层号
  （`ParseElevatorCommand`，如"前往3层"/"前往B1层"）。两者至少给一个。`Map::ApplyChange`调`ElevatorCabin::Launch`，之后由Core的
  `WorldStep::Step`→`Map::AdvanceElevators`推进，不依赖UE楼的Tick；每台梯的速度/缓动参数见`ElevatorSpec`。

## 其它

- `start_puzzle`(puzzle, param可选)：`param`是剧情脚本传给小游戏的启动参数(表达式)，空串=不传；和`config.json`里`puzzle_mods`的静态args不是一回事
  （那个在创建小游戏时传入）。
- `open_shop`：无字段。`pay_wage`(amount，分的表达式)：给被玩家操控的市民发工资，由执行它的Job脚本所属岗位的组织支付（`Flow::WAGE`，代扣所得税）。不是发工资的钱用`transfer_money`。
- `global_setting`(setting, value)：运行时写全局设置字典(`Core/player/settings.md`)，`setting`是字面量键名(任意键)，`value`是表达式，求值结果原样存(保留类型)；
  由`Player::ApplyChange`执行。Core认的键(`time_flow_ratio`，1.0=1真实秒1游戏分钟，默认1.0，必须是正数)不合法时警告并忽略。
  脚本用`$$system.setting.<键>`读(下一帧同步)。主线脚本顶层的`global_settings`管开局初值。
- `global_message`(message, category)：触发`global_message`事件广播，见`event.md`。`category`可选，字面量，逗号分隔多个：`main`/`organization`/`job`/`citizen`(市民日程脚本)/`vehicle`/`door`/`elevator`/`building`/`room`/`zone`/`asset`，限定只发给这几类脚本，写别的值解析时报错；不写=发给全部脚本：要遍历全城的岗位/日程/房间等脚本，没有这种触发器的虽然跳过匹配(`Script::ListensTo`)，遍历本身仍有开销，所以脚本应该写上。
- `add_option`/`remove_option`(name, option, category)：给名字全局唯一的对象（门/电梯/市民/载具/资产/房间里的资产）增删交互选项，找不到静默忽略。`category`可选，字面量(不是表达式)：`citizen`/`vehicle`/`door`/`elevator`/`asset`，解析时写别的值会报错。指定后只有对应的域去找目标、场景里也只刷新那一类Actor；不写就保持旧行为，七个域各按名字试一遍(房间里的资产要遍历全部房间，每次约2ms)，所以脚本应该写上。
- `for_range`(var, from, to, step可选默认1, until可选, do)：含两端；`until`(布尔表达式，2026-11-29)在每轮开始、循环变量写好之后求值，为真就结束整个循环(能用本轮的循环变量和上一轮子Change的结果，比如找到了就停：`"until": "$$tut_home != \"\""`)；本轮中途满足了条件，本轮剩下的子Change照常执行，要跳过就给它们写`condition`(子Change的`condition`就是continue)；循环变量默认写进每轮栈上的`LocalScope`（通过`$$local.<var>`读，只在循环体内可见、不留在脚本变量里、不存档；外层事件字段照常可读，嵌套循环里内层同名变量优先）；`var`显式写`self.user.xxx`才写进脚本自己的变量池（写`self.`下其它名字打Warning，整个循环不执行）；
  Core的`ScriptRuntime`和UE保留的旧执行路径都有迭代次数上限（`kMaxForRangeIterations`），超出截断并打警告。

## 依赖关系

- 依赖：`common/utility.h`、`common/error.h`、`expression.h`（`EvaluateExpression`/`EvaluateExpressionBool`——字段本身是`std::string`，
  只有求值那一刻才用得到`Expression`）。
- 被谁依赖：`Core/story/milestone.h`（`Milestone::changes`）、`Core/story/script.h`（`Script::BuildChanges`）、各域`ApplyChange`、
  `dialog.h`（`Option::changes`）、`script_mod.h`（`FindLabel`按`ChangeCast<PlaceHolderChange>`查找）、
  `Forever/Framework/ForeverFrameworkActor.cpp`及各Component（UE层执行）、`Basic/society/job_warehouse_keeper.cpp`（构造`NPCNavigateChange`）、
  `Forever_Mod/Empty/Cpp/Empty/empty_mods.h`（`EmptyScript`持有`ChangeControlChange`）。

## JumpTimeChange(`jump_time`)
字段`time`、`mode`(均为表达式)，含义同`create_timer`的absolute/relative/next(不支持`real`)；`absolute`的日期同样要写成字符串字面量(见上面"计时器与电梯")。目标不晚于现在静默不执行。
执行见`ForeverFrameworkActor.md`“跳时间”。JSON：`{ "type": "jump_time", "time": "08:00:00", "mode": "next" }`。

## assign_task（组织派员工执行任务，2026-11-16）

组织脚本里用：员工自己走去某地，或开组织的车去某地再回来。**一次尝试**：没有闲置员工/车/目的车位就静默跳过(不占车不占人)。
字段都是表达式源码：`destination`(必填，房间地址)、`task`(任务类别标签，如`"delivery"`，Core只写进员工脚本的`task`变量和`execute_task`事件)、
`speed`(走路速度倍率表达式，1.0=按基准速度180走，下限0无上限，省略=1.0；npc_navigate同样有`speed`字段)、`vehicles`(**JSON数组**，每一项各自是表达式、载入时做语法检查，求值结果是载具类别，空串=走路；按顺序取第一个可行的，如`["\"truck\"", "\"\""]`=优先开卡车、不行就走路)、
`worker`(空=自动挑工位上的闲置员工，否则员工名，且不要求在工位)。任务只有**单程**：到达后组织脚本收到`task_complete`，派不出去/半路出问题收到`task_failed`，由脚本决定往返(见event.md)。
只有组织脚本能发(`context.self`反查组织，`Society::FindOrganizationByScript`)。执行见`UForeverPopulaceFrameworkComponent::AssignTask`和traffic.md"组织任务"。
例：`{ "type": "assign_task", "task": "\"delivery\"", "vehicles": [ "\"truck\"" ], "destination": "$$self.delivery[$$($$local.i)].address" }`。

## show_route（开发调试，2026-11-17）

`show_route`(name)：切换显示/隐藏某个载具(先按载具名找)或市民(再按姓名找)的寻路轨迹——剩余路径折线，0.2秒刷新一次，没在走时线隐藏，再触发一次关掉。载具橙色、市民绿色。
UE层`UForeverTrafficFrameworkComponent::ToggleRouteWatch`执行(路径来源：Actor的Controller剩余路点 / Core推算 / 跳时间虚拟时钟腿)。与`visualize_navigation`(玩家自己的导航线)互不影响。
`schedule_empty.script`(所有市民)和`vehicle_basic.script`(轿车/卡车)各有一个"显示路线"选项触发它；公交/飞机/火车不走这套寻路，没加。

## spawn_actor（2026-11-18）

- `spawn_actor`(`assetPath`、`position`、`direction`、`scale`，都是表达式；2026-12-20 起 `assetPath` 原来叫 `actor`，另有可选的 `animPath`)：在场景里放一个**蓝图Actor，或者只有一个静态/骨骼网格的Actor**(`common/mod.md`"资产路径规则")，通用的"脚本在某处放一个东西"。`assetPath`如`"\"/Sample/Actor/BP_Weapon_RpgRocket\""`，`animPath`是骨骼网格的动画，加载不到不生成并打Warning；
  `position`必填(`"(x, y, z)"`表达式，如`$$local.fire`)；`direction`是Actor+X轴朝向(如`$$local.direction`)，留空=不旋转；`scale`空=1。
  生成的Actor**属于执行这个Change的脚本**(UE层`RegisterActorOwner`，Actor上不挂任何东西)：它或它的蓝图之后调`UForeverChangeLibrary::ApplyChange`时`$$self`就是这个脚本，`SendScriptEvent`发的`actor_event`也发回这个脚本。`Instigator`是触发这次执行的Actor(载具脚本响应载具动作=这辆车；蓝图调`ApplyChange`=那个Actor或它的Instigator)，没有就是玩家当前操控的Pawn。可选字段(2026-12-10)：`speed`初速度(UE单位/秒，只对带`UProjectileMovementComponent`的Actor有效，留空=用蓝图里的值)、`lifetime`存活秒数(留空或<=0=不限)。
  UE层执行：`UForeverStoryFrameworkComponent::ApplySpawnActor`。用法见`Forever_Mod/Sample/Resource/weapon_rpg.script`(`weapon_fire`→`spawn_actor`火箭弹)。

## sound_effect（2026-11-18）

- `sound_effect`(`sound`、`position`、`asset`、`volume`、`pitch`，都是表达式、除`sound`外都可省略)：播放一次音效(纯听觉)。`sound`是**UE音效资产路径**(如`"\"/Game/Asset/Core/Sound/pistol\""`，不含`.`自动补对象名)，游戏里不读磁盘文件；留空=不播放，加载不到=不播放并打一条Warning。
  位置规则同`spawn_effect`：`position`非空时按`"(x, y, z)"`解析(武器脚本用`$$local.fire`枪口、`actor_event`里用发出方登记的位置，如火箭弹的`$$local.position`爆心)，留空=`asset`(缺省=执行脚本所属资产)的位置；都没有则跳过。`volume`/`pitch`是倍率，空=1。
  UE层执行：`UForeverAssetFrameworkComponent::ApplySoundEffect`(`UGameplayStatics::PlaySoundAtLocation`)。音效由`Tools/Internal/SoundGen/soundgen.py`合成、`Tools/Internal/import_sounds.py`导入成`/Game/Asset/Core/Sound/`下的资产。
- 用法：`Resource/Story/weapon_*.script`(`weapon_fire`里枪口播枪声，霰弹枪用`$$local.pellet == 0`只播一次)、`weapon_rpg.script`(发射音)、`asset_grenade.script`(爆炸音)。

## spawn_effect / destroy_asset（2026-11-17）

- `spawn_effect`(`effect`、`scale`、`asset`、`position`、`normal`，都是表达式、都可省略)：生成一次爆炸类特效(纯视觉)。位置：`position`非空时按`"(x, y, z)"`字符串解析(如`$$local.hit`)；**`effect`可以是任意Actor类**(2026-12-10)：主程序`AForeverExplosionEffect`的蓝图子类照旧(只换参数，带镜头震动)；别的Actor类(比如mod里只带一个Niagara组件的Actor)就在该位置生成，+Z朝`normal`，按`scale`缩放，不加镜头震动，之后怎么播、什么时候销毁是它自己的事。生成的Actor同样属于执行这个Change的脚本(规则同`spawn_actor`)。
  留空时取`asset`(缺省=执行脚本所属资产，同`pick_asset`)的场景Actor位置，没有Actor(已被捡进背包/已销毁)打Warning不生成。**没有场景实体的脚本(武器脚本)必须填`position`**。
  `normal`同格式，是特效朝向(冲击波环贴着这个面)，留空=朝上。`effect`是特效**蓝图类路径**(如`"\"/Sample/Effect/BP_GrenadeExplosion\""`)，**没有默认特效**：留空=什么都不生成；指定了路径但加载不到=不生成并打一条Warning；`scale`整体缩放，空=1。
  特效蓝图的父类是主程序里的`AForeverExplosionEffect`、只覆盖参数，所以特效可以完全放在mod的UE工程plugin里，见`Forever_Mod/README.md`"用mod提供特效蓝图"。UE层执行：`UForeverAssetFrameworkComponent::ApplySpawnEffect`。
- `destroy_asset`(`asset`可省略=自己)：销毁**地上**(房间根或`Player::worldAssets`)的资产——场景Actor和Asset本体都删，Asset的脚本随之消失，它名下的计时器到时按键查不到会自动丢弃。身上/背包/容器里的不处理(打Warning)。
  **延迟销毁**：执行时只隐藏Actor、关碰撞并登记名字，真正销毁在`AForeverFrameworkActor::Tick`末尾的`FlushPendingDestroy`——同一个里程碑里后面的Change还要用这件资产脚本(`context.self`)，立刻delete会悬垂。
- 用法见`Resource/Story/asset_grenade.script`：`throw_asset`→`create_timer`(mode `real`)→`time_up`→`spawn_effect`+`destroy_asset`。

## pick_asset/grant_asset 的堆叠合并（2026-11-17）

`Player::StoreAsset`在放进背包之前，先看背包直接子项里有没有**同type的非容器**物品：有且空间够就把数量并进去(和背包界面往容器里拖同类物品一致)，返回`StoreResult::Merged`。
并入后被捡起/给出的那个`Asset`已无用，UE层用`UForeverAssetFrameworkComponent::QueueDelete`延迟到下一次`FlushPendingDestroy`才delete(执行脚本可能正是它自己的)，它的脚本和计时器随之消失——**被扔出去的手雷用`pick_asset`捡回并进背包，引信随之取消**。手里/肩上/后背的同类物品不参与合并(和手动放进槽位一致)。

## single_damage / area_damage（2026-11-17）

伤害只由这两个Change产生，枪、手雷、以后的弹射物都用它们，脚本负责算数值；UE层执行(`UForeverAssetFrameworkComponent::ApplySingleDamage/ApplyAreaDamage` → `FForeverDamage`，见`Forever/Player/ForeverDamage.md`)。
Core里没有任何枪/伤害专用逻辑，`Citizen::TakeDamage`只管扣血。

- `single_damage`(`target`、`damage`、`source`、`weapon`、`part`，都是表达式)：对一个目标扣`damage`点血。`target`现在只支持市民姓名(以后会同一个Change支持载具)，目标没有实例化(场景里没有Actor)就跳过，
  姓名不存在打Warning。伤害数值/距离衰减/部位倍率都在脚本里用表达式和`condition`算(例：`20 * (1 - $$local.distance / 5000)`)。`source`(凶手姓名)、`weapon`(武器种类)、`part`(`head`/`body`/`legs`)只用于致死时的
  `CitizenDeceaseEvent`(`reason`固定"player"，凶手是否可见和死亡地址由UE层算)，都可省略。扣完致死则产生击杀(广播死亡事件、处理死亡)，击杀不是Change，是扣血的后果。
- `area_damage`(`position`、`radius`、`damage`、`occlusion`、`power`、`source`、`weapon`)：以`position`("(x, y, z)"，留空=脚本所属资产位置)为中心、`radius`(cm)为半径，对范围内**已实例化**的市民造成伤害，
  每个市民的伤害 = `damage` × (1 − dist^power)，dist是该市民到中心的距离与`radius`的比值(超出半径=0)，`power`默认1(线性衰减)。`occlusion`为真时从中心(抬高30cm)到市民中心连一条线，被墙/地形挡住就不受伤(市民自己不算遮挡物)。
  范围内含玩家当前操控的市民(玩家也是市民)；`Player`自己的血量(`Player::TakeDamage`)不在这里处理。`source`/`weapon`含义同`single_damage`。
- `area_damage`顺带把半径内的窗打碎(2026-12-22，`occlusion`为真时墙后面的窗不碎)；子弹打中窗、扔出去的物品碰到窗也会碎，都是主程序的通用规则，脚本不用写，见`Forever/Framework/ForeverWindowFrameworkComponent.md`。
- 用法：`Resource/Story/weapon_*.script`(`weapon_fire`→`spawn_effect`+`single_damage`)、`Resource/Story/asset_grenade.script`(`time_up`→`spawn_effect`+`area_damage`+`destroy_asset`)。

## satisfy_service（2026-12-11，取代add_satiety）

`satisfy_service`(`target`、`category`、`count`，都是表达式)：一个市民在`category`大类的服务需求值减少`count`份(不低于0)，状态百分数按他所属service的换算函数随之上升。
`target`是市民姓名，留空=玩家当前操控的市民；`category`是服务大类(如`"\"food\""`)，没有启用的service声明这个大类时打警告、不生效。
UE层由`UForeverAssetFrameworkComponent::ApplySatisfyService`执行(调`Society::SatisfyService`)，见`Core/society/service.md`。
用法：`Resource/Story/asset_burger.script`(`use_asset`→`satisfy_service`，`target: $$local.user`，一个汉堡=1份`food`)。

## citizen_flee（2026-11-19）

`{ "type": "citizen_flee", "name": "<市民>", "from": "<要远离的市民>" }`，两个字段都是表达式(求值结果是市民姓名)，`from`可以是任何市民(不一定是玩家)。
让`name`沿行人导航线以4倍走路速度逐节点远离`from`，跑的方向一旦变成朝向`from`(夹角<90度)就立刻掉头，直到跑出实例化距离阈值或`from`消失，结束发`flee_end`；开始发`flee_start`。执行见`UForeverPopulaceFrameworkComponent::RequestFlee`和
`CitizenController`的Flee指令；已在逃的只换目标。没有Actor/被玩家占有/在车里的市民不逃，静默返回(不进入逃跑状态、不发任何事件)。

## send_sms(2026-11-28)
`{ "type": "send_sms", "from": "<发件人>", "to": "<收件人>", "content": "<正文>", "options": ["<选项>", ...], "label": "<标签>" }`，都是表达式，`options`每一项各自是一个表达式(载入时检查语法)，`options`/`label`可省略。
`from`一般是非玩家操控的市民姓名，也可以是任意名字(如`"\"10086\""`)；给玩家发用`"to": "$$system.player.name"`。带选项的短信玩家在手机里回复后，`receive_sms`送回**执行这条Change的脚本**；不带选项的没有后续事件。
UE层执行(要记下执行它的脚本的稳定键)：`AForeverFrameworkActor::ApplyChangeUnguarded`转`UForeverStoryFrameworkComponent::ApplySendSms`，存进Core的`SmsStore`。见`Core/player/sms.md`。

## remove_value / deactivate_milestone(2026-11-28)
- `remove_value`(variable，可选recursive)：`set_value`的反操作，把变量从变量池里**整个去掉**(之后读到的是"不存在"=0，不是空值)。`variable`是变量名本身，前缀规则同`set_value`：
  `self.user.xxx`=执行脚本自己的变量，没有前缀=全局变量，`self.`下其它名字、`system.`、`local.`只读(警告后忽略)。没有这个变量什么都不做。由`Story::ApplyChange`执行(`Container::RemoveValue`)。
  `recursive`是布尔表达式(JSON写`true`/`false`也行)，省略=false：为真时连同它下面展平出来的变量一起删——名字是`变量名.xxx`或`变量名[yyy]...`的(`self.user.r.name`、`self.user.r.list[0].x`)，
  `self.user.r_other`这种只是前缀相同的不算。删`request_get`的整个结果用它。
  `{ "type": "remove_value", "variable": "self.user.flee_dest" }`、`{ "type": "remove_value", "variable": "self.user.r", "recursive": true }`
- `deactivate_milestone`(milestone)：把执行脚本自己的一个里程碑从活动列表里去掉(不再触发)，之后可以被别的里程碑的`subsequences`重新激活。它和正常`drop`不同：正常drop的里程碑`premise`记为-1、永久完成，不会被前驱重新加回。
  `milestone`是里程碑名字面量(不是表达式)；它本来就不在活动列表里什么都不做。由`Story::ApplyChange`执行(`Script::DeactivateMilestone`)。
  `{ "type": "deactivate_milestone", "milestone": "wait_reply" }`

## remove_npc(2026-11-28)
`{ "type": "remove_npc", "name": "<市民姓名表达式>", "inherit": "<可选，布尔表达式，空=false>" }`：把一个在场的市民从城里移除——死亡、离城之外的第三种"不在场"状态`removed`(`Citizen::IsRemoved`，不可逆，进存档)。
UE层`AForeverFrameworkActor::ApplyRemoveNpc`：先`HandleCitizenDeath`撤Actor、取消通勤和组织任务(同死亡/离城)，再结算、断开工作、移出住户；只移这一个人，不连带整户。财产怎么处理看`inherit`(2026-12-22)：
- 不写或false：`Emigration::Remove`按**离城**结算——股票按市价卖回公司、存款和国债取回，余额带出城，欠款由城外核销，放弃名下房间。
  公司要为买回股票付钱，移走大股东可能把公司扣成负数而倒闭。
- true：先`Demography::Bequeath`，和自然死亡同一套继承规则——现金、存款、国债、股票、房产、载具过户给在世配偶，没有就给在世子女，
  都没有则归政府和公司(`Core/populace/demography.md`)，公司不用付钱，钱不出城。
之后这个市民的日程脚本不再响应任何事件(见`event.md`"离城和被移除的市民不再响应事件")；是党首的话发`party_leader`(`action=ended`、`reason=removed`)。
玩家操控的市民、已经死亡/离城/移除的市民不处理(打Warning)。`npc_revive`只对死亡的市民生效，救不回被移除的。

## teleport_player(2026-11-28)
`{ "type": "teleport_player", "destination": "<房间地址表达式>" }`：把玩家当前操控的市民瞬移到这个房间(落点同`npc_teleport`，`ACitizenElement::TeleportToRoom`)。
开车/坐车中先强制下车(同`force_leave`)再瞬移；然后冻结世界等目的地的建筑近处LOD建完(同`change_control`)。房间找不到、玩家在死亡流程中、没在操控市民时不执行(打Warning)。
UE层`AForeverFrameworkActor::ApplyTeleportPlayer`执行。

## request_get / request_post(2026-11-28)
脚本向Core发一次请求，和mod用的`RequestHandle`是同一套(全部请求类型、参数、响应见`Core/common/implement.md`)，结果写进脚本变量：

```json
{ "type": "request_get", "request": "random citizen", "variable": "self.user.t" }
{ "type": "request_get", "request": "citizen home", "params": { "name": "$$self.user.t.name" }, "variable": "self.user.home" }
{ "type": "request_get", "request": "resource files", "params": { "folder": "music", "extensions": ["mp3", "wav"] }, "variable": "songs" }
{ "type": "request_post", "request": "music track", "params": { "track": "bgm", "op": "play", "asset": "a.mp3" } }
```

- `request`：请求类型字面量(两个词，不是表达式)。载入时对照路由表(`RequestImplement::GetTypes`/`PostTypes`)检查，没有这种类型、或者方法用错(`request_get`一个只能Post的`sms read`)都抛`DataException`。
- `params`：可选，JSON对象，可以嵌套对象和数组。**字符串叶子都是表达式**(载入时检查语法)，执行时求值，结果按类型换成JSON的int/double/bool/string；数字/布尔叶子原样传。值里有空格的字面量照旧写成`'...'`。
- `variable`：可选，接收变量名，能写哪些同`set_value`(`self.user.xxx`/不带前缀=全局；写别的请求照发、结果丢掉并警告)。省略=只发请求不写结果。
- **结果的写法**(`variable`=`self.user.t`)：先递归删掉上一次的结果(`RemoveValue(key, true)`，上次5项这次3项不会留下`[3]`/`[4]`)；`self.user.t`=状态码(int，200/400/404/405/409/503，见`Dependence/common/handle.md`)；
  响应体用`FlattenJson`展平在它下面——对象成员`self.user.t.name`，数组`self.user.t.addresses`=长度、`self.user.t.addresses[0]`…，嵌套`self.user.t.list[0].x`、`self.user.t.m[0][1]`，null跳过。
  失败时响应体是`{"error": ...}`，所以原因在`self.user.t.error`。脚本判断成功写`$$self.user.t == 200`，按下标读写`$$self.user.t.addresses[$$($$self.user.i)]`。
- **同一个里程碑里按顺序执行**：后面的change执行时才求值，能读到前面请求刚写进去的结果(上面第二行用了第一行的`self.user.t.name`)。
- 执行：UE层`AForeverFrameworkActor::ApplyChangeUnguarded`现场构造`RequestImplement`(七个域，不注入截屏回调，所以脚本发`screen capture`拿到503)，按Change种类交给Core的`Story::ApplyGetRequest`或`ApplyPostRequest`(Core，只认`RequestHandle`接口，CoreTest直接测)。两个Change类各自保存`request`/`params`/`variable`并直接继承`Change`，没有`RequestChange`中间基类、`IsPost()`或方法布尔参数。

## grant_vehicle（2026-12-13，取代Core写死的AssignVehicles）

- 字段只有`category`(表达式，载具种类，如`"\"car\""`、`"\"truck\""`)。主人是**发出这条Change的脚本的主人**：市民的Scheduler脚本=这个市民，
  组织脚本=这个组织；别的脚本(岗位、载具、门……)发的抛`DataException`(UE里只跳过这一条并警告)。
- 找车位：市民在家所在的建筑(`Citizen::GetBuilding()`)、组织在它所有组合(`Component`)的房间所在的建筑里，任何带车位的房间都算，
  随机挑一个空闲且`Accepts(category)`的车位；车型在这个种类已启用的车型里随机(`VehicleFactory::GetIdsByCategory`)。没有空位或没有已启用车型就什么都不做。
  生成的车停进车位，`VehicleAsset`挂到主人资产列表(`Traffic::GrantVehicle`)。
- 执行：Core的`Traffic::ApplyChange`→`ApplyGrantVehicle`。UE层`AForeverFrameworkActor::ApplyChangeUnguarded`拦下来直接调`ApplyGrantVehicle`，
  拿到新车后`UForeverTrafficFrameworkComponent::RegisterParkedVehicle`登记进流式生成列表——开局game_start在`GenerateVehicles`之后才广播，不补登记新车永远不会出现。
- 现在的用法(都在game_start里)：`citizen_common.script`的`common_grant_car`按`$$self.age >= 18`(Core写的周岁，见`Core/populace/populace.md`"脚本里的self.age")只给成年人、且再按50%概率(`$$system.random % 2 == 0`)给一辆`car`(按市民顺序先到先得，车位停满为止)；
  `organization_trucks.script`的`trucks_grant`用`for_range`给3~6辆`truck`(`3 + $$system.random % 4`)，汉堡厂和仓储公司的`milestoneNames`带它。
- 开局之后发也行：新车的脚本由运行时补发收到game_start(载具脚本的"上车"选项是game_start里加的)，见`Core/story/script.md`"运行时补发game_start"。
  迁入/出生的市民同样会补发到`common_grant_car`，家所在建筑有空车位就分到一辆。

## open_widget / close_widget（2026-12-10）

- `open_widget`(`widget`必填、`modal`可省略，都是表达式)：在屏幕上显示一个**mod插件里的界面蓝图**。`widget`是蓝图类路径(如`"\"/Sample/UI/WBP_TankHud\""`，不含`.`自动补`_C`，写法同`spawn_actor`)，蓝图的父类必须是主程序的`UModWidget`(`Forever/UI/ModWidget.md`)；加载不到或父类不对=不显示并打一条Warning。
  `modal`：留空或true=独占(显示鼠标、键盘焦点给界面自己指定的控件)；false=只叠在画面上，不碰输入(HUD那种)。
  这个界面**属于执行这个Change的脚本**：界面蓝图里调`ApplyChange`时`$$self`就是这个脚本。同一个类已经显示着就不重复开。
- `close_widget`(`widget`必填)：把这个类正显示着的界面全部关掉(不管是脚本还是蓝图打开的)；没显示着就什么都不做。
- UE层执行：`UForeverStoryFrameworkComponent::ApplyOpenWidget/ApplyCloseWidget`(求值路径、加载类，交给`AForeverPlayerController::ShowModWidget/HideModWidgetsOfClass`)。Core不处理。
- 界面不进存档：读档后脚本打开的界面不会恢复。

## transfer_money（2026-12-22）

转账，付款方和收款方可以是市民、组织、政府、城外的任意组合：

```json
{ "type": "transfer_money", "from": "organization", "from_name": "$$self.workplace", "to": "citizen", "amount": "300000" }
{ "type": "transfer_money", "from": "citizen", "from_name": "\"张三\"", "to": "citizen", "to_name": "\"李四\"", "amount": "$$self.user.debt * 100" }
{ "type": "transfer_money", "from": "citizen", "to": "government", "amount": "20000" }
```

- `from`/`to`：账户种类，**字面量**(不是表达式)：`citizen`/`organization`/`government`/`outside`(城外)。写别的载入时抛`DataException`。
- `from_name`/`to_name`：可选，表达式。
  - 市民写姓名，省略=玩家当前操控的市民。
  - 组织写组织名(组织脚本的`$$self.name`)，或者它占用的任意一间房间的地址(岗位脚本的`$$self.workplace`、`record_object`取到的房间地址)。没有组织占用的房间算找不到，不会换成政府。
  - 政府、城外不看这个字段。
- `amount`：必填，表达式，**单位分**，必须大于0，小数四舍五入到分。
- **不扣税**，流水记成`Flow::SCRIPT_TRANSFER`(中文名"脚本转账")。组织收付的钱照常算进它的月利润；组织账户被扣成负数，第二天就倒闭。和城外之间的转账会改变全城的钱总量，也就影响进出口的负反馈。
- **不检查余额**：市民先用现金，不够自动取存款，还不够就记成负数；国债和股票不动(`Core/society/treasury.md`"付款口径")。没有结果事件：
  - 想先确认付得起，转账前用`request_get "account balance"`查，比较`cash + deposit`；
  - 想确认有没有转成，转账前后各查一次。同一个里程碑里的change按顺序执行，后面的`condition`能读到前面刚查到的结果。
- 找不到人或组织、市民已经死亡或离城、双方是同一个账户、金额不是正数：打警告，什么都不改。
- 执行在Core的`Economy::ApplyTransferMoney`(要用到社会、地图、人口、玩家四个域，所以UE层在`ApplyChange`里拦截后直接调它，不走各域的`ApplyChange`)。

查完再扣钱的写法(付得起才扣50元)：

```json
{ "type": "request_get", "request": "account balance", "params": { "kind": "'citizen'" }, "variable": "self.user.money" },
{ "type": "transfer_money", "from": "citizen", "to": "organization", "to_name": "$$self.workplace", "amount": "5000",
  "condition": "$$self.user.money.cash + $$self.user.money.deposit >= 5000" }
```

## hire_npc（2026-12-22）

`{ "type": "hire_npc", "name": "<市民姓名表达式>", "workplace": "<房间地址或组织名表达式>" }`：让一个在场的市民到指定的公司上班。
之后他就是这家公司的普通员工：岗位脚本驱动他上下班(`$$self.occupant/home/workplace`)，公司按标准日薪发工资。参不参与模拟的人都能用，不限年龄。

- `workplace`写公司占用的任意房间的地址，或者组织名(同`transfer_money`的组织)。写的是有岗位的房间时优先安排在那一间，那间没有岗位(比如会议室)就安排在这家公司的别处。
- 先用空岗；没有空岗就随机顶替一名普通员工，被顶替的人变成失业者，第二天自动找新工作。不顶替不参与模拟的人和玩家正在操控的人。原来有工作的先离职。
- **不成功就什么都不改**，只打警告：找不到人、房间没有公司占用、公司倒闭、公司一个可安排的岗位都没有。脚本用`request_get "citizen workplace"`确认：
  200=有工作，`.address`是工位房间；404=没有工作。所以可以随机挑办公室，不成就换一间再试：

```json
{ "type": "for_range", "var": "i", "from": "1", "to": "20", "until": "$$boss_job == 200", "do": [
  { "type": "record_object", "object": "\"room\"", "kind": "\"room_office\"", "policy": "\"random\"", "variable": "boss_try" },
  { "type": "hire_npc", "name": "\"张三\"", "workplace": "$$boss_try" },
  { "type": "request_get", "request": "citizen workplace", "params": { "name": "'张三'" }, "variable": "boss_job" }
] }
```

- 不参与模拟的人不会被月底裁员裁掉(`Organization::ReconcileJobs`)，但**公司倒闭照样失业**，重新开业后要再入职一次。
- 当天的上下班计时器已经过了的话，第二天才开始上班。
- 执行在Core的`Economy::ApplyHireNpc`→`Society::HireCitizen`，UE层在`ApplyChange`里拦截后直接调(同`transfer_money`)。
