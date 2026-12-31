# player.h / player.cpp

**注意**：这是"物件/道具/手机"domain（`Asset`/`App`/`Puzzle`/`Weapon`四个Mod扩展点）的
`Player`类，不是UE的`AForeverPlayerController`——两者是完全不同的东西，动手前先确认没有
认错文件。

`Player`承载：全局时钟（`Time*`+`Init/Tick/GetTime/SetTime/CrossDay`）、天气和风（`Weather`/`Wind`，见
`weather.md`、`wind.md`；`TickWeather`一起推进、`SetWeather`强制换天气，天气一变风跟着重抽）、生命值（`GetHealth`/`TakeDamage`/`Heal`/`IsDead`，仅保留在`Player`上并随存档，见下"生命值"）、资产系统（`Asset`的五个槽位+
不动产/载具表+房外物品`worldAssets`+路径寻址+脚本驱动的收纳/扣除）。`Phone`不由`Player`持有，
由UE侧`PhoneWidget`持有。

## 时钟行为

- `Init()`：创建`Time`，默认设为`kStartHour`(7)点（年份等其余字段是`Time()`默认构造的"无效时间"）。
  紧接着`AForeverFrameworkActor::EnsurePlayerGenerated()`会调用一次`SetTime`把年份改成
  市民繁衍模拟算出来的年份，见下"开局时间=人口模拟结束年份"一节——`Init()`本身不处理
  这件事，只负责先把时钟建好。
- `Tick(float delta)`：每帧按`delta * 60 * 1000 * timeFlowRatio`毫秒推进时钟(时钟只走整毫秒，不足1毫秒的零头记在`pendingMilliseconds`里累加到下一帧，所以时钟速度不随帧率变)，即
  `timeFlowRatio == 1.0`时"1真实秒 = 1游戏分钟"。默认值`1.0`（1现实秒=1游戏分钟，一天
  1440分钟需要1440现实秒）。**不要把`timeFlowRatio`调得太高**：流速太快时`Populace::Tick`/
  `Society::Tick`的`jobTimerSet`/`organizationTimerSet`会在同一时刻堆积大量到期节点，
  每帧固定上限(`kMaxJobTimersPerTick`=16)吐不完积压，表现为9点/12点这类"大量市民同一时刻
  下班/上班"场景卡顿；交通域单帧跨过的游戏时间也会变长，线路车排队只处理一步不超过30游戏秒的
  正常帧，单步超过30游戏秒时当帧不排队，火车/飞机会照时刻表穿过前车（见`Core/traffic/route.md`"排队"）。

  流速是全局设置字典(`GetSettings()`，见`settings.md`)里的`time_flow_ratio`键(`GlobalSettings::kTimeFlowRatio`)，没有单独的读写方法，
  代码里一律`GetSettings().GetDouble/Set`(不合法的值，比如<=0，`Set`返回原因、不改)。开局由主线脚本顶层`global_settings`写入(任意键，多个文件后者覆盖前者)，运行时可由
  `global_setting` Change(`Player::ApplyChange`)或Get `global setting`改写，脚本用`$$system.setting.time_flow_ratio`读。
- `SetTime(const Time&)`/`CrossDay()`：`SetTime`记下跳变前的天数，让`CrossDay()`（相对上一次
  `Tick`/`SetTime`时的天数）能正确检测跨天；`AForeverFrameworkActor::Tick`据此判断
  `crossedDay`（新开局的第一帧强制当作跨天，读档的局不强制，见`common/step.md`），`SetTime`目前用于开局时间。

## 开局时间=人口模拟结束年份

`Populace`的"市民繁衍模拟"（`GenerateCitizens`）从2000年起演化一个虚拟人口史（至少100年，
命中人口目标或撑到4096年上限为止），演化到第几年就存进`Populace::currentYear`成员
（`GetCurrentYear()`读取，`Init()`跑完之前默认`2000`）。`AForeverFrameworkActor::
EnsurePlayerGenerated()`在`player->Init()`之后把这个年份喂回`Player`的时钟，保证市民的
出生年/结婚年和开局时钟自洽：

```cpp
player->SetTime(Time(populace->GetCurrentYear(), 1, 1, Player::kStartHour));
```

开局时间固定是模拟结束那一年的**1月1日7点**(`Player::kStartHour`，UE建世界和CoreTest共用)。2026-11-27从8点改成7点：`next`计时器在钟点正好等于现在时排到明天(见`story.md`)，开局正好8点的话8点上班的人当天不出门；提前一小时开局，第一天的上班照常。

## 生命值

`Player`自身仍有`health`/`maxHealth`（默认都是`100.f`）和`GetHealth`/`GetMaxHealth`/
`TakeDamage`/`Heal`/`IsDead`，也仍写进`world.player`段；但仓库里没有调用方。现在实际的
生命值是`Citizen`的那一套（武器致死经`Citizen::TakeDamage`→`Die()`，死亡结算和复活见
`populace/citizen.md`"死亡与复活"、`populace/demography.md`"被打死和复活"）。
`Player::TakeDamage`把血量扣到不低于0，`Player::Heal`把血量加到不超过`maxHealth`，
`Player::IsDead()`是`health<=0`。

## 资产系统

`leftHand`/`rightHand`/`backPack`/`leftShoulder`/`rightShoulder`五个槽位均持有所有权，析构时全部
`delete`。不动产/载具资产不在玩家身上：它们挂在`Citizen`/`Organization`/`Society`的资产列表上，
见`asset.md`（`Player`自己不持有不动产列表）。

- `CreateAsset(id)`/`DestroyAsset(asset)`：名字不再由调用方传入，取mod的`GetName()`（mod保证全局唯一，读档时`PlayerSaveCodec`把名字覆写回存档里的）。`SplitAsset(src, n)`从堆叠拆出n个：再`CreateAsset`一个同type的新实例（名字由它的mod保证唯一）、`count=n`，`src->count`减n。`id`需要在`config.json`的
  `"asset_mods"`数组里启用，否则`CreateAsset`返回`nullptr`（内部`new`后立刻检查
  `IsValid()`失败就`delete`）。独占持有权转交给调用方，调用方要么通过`AddByPath`等接口
  把它放进某个槽位/容器/房间，要么自己负责`DestroyAsset`。
- 路径寻址（`SplitPath`/`GetByPath`/`RemoveByPath`/`AddByPath`）：`"left"`/`"right"`/
  `"back"`/`"leftShoulder"`/`"rightShoulder"`对应五个槽位，`"room"`对应
  `GetCurrentRoom()`（`"room/<assetName>"`按`Room::GetAssets()`查），多段路径（如
  `"back/PistolAmmo"`）按`'/'`切分后逐段解析到容器再查`GetContents()`。
- `AddByPath`的放入规则：`left`/`right`(手)要求`mobility==Object`、`count==1`且槽位为空
  （武器也可以拿在手上，只是激活仍然只走肩膀）；`back`要求`mobility==Object`、
  `asset->GetBackpack()==true`且槽位为空（不检查`count`）；`leftShoulder`/`rightShoulder`要求
  `asset->IsWeapon()==true`且槽位为空（只能放武器）；`room`要求
  `GetCurrentRoom()!=nullptr`，转发给`currentRoom->AddAsset(asset)`；多段路径转发给
  `container->AddContent(asset)`，无mobility限制。
- `GetCurrentRoom()`/`SetCurrentRoom()`维护的是真实物理位置（不是剧情/场景语义），由
  `BuildingElement`的Room重叠检测回调维护，见
  `Source/Forever/Element/BuildingElement.cpp`的`OnRoomOverlapBegin`/`End`。
- `CountByType`/`ConsumeByType`只转发到`backPack`（不存在返回0/false），供
  `ForeverWeaponComponent`换弹时查/扣备弹用。

## 投掷物查询：`CollectThrowables`/`TakeOneThrowable`/`HasThrowableInHand`

投掷物(`Asset::IsThrowable()`)可能在手上、手持容器里、背包及嵌套容器里。三个方法用同一套固定扫描顺序：
**左手 -> 右手 -> 背包**，每个位置先看资产本身再递归进`contents`(子项按name排序，`unordered_map`遍历顺序
不确定，不排序会让"按3切换"的顺序飘)。`CollectThrowables`按type合并数量并带上第一个堆叠的
`assetPath`/`meshScale`(供UE侧显示预览模型)和`display`(`Asset::GetDisplayName()`，投掷列表显示)；`TakeOneThrowable`取出一个单位——堆叠`count>1`时`count-1`并
`SplitAsset(found, 1)`新建一个`count=1`的Asset(名字由mod保证唯一)，`count==1`时整个摘出，所有权交给
调用方；`HasThrowableInHand`只认手槽里**直接**拿着的，在手持容器里面的不算(那只手仍被容器占用)。
UE侧缓存/激活逻辑见`Source/Forever/Player/ForeverThrowableComponent.md`。

## 房间外的物品：`worldAssets`

不在任何房间、也不在身上/容器里的物品（目前就是被扔出去的投掷物）归 Player 直接持有，key=物品名，带一份位置朝向（记在物品自己身上的`AssetGround`，地图单位+度，见`asset.md`"地面摆位"；2026-11-26之前是 UE 世界坐标，厘米/度；Core 只存数不解释）。物品最终落在室内也照样记在这里，不转进 `Room::assets`。位置由 UE 侧在存档前从场景里的 Actor 同步回来（见 `ForeverAssetFrameworkComponent.md`），Core 平时不更新。拆出的新物品是新建的实例，名字由它的 mod 保证全局唯一。

## 持有方式

和`Map`/`Populace`/`Story`一样，直接挂在`AForeverFrameworkActor`身上（`Player* player`
成员，生命周期管理方式相同）：`EnsurePlayerGenerated()`里`new Player()`后紧接着调用
`player->Init()`（和`story = new Story(); story->Init();`同一个写法），不是被
`UForeverAssetFrameworkComponent`持有。

`AForeverFrameworkActor`的`PrimaryActorTick.bCanEverTick`为`true`，`Tick(float
DeltaTime)`覆写里唯一做的事就是`player->Tick(DeltaTime)`，见
`ForeverFrameworkActor.md`"Tick"一节。

## 对外查询

mod可以通过请求`Get "game time"`拿到`{"date":"YYYY-MM-DD","time":"HH:mm"}`（`Init()`还没跑完/`time`为空时返回503），
见`Core/common/implement.md`。

## 依赖关系

- 依赖：`player/weather.h`、`player/wind.h`、`Dependence/common/utility.h`（`Time`类）、`Dependence/player/asset_mod.h`/
  `asset_factory.h`（通过`Core/player/asset.h`的`Asset`/`AssetFactory`）、
  `Core/map/room.h`（`Room::GetAssets`/`AddAsset`/`RemoveAsset`）。
- 被谁依赖：`Core/common/implement.h`（`RequestImplement`构造函数+`"game time"`查询）、
  `Source/Forever/Framework/ForeverFrameworkActor.h/.cpp`（持有+每帧`Tick`驱动）、
  `Source/Forever/Player/ForeverWeaponComponent`（生命值/备弹查询）、
  `Source/Forever/Player/ForeverCharacter.cpp`（资产槽位读写）。
- 存档`PlayerSaveCodec`依赖：`Player`、`player/asset.h`（两者都把这个类声明成 friend）、`common/save.h`。
- `PlayerSaveCodec`被谁依赖：
  - `common/save.cpp`；
  - `Forever/Framework/ForeverFrameworkActor.cpp`（`EnsurePlayerGenerated`）；
  - `Forever/Mod/ForeverSaveSubsystem.cpp`（`Forever.SaveRoundTrip`）。

## 范围边界

- 不含存款相关字段/方法。
- 没有暂停机制(暂停/恢复游戏时钟)。

## 脚本驱动的收纳/扣除
- `FindAssetTypeByProduct(productType)`：哪个Asset的productType指向这个Product(商店用)，首次调用时临时创建每个已启用Asset读完销毁，结果缓存。
- `PlanCarry(sizes)`：商店用的携带方案。容器=背包和手里的容器(含嵌套容器)，各自剩余空间`GetSpace()`是一个箱子；先全部装进容器，装不下就把最大的拿在一只空手上，再不行第二大拿在另一只手上，还不行`feasible=false`。装箱用First-Fit-Decreasing(多箱装箱NP难，这是近似，单背包时精确)。返回每件的去处、是否有容器、空手数、容器剩余空间之和。
- `StoreAsset(asset)`：背包→容器→右手→左手的收纳顺序(见`change.md`的pick_asset)，失败不改变状态。
- `CountOwned(type)`/`TakeOwned(type, amount, out)`：左右手+背包(递归容器，不含肩膀)里的数量与摘取(必要时拆堆叠)，数量不够不改变状态。
- **脚本扣除用 `DeductOwned`**：整堆扣完时把原`Asset`留在槽位/容器里、数量置0，拆出的部分堆叠件也置0后放`detachedZeroAssets`；`TakeZeroAssets()`在帧末安全点统一摘除并返回给宿主`DestroyAsset`。这保证`use_asset`的脚本在`deduct_asset`里扣掉当前物品后，`HandleUse`返回前不会拿到已释放指针。槽位/容器的零数量项在清理前被`GetByPath`/`FindAssetByName`/`FindDescendant`/`CountByType`当作不存在；`TakeOwned`仍是“真正摘出交给调用方”，供`drop_asset`等使用。`Player::DestroyAsset`本身仍然直接`delete`，调用方必须保证已经摘掉所有引用。
- `FindWeapon(id)`：常驻武器对象(构造时给每个已启用weapon mod建一个`Weapon`+脚本，不随装备/换枪增删，不进存档)；`UForeverWeaponComponent`装备时取引用，`weapon:<id>`脚本键也从这里解析。
- `FindAssetByName(name)`：手/肩/背及容器内容、worldAssets里按名字找；房间里的见`Map::FindAssetByName`。
- `Player::ApplyChange`处理资产的`add_option`/`remove_option`(房间里的资产由`Map::ApplyChange`处理)。

## StoreAsset的堆叠合并（2026-11-17）

放进背包前先找背包直接子项里同type的非容器物品，有且空间够就`SetCount`累加并返回`StoreResult::Merged`，被并入的`Asset`由调用方销毁(发完事件后)。手/肩/后背槽不合并。

## 短信与当前操控的市民(2026-11-28)
- `GetSms()`：全城短信库`SmsStore`，`send_sms`和手机短信app都改它，随存档，见`sms.md`。
- `SetControlledName/GetControlledName`：当前操控的市民姓名(手机里的"我"，`sms *` post的owner)。Core不知道操控的是谁，由UE层`AForeverFrameworkActor::Tick`每帧同步(`UForeverStoryFrameworkComponent::UpdatePlayerName`)，不存档。

## 导航目标(2026-12-13)

`Player::NavigationTarget{address, generation}`：玩家当前的导航目标(房间/绿化区/建筑/园区的地址，见`map/map.md`"寻址")。所有发起/取消导航的入口都只改它：脚本`visualize_navigation`、M地图点建筑/清除按钮(`UMapWidget`)、手机导航app(`navigation start/stop`请求，`player/navigation.md`)、T键测试。`SetNavigationTarget`/`ClearNavigationTarget`每次把generation加一；UE交通组件每帧比对generation，变了就按地址重新规划或清掉导航线，到达时清掉目标(`Forever/Framework/ForeverTrafficFrameworkComponent.md`"玩家导航线")。Core只存目标、不规划路线。
- 请求：`Get navigation target`、`Post navigation start {address}`(地址要能定位到对象，否则404)、`Post navigation stop`，见`common/implement.md`。
- 存档：地址写在`world.player`段末尾(设置字典之后)；读档时有地址就`SetNavigationTarget`，generation变成非0，读档后UE按它重新规划(地址找不到对象时UE打警告并清掉)。出入口的选择不存。

## 存档(PlayerSaveCodec)

玩家域的存档读写，类名 `PlayerSaveCodec`，写成二进制段 `world.player`。内容：
- 游戏时钟；
- 跨天判断用的 `day`；
- 时间流速；
- 生命值；
- 5 个身体槽位里的物品：左手、右手、背包、左肩、右肩；
- 房产里的物品；
- 当前所在房间；
- 散落在各个房间里的物品（`Room::assets`）。物品属于玩家域，所以存在这一段，不存在地图段；
- 房间外的物品（`Player::worldAssets`，比如被扔出去的投掷物）：每个记地面摆位（`AssetGround`，6 个 float + `restOnBottom`，地图单位+度）和整棵物品树。**不存速度**，读档后 UE 侧按位置朝向重新生成 Actor，从静止开始模拟。这一块在段的末尾，更早的存档没有它，读到末尾就当没有。

### 关键设计

- **物品整棵树存**。每个物品记：类型（即 AssetMod 注册 id）、名字、数量、剩余使用次数（`usesLeft`，紧跟数量）、武器弹匣余量（`magazineAmmo`，紧跟`usesLeft`，-1=没用过）、mod 状态，以及它装着的东西（按名字排序，递归）。
- **物品重建**：
  - 读档时用原来的构造函数重建物品。重量、体积这些属性来自 mod 的 `SetProperty`，和新开局一样。
  - 装着的东西直接放回容器，不走 `AddContent` 的空间检查：存档里本来就装得下，这样 mod 改了尺寸也不会丢东西。
  - 类型已经不可用（mod 没了）的物品，连同它装着的东西一起丢弃，并打警告。
- **初始装备只在开局发一次**：装备由剧情脚本在 `game_start` 里用 `grant_asset` 发(UE 的 `PossessedBy` 不发)，读档时不广播 `game_start`，所以读档恢复出来的物品不会被覆盖。
- **读档失败不留东西**(2026-11-29)：`Load` 用 `unique_ptr<Player>` 持有，失败时已经放进房间的物品先摘下来删掉，再析构 Player，见 `Core/common/save.md`"读档失败的回收"。

### 相关的 UE 侧状态

存在 `ue` 段，由 `ForeverSaveSubsystem` 写、`AForeverFrameworkActor::RestoreControlledPawn` 读：
- 玩家操控对象的位置和朝向、视角朝向；
- 激活的肩膀武器 `weaponSlot` 和弹匣余量 `magazineAmmo`。(读档时的弹匣余量现在以物品身上的`magazineAmmo`为准，此处是冗余的)读档后用 `AForeverCharacter::RestoreWeaponState` 改回存档时的状态。

### 资产的options与scriptStarted
`WriteAsset/ReadAsset`在mod状态之后追加`U32 options数量 + 各Str`、`U8 scriptStarted`；`ReadAsset`读完把脚本里的`name`变量改回存档里的名字。

### 天气和风
worldAssets之后：天气类型U8+强度F32+剩余游戏毫秒F64，再是风力F32+剩余游戏毫秒F64。更早的存档没有就当晴天、微风+新抽倒计时。没升版本号。见`weather.md`、`wind.md`。

### 音乐音轨(2026-11-27)
天气之后追加：U32轨道数，每条 Str名字/Str asset/U8 loop/U8 paused/F64 position。读到段尾(更早的存档)就当没有音轨。
读回来每条取新的generation，UE第一帧就从存下的进度接着放。没升版本号。见`music.md`。

### 地面摆位和统一Fixture(2026-12-29)

- `WriteAsset`现在只写普通`AssetMod`物品，标记字节恒为0。旧的无mod固定物(标记1)已删除，读档读到1只消费旧字段并打Warning丢弃；
  现在的固定物都是`AssetMobility::Fixture`的普通AssetMod(包括房里的床)。
- 五个手槽仍然是每槽一个U8标记：0=空，1=后面跟一个Asset；右手槽用2表示"和左手是同一个Asset指针"
  (双手物品写在两槽里的别名)，读档直接复用左手已读出的指针，不再反序列化一份。其余槽仍只有0/1。
- 房间里的物品和室外的物品，每件前面都写地面摆位(6个F32 + 1个U8的`restOnBottom`)，读回来`SetGround`。
  室内物品以前不存位置，读档后场景里看不到；现在存了，UE层按它流式生成实体。
- 读地图段不会重建房间物品(读档不调`Layout`，也不调`Map::BuildRoomAssets`)，房间里的物品全靠这一段恢复。
- 读完物品后仍需把房间里的和室外的资产登记给物品框架，见`Forever/Framework/ForeverAssetFrameworkComponent.md`。

### 短信(2026-11-28)
音乐音轨之后追加短信库：`I64 nextId`、`U32 条数`、每条`I64 id, Str from/to/content/label, U32+Str options, I32 reply, I64 replyTo, U8 read, Time, Str senderScript`。
读到段尾就当空库(更早的存档)。`senderScript`是发短信脚本的稳定键，读档后玩家回复照样送回原脚本。没升版本号。见`sms.md`。

### 全局设置字典(2026-11-28)
短信库之后追加：`U32 条数`，每条`Str 键, U8 类型(0 int/1 double/2 bool/3 string), 值`，按键排序；读档逐条走`GlobalSettings::Set`(Core认的键照样校验)。时间流速也在字典里，段头原来的`F64 timeFlowRatio`已删掉(旧存档读不了，按约定不管)。没升版本号。见`settings.md`。
