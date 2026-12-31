# event.h / event.cpp

## 职责

`Event`基类 + 39个具体事件子类、39个`EventKind`/`type`，一一对应。`PartyLeaderEvent`的当选和卸任共用唯一类型名`party_leader`，用`action`过滤。事件有两种身份：里程碑`triggers`里的**触发条件**（字段是表达式，留空=不限），和运行时由
C++广播出来的**事件实例**（字段是字面量）。`Script::MatchEvent`用触发条件的`Match(运行时事件, context)`判断是否命中。

## 关键设计

- **封闭清单**：`event.h`的`FOREVER_EVENT_LIST(X)`一行定义一个`EventKind`和脚本里的snake_case类型名，展开成`EventKind`枚举；`event.cpp`再展开同一份清单生成名字表和反查。词表只有39项、不开放给Mod扩充；`EventKindName`/`FindEventKind`做名字转换，未知名字返回false。
- **种类和类型名**：每个事件类在构造时把`EventKind`传给基类`Event`，基类保存`kind`并提供`GetKind()`。`GetType()`是非虚函数，返回`EventKindName(kind)`，也是JSON里的`type`，各事件类不再手写类型字符串。`for_range`的循环变量由`ScriptContext.localScope`单独承载，不伪造Event。
- `Match(Event* e, const ScriptContext& context)`是有默认实现的虚函数：默认只比较`GetKind()`。需要字段过滤的子类override，
  先调`Event::Match`（类型相同才`static_cast`成自己），再逐个字段比较：触发条件侧的字段用`EvaluateExpression(expr, context)`
  求值后和运行时事件的字面量比，空字段不比较。`MatchLocationField`是这类"表达式 vs 字面量"比较的公共函数（位置/站点/载具/资产事件共用）。
- **JSON解析归事件类自己**：每个事件类声明并实现静态`ParseJson(const JsonValue& obj)`，必填检查和字段含义跟着类走；`Event::ParseJson(EventKind kind, const JsonValue& obj)`只有一个按`EventKind`的switch分派。`Script::BuildEvent`先用`FindEventKind`查`type`，再调`Event::ParseJson`并设置`condition`，不再知道任何事件字段。解析阶段只把表达式源码存成字符串，不求值；`party_leader.action`是载入时校验的字面量枚举。
- `GetLocalValue(name, receive)`：`local.`前缀变量的求值入口（见`expression.md`）。有这个字段就把值交给`receive`(一个`std::function<void(const ValueType&)>`)并返回true；基类默认返回false、不调`receive`，需要的子类override，把自己的字段暴露出来。**不按值返回**：事件对象和调用方可能在不同模块里，按值返回带字符串的`ValueType`就是"一侧分配、另一侧释放"(`AGENTS.md`第4节)；现在值在事件这一侧算出来、这一侧销毁，调用方在`receive`里自己拷一份。和`NameMod::GenerateName`的`setResult`是同一个做法。
  事件实例上的字段读的就是运行时字面量。
- 字段统一是`std::string`（DSL源码，不预先解析），原因同`change.md`"字段类型是`std::string`"（`Expression`树不能跨模块存活）。
  `CitizenDeceaseEvent`的`damage`/`visible`是例外，只存在于运行时事件，不做过滤。
- `condition`（`SetCondition`/`GetCondition`）：事件级控制条件，`BuildEvent`统一从JSON的`condition`读入。
- 类型字符串和成员命名的坑：`GetAssetEvent`/`LoseAssetEvent`的资产类型getter叫`GetAssetType()`，因为`GetType()`已是事件类型。

## 脚本里能用的触发条件（`Script::BuildEvent`认全部39种）

2026-11-28删掉了从没实现过的11种(`transaction_result`/`npc_meet`/`citizen_born`/`player_injured`/`player_cured`/`player_ill`/
`player_recover`/`player_rest`/`wanted_change`/`player_arrested`/`player_released`)，`player_sleep`实现了。不认识的`type`加载时抛`DataException`。
这一节只列一部分，其余见后面各小节。

- `game_start`：无字段。
- `option_dialog`(name/option)：玩家点了某个对象的某个选项。脚本里`local.name`/`local.option`读被点对象名和选项文字。
- `global_message`(message，留空=任何全局消息都触发)：只由`global_message` Change发出——执行时求出消息文本，
  `UForeverStoryFrameworkComponent::BroadcastGlobalMessage`广播给所有挂了Script的东西(主线/组织/岗位/市民Scheduler/车辆/门，和`game_start`同范围)。
  脚本里用`local.message`。收到消息的里程碑可以再发全局消息，嵌套深度超过8层丢弃并打警告，防无限递归。
- `speaking_finish`(label，留空=任何带label的台词播完都触发)：对话里某句台词可写`"label"`(表达式)，玩家推进离开这一句时
  `AdvanceDialog`调`BroadcastSpeakingFinish`，广播给所有挂了Script的东西(含主线)。脚本里`local.label`。剧情对话最后一句写label，
  下一个里程碑用`speaking_finish`接上。
- `time_up`(name，留空=这个脚本的任何计时器)：`create_timer`建的计时器到时，只发给计时器的归属脚本(默认是创建它的脚本)。`local.name`。
  详见`Source/Core/story/story.md`"计时器"。
- `weather_change`(weather，留空=任何天气变化都触发)：天气变了(系统自动随机换，或`change_weather`强制换)时由
  `UForeverStoryFrameworkComponent::BroadcastWeatherChange`广播给所有挂了Script的东西(含主线，和`global_message`同范围)。
  脚本里`local.weather`读变化后的天气名(`cloudy`/`rain`/`snow`)，`local.intensity`读变化后的强度(0~1)；只是强度变了(类型没变)也会触发。
  读档不广播。天气名和强度的含义见`Core/player/weather.md`。
- `enter_zone`/`leave_zone`(zone)、`enter_building`/`leave_building`(zone/building)、`enter_room`/`leave_room`(zone/building/room)：
  只认玩家本人(当前操控的Pawn，开车时就是车)进出园区/建筑/房间的Trigger碰撞盒，字段都是表达式、留空不限。字段值是
  `Zone/Building/Room::GetName()`，不在园区里的建筑zone为空。由`UForeverStoryFrameworkComponent::BroadcastPlayerLocation`**只发给被进出的那个
  园区/建筑/房间自己的Script**(没挂脚本就谁也不发)，同时更新系统变量`system.player.zone`/`building`/`room`(离开时只有当前值还是这个名字才清空)；另有每帧同步的`system.player.address`(所在房间地址)、`system.player.vehicle`(所在载具名)和`system.player.position`(玩家当前操控的Pawn的世界坐标，UE厘米，"(x, y, z)"加`.x/.y/.z`，挪动超过10厘米才重写，2026-12-11；`record_object`的`nearest`用它)，主线脚本可以轮询它们代替收不到的进出事件(见`Forever/Framework/ForeverStoryFrameworkComponent.md`的`UpdatePlayerLocation`)。脚本里`local.zone`/
  `local.building`/`local.room`。园区碰撞盒只有带内部建筑的园区才有。
- `enter_stop`/`leave_stop`(stop，留空=不限站点)：公交(公共交通载具)停稳进站/启动离站。Core的`Route::Update`检测停靠边沿产出队列，
  `AForeverFrameworkActor::Tick`在`traffic->Tick`之后取走(`Traffic::ConsumeStopEvents`)，**只发给这辆载具自己的Script**
  (`UForeverStoryFrameworkComponent::BroadcastToVehicle`)。读档后第一次Update不补发(`Traffic::SilenceInitialStopEvents`)。
  `local.stop`读站点名。见`Resource/Story/vehicle_bus.script`。
- `enter_vehicle`/`leave_vehicle`(vehicle/mode，留空=不限)：玩家进入/离开载具，mode是`"drive"`驾驶/`"ride"`搭乘（作为表达式要写成
  `"\"ride\""`）。只发给被进出的那辆载具自己的Script；读档恢复不发。`local.vehicle`/`local.mode`。
  **和同名的`enter_vehicle`/`leave_vehicle` Change是两套**：事件是"发生了"的通知，Change是"去做"的指令。
- `get_asset`/`lose_asset`(JSON里字段叫`asset_type`、`result`，都是表达式、留空不限)：脚本里读`local.type`(资产mod id)和`local.result`
  (`"success"`/`"fail"`)。
  - **get_asset**：`pick_asset`/`grant_asset`之后(成功和失败都发)，以及背包界面把东西从地面区(房间/附近)拖进身上区(肩/手/背/容器)。
  - **lose_asset**：`drop_asset`/`deduct_asset`(成功对每件被扣/丢的资产发一次；失败=身上没有指定类型或数量不足，发一次，type是Change里要求的类型)，
    以及背包界面把东西从身上拖到地面区(只会成功)。
  - **发给谁**：Change触发的发给**执行这个Change的脚本**(`context.self`)；背包界面里的移动发给**这件资产自己的脚本**(没有脚本则不发)。
    根资产是容器时，容器和递归进去的每件资产各发一次。`UForeverStoryFrameworkComponent::NotifyAssetEvent`分发，同时在屏幕左上角显示
    “获取/失去 xxx”(测试用)；事件处理里再触发资产事件的嵌套深度上限8。
- `npc_arrive`(name/address，留空不比较)：`address`是房间地址(`Room::GetAddress()`)。`local.name`/`local.address`。
- `vehicle_arrive`(vehicle/address，留空不比较)：车辆Controller导航到房间后由`UForeverTrafficFrameworkComponent`只发给这辆车自己的script；`address`是房间地址。`local.vehicle`/`local.address`。
- `puzzle_result`：没有过滤字段，`Match`只比类型。`SetFromJson(root)`把小游戏`Loop`返回的json展平进事件(root必须是object，否则返回false、
  不写任何字段)：object成员用点号连接(`a.b`)，数组项用`[idx]`(`items[0]`、`items[1].x`)，数组名本身是长度(`items`，2026-11-28起)，int/double/bool/string直接写，null忽略(`FlattenJson`，见`expression.md`)。
  `GetLocalValue(展平名)`读出，脚本里写`$$local.a.b`、`$$local.items[0]`(分词器把紧跟变量名的`[数字]`并进变量token)。
- `citizen_decease`(name/reason/killer/weapon/part，留空=不限)：市民死亡时由`UForeverStoryFrameworkComponent::BroadcastCitizenDecease`广播给主线脚本和
  死者自己的Scheduler脚本(按name找，和`option_dialog`同一个模式)。`local.name`/`local.reason`读死者姓名和死因。武器致死时Core的结算(遗产过户、丢工作、移出住户)在广播之前已经做完(2026-12-23)。

### citizen_decease的击杀信息(武器击杀)

- `local.killer`：凶手姓名(开枪的市民；不是市民则为空串)
- `local.weapon`：武器种类(`Weapon::GetType()`)
- `local.part`：命中部位`head`/`body`/`legs`——射线只打得到胶囊体，按命中点在胶囊体上的相对高度粗分(>=80%头，40%~80%躯干，其余腿)
- `local.damage`：致死那一发的伤害值(数值)
- `local.visible`：凶手能否看到死者(布尔)——连接死者和凶手中心点的线段用`ECC_Visibility`检测，两人自己忽略，被墙等挡住为假
- `local.location`：死亡地址，按房间地址 > 建筑地址 > 园区地址 > 地块(block)地址 > `"x,y,z"`(地图单位，两位小数)的优先级。房间/建筑/园区用它们已有的
  触发盒做小球重叠反查(`AForeverFrameworkActor::DescribeLocation`)，地块用顶层Lot的旋转矩形做几何包含。

触发条件里killer/weapon/part也是表达式、留空不限；damage/visible/location只能在里程碑的changes/dialogs/condition里通过`$$local.xxx`读
（`BuildEvent`构造触发条件时这三个固定填`0.0`/`false`/空串）。目前只有武器击杀带这些信息(此时`reason`固定为`"player"`，武器种类看`weapon`)，
其它死因这几个字段为空/0/假。

## 依赖关系

- 依赖：`common/utility.h`（`ValueType`）、`common/error.h`、`common/json.h`（`PuzzleResultEvent::SetFromJson`）、`expression.h`
  （`ScriptContext`、`EvaluateExpression`）。
- 被谁依赖：`Core/story/milestone.h`（`Milestone::triggers`）、`Core/story/script.h`（`Script::BuildEvent`/`MatchEvent`）、
  `Core/story/story.cpp`及`Forever/Framework/ForeverStoryFrameworkComponent`（构造并广播事件）、`expression.cpp`
  （`VariableExpression::Evaluate`调`Event::GetLocalValue`）。

## execute_task（2026-11-16）

员工接到组织的任务(assign_task成功发起)后只发给该员工的Job脚本。字段`task`/`destination`都可省略(留空=不限)；
脚本里用`$$local.task`/`$$local.destination`读。job_burger_worker.script用它收起"制作汉堡"选项。

## task_complete / task_failed（2026-11-19）

组织的`assign_task`单程任务的结果，**只发给派任务的组织自己的脚本**(`Society::FindOrganizationOfJob(员工Job)`)。字段`task`/`destination`可省略(留空=不限)。
`$$local`：`task`、`destination`(目的房间地址)、`worker`(员工姓名)、`origin`(这一段出发时员工所在房间地址)，`task_failed`另有`reason`：
`no_worker`/`no_vehicle`/`no_slot`/`already_there`(派不出去，此时`origin`为空)，`navigation`(车开不过去，员工落回出发停车房)，`vehicle_taken`(车被玩家开走)。
`task_complete`在`npc_arrive`之后发出。典型用法见`Resource/Story/organization_farm.script`(牧场/汉堡厂各有一份相同的)(送货到了再派`return`任务，失败改走路)。

## throw_asset（2026-11-17）

`throw_asset`(`asset_type`表达式，留空=不限)：玩家把一件可投掷资产(`AssetMod::throwable`)扔出去后，由`UForeverThrowableComponent::Throw`在`SpawnThrownAsset`成功后
经`UForeverStoryFrameworkComponent::NotifyThrowAsset`发出，**只发给被扔出的这件资产自己的脚本**(没有脚本=不发)。脚本里`$$local.type`读资产mod id，`$$local.thrower`读投掷者(玩家当前操控的市民)姓名。
手雷脚本(`Resource/Story/asset_grenade.script`)在这里`create_timer`计时爆炸。

## weapon_fire（2026-11-17）

`weapon_fire`(`weapon_type`表达式，留空=不限)：玩家用一把武器开枪，通过瞄准/冷却/弹药闸门之后，由`UForeverWeaponComponent::FireHitscan`
射线求交后经`UForeverStoryFrameworkComponent::NotifyWeaponFire`发出，**只发给这把武器自己的脚本**(`Weapon::GetScript()`，没有脚本=不发)。
霰弹每颗弹丸各发一次(散射各自独立)，没打中也发。`Custom`开火方式(相机)在`FireCustom`调完mod的`OnFire`之后也发一次(2026-11-29)：没有射线，`sufferer`/`part`为空，`hit`是镜头正前方射程处(没设射程=100米)，`direction`是镜头朝向。脚本里的local变量：

- 字符串/浮点：`weapon`(武器id)、`shooter`(开火市民姓名)、`sufferer`(被射线打中的活着的市民姓名，没有则空)、`part`(`head`/`body`/`legs`，没有则空)、
  `distance`(浮点，摄像机到`hit`的距离)，`pellet`(浮点，这一发里第几颗弹丸，从0开始；每次开火只想做一次的事如开火声用`$$local.pellet == 0`)。
- vec3(`asset`武器模型位置、`fire`枪口、`hit`射线交点/没打中是射程终点、`direction`枪口(`fire`)→`hit`的单位方向(瞄准点贴着枪口时退回镜头方向，2026-11-29起；从枪口放出的弹射物沿它飞正好打到准星)、`normal`命中面法线/没打中朝上)：
  每个vec3同时提供字符串形式`$$local.hit`=`"(x, y, z)"`和浮点分量`$$local.hit.x`/`.y`/`.z`。字符串形式可以直接传给`spawn_effect`/`area_damage`的`position`、`normal`。

武器脚本见`Resource/Story/weapon_pistol.script`等：每次开火`spawn_effect`在`hit`放特效，打中市民再`single_damage`扣血。

## actor_event（2026-12-10）

`actor_event`(`name`可省略=不限)：UE 里的 Actor 主动发给"它所属的脚本"的通用事件，类 `ActorEvent`。带一个 `name` 和发出方给的任意多个 local 字段(`SetField`/`SetVec3`，vec3 规则同 weapon_fire)。它取代了原来弹射物专用的 `projectile_hit`(2026-12-10 删除)。

发出方有两种：

- **任意蓝图/C++ Actor**：`UForeverChangeLibrary::SendScriptEvent(调用者, name)`(`Forever/Mod/ForeverChangeLibrary.md`)。local 是调用者之前用 `SetLocalString/Number/Vector` 登记的全部变量。发给调用者所属的脚本：调用者是 `spawn_actor`/`spawn_effect` 生成的 → 生成它的那个脚本；调用者本身是载具/物品 → 它自己的脚本；都不是 → 不发。
  - 例：坦克炮弹、火箭弹这类蓝图(Sample mod 的 `BP_TankShell`、`BP_Weapon_RpgRocket` 现在改成在蓝图里直接 `ApplyChange`，不再发事件；2026-12-11 删掉了 C++ 的 `AForeverRocketProjectile`)撞到东西后登记 `position`(爆心)、`normal`、`target`(被直接击中的市民姓名，可空)，再发 `name="hit"`；`weapon_rpg.script` 里用触发器 `{ "type": "actor_event", "name": "\"hit\"" }` 接住后 `area_damage`。
- **载具**：`AVehicleElement::SendVehicleAction(action, socket)` → `UForeverStoryFrameworkComponent::NotifyVehicleAction` → 只发给**这辆车自己的脚本**(没有脚本就不发)。local：`name`(动作名)、`vehicle`(载具名)、`position`/`direction`(vec3，`socket` 指的插槽或骨骼的世界位置和 +X 朝向)。
  - 例：坦克蓝图在左键按下且冷却到了时调 `SendVehicleAction("fire", "muzzle")`；载具脚本里写
    ```
    "triggers": [ { "type": "actor_event", "name": "\"fire\"" } ],
    "changes": [ { "type": "spawn_actor", "assetPath": "\"/Sample/...\"", "position": "$$local.position", "direction": "$$local.direction" } ]
    ```
    蓝图只管"什么时候开炮"，放什么、放哪个由脚本决定。

想让蓝图直接执行 Change 而不经过脚本触发器，用 `UForeverChangeLibrary::ApplyChange`；`ActorEvent` 在那里只当 `$$local` 的载体，不参与匹配。

## use_asset（2026-11-18）

`use_asset`(无过滤字段)：玩家在背包里"使用"一件可用资产(`AssetMod::usable`非0)时，由`UInventoryWidget::HandleUse`调`NotifyUseAsset`发出，只发给这件资产自己的脚本(没有脚本不发)，同步处理完才扣数量/销毁。
脚本里读`$$local.asset`(资产名)、`$$local.type`(资产mod id)、`$$local.user`(使用者市民姓名)。用法：`Resource/Story/asset_burger.script`(`use_asset`→`satisfy_service`)。

## meeting_start / meeting_end（2026-11-21）

- 党代会开始/结束。Core(`Polit::Step`)只产出通知队列，UE层(`ForeverFrameworkActor`的`onPoliticsTicked`)取走后对每个在城党员(跳过玩家操控的市民)
  调`UForeverStoryFrameworkComponent::BroadcastMeeting`，**只发给该党员自己的Scheduler脚本**。执政党执政期间不开党代会。
- 过滤字段`party`(党派mod id)、`address`(会议室地址)都可省略(留空=不限)。
  `$$local`：`party`、`address`(会议室地址，没有会议室时为空串)、`home`(收到事件的这个党员的家的地址；脚本里没有"家"关键字，回家用它)。
- `start`在党代会开始时发；`end`在到场统计和党首选举结算之后发。
- 公共脚本`citizen_common.script`的里程碑：`common_meeting_start`(`address`非空时记`self.user.meeting_party`并`npc_navigate`到会议室)、
  `common_meeting_end`(`self.user.meeting_party`非空时`npc_navigate`回`$$local.home`，再清记录)。

## citizen_injured / flee_start / flee_end（2026-11-19）

- `citizen_injured`：市民受伤没死(单体/范围伤害都发，不区分)，发给主脚本和受伤者自己的Scheduler脚本(同`citizen_decease`)。过滤字段`name/attacker/weapon/part`可省略。
  `$$local`：`name`、`attacker`(攻击者姓名，可为空)、`weapon`、`part`、`damage`(本次)、`health`(剩余)。
- `flee_start`(`name`、`from`)：`citizen_flee`真的生效(开始逃跑，已在逃的只换目标不发)时发给逃跑者自己的Scheduler脚本。`$$local.destination`=开始逃跑时要回到的房间地址(正在走路=目的房间，没在走=当前所在房间，都没有=空串)，不能做过滤。被拒绝的逃跑(没实例化/被玩家占有/在车里等)不发任何事件。
- `flee_end`(`name`、`from`、`reason`)：逃跑结束发给逃跑者自己的Scheduler脚本。`reason`：`far`(跑出实例化距离阈值)、`lost`(要远离的市民没了)、`interrupted`(被新导航/任务/瞬移/死亡/玩家接管打断)。
- 公共脚本`Resource/Story/citizen_common.script`串起来：`citizen_injured`→`citizen_flee`；`flee_start`→记`self.user.flee_dest=$$local.destination`；`flee_end`(reason非interrupted)→`npc_navigate`回去并清记录。

## player_decease / player_revive（2026-11-27）

玩家扮演的市民(`AForeverFrameworkActor::GetPlayerCitizen`，开车时是车里那个)被打死时的死亡流程见`Forever/Framework/ForeverDeathFrameworkComponent.md`。两个事件都**发给所有脚本(含主线)**，范围同`weather_change`。
- `player_decease`：死亡那一刻发(紧跟在这个市民的`citizen_decease`之后，慢镜头开始时)，早于"继续游戏"的跳时间。过滤字段`name`可省略。
  `$$local`：`name`、`killer`(凶手姓名，可为空)、`weapon`、`part`(head/body/legs)、`location`(死亡地址)，同`citizen_decease`的运行时字段。
- `player_revive`：点"继续游戏"、跳完时间、在复活点重新操控之后发。过滤字段`name`可省略。`$$local`：`name`、`location`(复活地址)。
- 示例：`Forever_Mod/Sample/Resource/sample.script`的`sample_player_decease`(`self.user.death_count`加一)和`sample_player_revive`(后台对话"这是我第N次死亡")。

## 短信与党首事件(2026-11-28)
- `receive_sms`：非玩家操控的市民收到短信时，发给他自己的Scheduler/Job脚本；玩家回复带选项的短信时，还发给发出原短信的那个脚本(`send_sms`执行时记下的稳定键)。玩家自己收短信不发事件。过滤字段`from`/`to`/`label`可省略。
  `$$local`：`from`、`to`、`content`、`label`、`id`、`option`(回复选的第几个，从0开始；不是回复为-1)、`reply_to`(被回复的原短信id，不是回复为-1)、`original`(原短信内容)。投递规则见`Core/player/sms.md`。
- `party_leader`(`PartyLeaderEvent`，唯一类型名，`action`是固定字面量枚举而非表达式)：党首换了人时先发前任的卸任(`reason=replaced`)再发新人的当选；党首死亡/离城/被移除发卸任(`reason=dead/departed/removed`)。连任、到场不足2人沿用都不发。
  发给主线剧情脚本，这个人不是玩家操控的市民时也发给他自己的Scheduler脚本。过滤字段`action`(`elected`/`ended`，省略=两种都匹配，其他值载入时报错)、`party`(党派id表达式)、`name`(党首姓名表达式)，`party`/`name`可省略。
  `$$local`：`action`(`elected`/`ended`)、`party`、`party_name`(`PartyMod::GetDisplay()`，返回空退回`GetName()`；内置两党是"共和党"/"民主党")、`name`、`reason`(当选时为空)、`other`(当选时=前任，卸任时=继任，没有为空)。
- 示例：`Forever_Mod/Sample/Resource/sample.script`的`sample_leader_elected`(新党首给玩家发带"恭喜/无所谓"的短信)、`sample_leader_ended`(被换下的党首发不带选项的短信)、`sample_sms_reply`(收到玩家回复后后台对话)。

## player_sleep(2026-11-28)
玩家操控的市民睡下时发给**所有脚本(含主线)**，范围同`weather_change`。`player_sleep` Change执行(床的"睡觉"选项、清醒度掉到0的强制睡觉)、
`Citizen::BeginSleep`并开始跳时间之后由`AForeverFrameworkActor`发出——这时脚本里再`jump_time`/`player_sleep`会被正在进行的跳时间拒掉。
不困(清醒度80%以上)没睡成的不发。过滤字段`name`可省略。`$$local`：`name`(睡觉的市民)、`hour`(要睡的游戏小时数，浮点)、`wake`(醒来时刻`YYYY-MM-DD HH:mm:ss`)。

## 离城和被移除的市民不再响应事件(2026-11-28)
`Script::MatchEvent`入口：脚本的所有者是市民(`ScriptOwnerKind::Citizen`，即市民的日程脚本)且这个市民已离城或被`remove_npc`移除时，
直接返回空——广播、定向事件、计时器(`time_up`)一律不触发。死亡的市民照常响应(`citizen_common.script`靠计时器复活自己)。岗位脚本属于岗位不属于人，不受影响。
