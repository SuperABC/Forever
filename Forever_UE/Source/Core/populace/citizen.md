# citizen.h / citizen.cpp

## 职责

`Citizen`：市民数据类。存姓名/性别/生日、头像、所在lot/园区/建筑/房间（家）、当前所在房间、3D坐标、
配偶/子女链接、所属户、职业(`job`)、行为调度器(`scheduler`)、性格(`Personality`)、人际关系
(`acquaintances`+`experiences`)、生命值与死亡状态、清醒度、服务需求值、对话选项。资产列表（`assets`）只存不动产和载具，不拥有所有权、不存档，见下"资产"。
同文件还有`Personality`（13项性格）和`Relation`（6项关系强度）两个小结构。

## 关键设计

- **纯Core类型，不`#include`任何UE头文件**：`Lot`/`Zone`/`Building`/`Room`只前向声明；3D坐标用裸`float`
  三元组，转UE坐标留给Forever层的`ACitizenElement`。
- **生命周期**：`Citizen`由`Populace`（`GenerateCitizens`/`SpawnCitizen`/读档）`new`并持有，`~Populace()`统一
  delete。`Citizen`自己独占`scheduler`和`experiences`，`~Citizen()`负责delete；`job`不持有（`Job`由`Organization`
  持有，见`society/job.md`）；`~Citizen()`不会把自己从房间`occupants`里摘掉，市民对象整局不销毁。
- **头像**：`avatar`是剧情脚本（`spawn_npc`的`avatar`）指定的头像名（`Resource/Avatars/`下不带扩展名的相对路径），
  空=没指定；`avatarIndex`是构造时`GetRandom(kAvatarIndexRange)`随机出的编号，UE侧对该性别图片张数取模得到
  具体哪一张（张数是磁盘文件数，Core不知道，所以存大范围随机数而不是下标）。Core只存数据、不碰图片，两个字段
  随人口段存档。见`Source/Forever/Player/ForeverAvatarSubsystem.md`。
- **`spouse`/`children`**：只保留模拟结束后双方都幸存的婚姻/亲子关系，供`Map::Checkin()`决定配偶/未成年子女
  是否搬进同一间。**不保留**父母/兄弟姐妹链接（没有消费方）；兄弟姐妹关系在生成时就写进了`acquaintances`/
  `KinshipExperience`。运行时配对结婚直接`SetSpouse`双向设上，出生时父母各`AddChild`(见`demography.md`)；`HasLivingSpouse()`=配偶在世没离城，丧偶的人算单身。
- **生育/搬出状态**(2026-11-27，只有`Demography::Daily`改，随人口段存档)：`pregnancyDue`(预产期，无效=没怀孕，`IsPregnant`)、`lastBirth`(运行时上次生育日期，开局前的不记)、`pendingMoveOut`(满18岁那天家里还有别人但没找到空房，之后每天重试搬出)。
- **两种年龄**：`GetAge(const Time& now)`按生日算（没过今年生日少一岁），运行时的成年/退休/补助/投资等判断都用它；`GetAge(int year)`是按年份差的粗年龄，只给按年回溯生成人口/入职历史/Checkin用。
- **家和当前位置是两个独立字段**：`GetRoom()`（家，`Map::Checkin`一次性设好，不搬家）与`GetCurrentRoom()`
  （当前物理位置）不能合并。`SetCurrentRoom`同步维护房间`occupants`（旧房间移出、新房间加入；死人不加入）；
  读档直接赋值字段，不经过它。Forever层渲染位置读`GetCurrentRoom()`。所属户`GetHousehold()`由
  `Room::AddResident`维护，见`household.md`。
- **3D坐标**：`hasPosition`为false表示尚未算出位置；真正的读写逻辑在Forever层`ACitizenElement::Init()`
  （首次实例化按房间中心+随机偏移算出并写回，此后复用）。`ClearPosition()`只把`hasPosition`置回false，
  不改`posX/Y/Z`——用于“没有Actor的市民瞬移到新房间”。
- **行进模拟（无Actor的市民在路上，随人口段存档）**：`BeginWalk(path, destination, now, speed)`记录路径
  （地图单位）/出发时间/速度，并把位置设为路径首点；`AdvanceWalk(now)`按“已走时间×速度”沿路径推算位置写回
  `SetPosition`，走完`SetCurrentRoom(destination)`+`ClearPosition`并返回true；`GetRemainingWalk`取剩余路径
  （首点=当前推算位置）供生成Actor后接着走；`EndWalk`/`Die`清状态。`BeginWalk`本身不碰`currentRoom`，由UE侧
  （`UForeverPopulaceFrameworkComponent`）在开始走路时置nullptr（人在路上不属于任何房间）。时间由调用方给
  （UE侧传世界秒），Core不关心时钟来源。
  存档保存行进的即时状态：目的地、速度、路径（首点=当前位置）。存档前UE侧调`RebaseWalk(now)`把路径改写成
  "从当前推算位置起的剩余路径"，读档用`BeginWalk(path, dest, 0, speed)`恢复，再由UE侧`RestartWalk(now)`把起算时间
  对齐到新关卡的游戏时钟。`wasSpawned`（`WasSpawned`/`SetWasSpawned`）记录存档时这个市民是否有Actor，
  同样随人口段存档，读档后UE侧据此先把这些市民全部生成出来，生成完清掉，不参与游戏逻辑。
- **服务需求值（2026-12-11，取代原来只给被操控过的市民的饱食度）**：`serviceDemand`是"大类 -> 需求值(份)"，全体市民都有，
  只存写过的大类，没写过的由`Society::GetServiceDemand`按"姓名#大类"的哈希给[0,1)的初始值。未被操控的市民每天在
  `Economy::RunServices`里涨、按整数部分买；玩家由`Society::TickPlayerServices`按百分数实时扣再写回。随人口段存档。见`Core/society/service.md`。
- **清醒度（2026-11-26，2026-12-11改成全体市民都有，暂定逻辑）**：`sleepiness`，1=完全清醒，开局都是1。
  **只有玩家正在操控的那个市民扣清醒度**(`Populace::Tick`的`controlled`参数)；没在操控的市民不扣、不会被强制睡觉，
  而是按`kSleepRecoverPerHour`(0.04，从0回满25个游戏小时)慢慢恢复。恢复是**惰性结算**：`sleepinessTime`记结算到的时间，
  被操控期间每个Tick`SettleSleepiness(now)`推到现在，换成操控他时`RecoverSleepiness(now)`一次补算放手以来的恢复(睡着且已到点的先醒来)。
  所以A->B->A马上切回来清醒度不变，在B身上过一段时间再切回A，A的清醒度才回升；不需要每帧遍历全体市民。
  - **下降**：醒着时每个Tick按经过的游戏时间扣，速度分时段——6点到24点每小时2%(`kSleepDropDay`)、0点到6点每小时3%(`kSleepDropNight`)；
    `SleepinessDrop(from, seconds)`把一段时间按0点/6点切开分段累加。
  - **要睡多久**：`SleepHoursFor(sleepiness) = 20 - 1/(0.0025x)`小时，x=离100%差的百分点，夹在[0,16]。清醒度在80%及以上时是0=还不困、不能睡；
    清醒16小时(68%)约睡7.5小时；0%睡16小时。
  - **睡觉**：`BeginSleep(now, hours)`记下`sleepUntil`；睡着期间不掉清醒度，到点`Populace::Tick`调`WakeUp()`回满。`Citizen`不管"跳过这段时间"。
  - **强制睡觉**：清醒度掉到0时`Populace::Tick`就地`BeginSleep(now, kForcedSleepHours=16)`并把他记进`forcedSleepers`。这一步写在Core里，不走脚本；
    世界要跟着跳时间，由`WorldStep::TickPopulace`发一条`player_sleep`(见`common/step.md`)。能掉到0的只有玩家正在操控的市民。
  - 玩家主动睡觉走脚本指令`player_sleep`(床的脚本`Resource/Story/fixture_bed.script`)，UE层执行。清醒度、是否在睡、`sleepUntil`随人口段存档。
- **`IsInSimulation`**：市民参不参与社会模拟。开局市民、迁入者、新生儿都是true；`spawn_npc`按`simulation`字段定，不写=false，这样的市民只由脚本安排(剧情角色用)。随人口段存档(2026-12-22)。
  - false时直接按标记跳过：求职和被招聘、各种补助(未成年、失业、养老)、自动理财(存款、买卖股票、认购国债)、开局抽股东、企业重启集资；
    自然死亡、配对结婚、怀孕；选举投票、入党；算迁入人数时也不算在城人口里。
  - 有家(2026-12-22)：`spawn_npc`的`home`真的住进去，自己算一户(`Household::HasStoryMember`)。这样的户不付房租、不占合住的份额、不买吃饭理发这类服务、不会离城、不会被`exclusive`赶走。
  - 工作只能由`hire_npc`安排，有了工作就和普通员工一样上下班、领工资，裁员时跳过，公司倒闭照样失业。
  - 不受影响的：账户照开(有开局的钱)，脚本转账、玩家操控他购物和打工照常；受伤死亡、日程脚本照常。
- **死亡与复活**：`isDead`是独立字段（不由`health<=0`推出）。`TakeDamage`把血量扣到0时调`Die()`；`Heal`/
  `TakeDamage`对死人无效。`Die()`：置`isDead`、血量归零、`EndWalk`、`SetCurrentRoom(nullptr)`、`ClearPosition`，
  **保留“家”**。`Revive(health=-1)`：清`isDead`，血量恢复（<=0或超过`maxHealth`取满血），**不设房间/位置**，
  需后续`npc_teleport`（destination可写`"home"`）才会在场景里出现；脚本入口是`npc_revive` Change。
  Forever层流式生成会跳过`IsDead()`的市民。默认100点血。UE层复活统一走`Demography::Revive`(被结算过的人重新入户等善后，见`demography.md`"被打死和复活")。
- **尸体**(2026-12-23)：`corpse`标记=被打死以后身体还留在世界里("死着")，`corpseYaw`是躺着的朝向(UE的Yaw，度)。`LeaveCorpse(x,y,z,yaw)`只对死人有效：
  置标记，位置写进`SetPosition`那套字段(尸体下方的地面)，UE层流式加载直接按它算距离；`ClearCorpse()`清标记和位置；`Revive()`会调它。
  自然死亡(`Demography::Kill`)不留尸体。现在没有尸体清理，尸体一直在，直到这个人复活(`TODO.md`)。两个字段追加在人口段市民记录最后存档。
  Actor怎么生成、怎么摆见`Forever/Framework/ForeverPopulaceFrameworkComponent.md`"尸体"。
- **离城**：`departed`是另一个独立标记（不可逆）。`Depart()`：置`departed`、断开岗位（`Job::SetOccupant(nullptr)`）、`EndWalk`、`SetCurrentRoom(nullptr)`、`ClearPosition`，**保留“家”和户**，账户和房产由`Emigration`结算。`IsActive()`=!isDead&&!departed&&!removed，经济结算和UE流式生成判断“人在不在场”都用它。`departed`随人口段存档。
- **被移除**(2026-11-28)：`removed`是第三个独立标记（不可逆），剧情`remove_npc`打上。`Remove()`做的事和`Depart()`一样(断开岗位、结束行进、离开房间、清位置，保留“家”)，账户和房产由`Emigration::Remove`按离城结算。`removed`追加在人口段市民记录最后存档。离城和被移除的市民，日程脚本不再响应任何事件(`Script::MatchEvent`按所有者判断)，死亡的照常响应。
- **`Personality`/`Relation`**：`Personality`13项各自`clamp(GetRandomNormal(0, 1/3), -1, 1)`（±1大致对应3σ）；
  `Relation`6项全部初始化为0。两者都支持按枚举和按脚本变量名（`operator()(name)`，未知名抛
  `InternalException`）访问。`Personality`值域统一为[-1,1]（`AdjustPersonalityValue`同样clamp到[-1,1]）；
  `Relation`强度值域为[0,1]（`AdjustAcquaintanceValue`clamp到[0,1]）。
- **`Relation::category`**：必须创建时指定（无默认构造），`AddAcquaintance(name, category)`用`insert_or_assign`
  （`Relation`不可默认构造，不能用`operator[]`）。**配偶标记`RELATIONSHIP_KINSHIP`，不是`RELATIONSHIP_ROMANTIC`**：
  情感类别专指恋人/情人，婚姻归亲属（恋爱阶段的`EmotionExperience`是历史记录，不影响这里）。没做多类别优先级：
  同时符合多种关系时，后生成的pass覆盖前者，是已知简化而非bug。
- **`experiences`与`acquaintances`**：`GetExperiences/AddExperience`持有可追溯的历史记录，与`acquaintances`
  （关系强度）对应但不是一对一，见`experience.md`。`GetCurrentLovers()`是对`experiences`的派生查询（进行中的
  `RELATIONSHIP_ROMANTIC`经历中对方不是配偶的）；`GetLastGraduationYear()`是独立存储字段（citizen自己的求学
  事实，`Society::GenerateEmploymentHistory()`用它给入职年份定下限）。`GetAcquaintances()`返回整表，供调试日志
  遍历，正常逻辑按姓名查询。
- **`options`**：对话选项文本列表，`Populace::ApplyChange`处理`add_option`/`remove_option`，`MeetOption` UI读取。

## 依赖关系

- 依赖：`populace/experience.h`（`RELATIONSHIP_CATEGORY`）、`populace/scheduler.h`（`~Citizen()`需要完整类型）、
  `map/room.h`（`SetCurrentRoom`维护`occupants`）、`common/utility.h`（随机数）；`Lot`/`Zone`/`Building`/`Room`/
  `Job`/`Household`经`class.h`前向声明。
- 被谁依赖：`Populace`（创建、`SetScheduler`）、`Map::Checkin`/`SettleCitizen`（设置住处/当前房间）、
  `PopulaceSaveCodec`（友元，直接读写私有字段）、`Society`（`SetJob`）、Forever层的`ACitizenElement`/
  `UForeverPopulaceFrameworkComponent`。

## 资产

`AddAsset/RemoveAsset/GetAssets`：列表里只能放`mobility`为`Estate`/`Vehicle`的`Asset*`（`EstateAsset`归`Map`、
`VehicleAsset`归`Traffic`，市民不拥有）。市民可以有不动产（`Map::BuildEstateAssets`按归属挂上，只记最高层）和`car`
载具（市民脚本开局发`grant_vehicle`，在家所在建筑里找空车位，见`traffic.md`"载具分配"）。不存档：不动产由owner推导，载具随traffic段存所有者下标。

## 走路速度倍率（2026-11-19）
`GetWalkSpeedFactor()=walkSpeedScale×walkSpeedJitter`：`walkSpeedScale`是脚本给的`speed`(npc_navigate/assign_task每次执行都重设，省略=1.0，下限0无上限)，
`walkSpeedJitter`是构造时抽的0.8~1.2固定扰动(临时放Core里，脚本有随机数后迁到脚本)。两者都存人口段(行走实例化概率之后)。UE层把因子乘到基准走路速度(`ForeverCharacter::walkSpeed`=180)上：
`ACitizenElement::WalkTo`写进Controller指令的`speedScale`，Core推算(`ApplyWalkResult`/`RegisterSkipWalk`)也乘它。

## 行走实例化概率
`GetWalkInstantiateProbability/SetWalkInstantiateProbability/RollWalkInstantiable/IsWalkInstantiable`：见 ForeverPopulaceFrameworkComponent.md“行走实例化概率”。

## 逃跑状态（2026-11-19）
`fleeFrom`(要远离的市民姓名，空=没在逃)：`GetFleeFrom/SetFleeFrom/IsFleeing`，随人口段存档(walkSpeedJitter之后)。具体行为在UE层(CitizenController的Flee指令)，读档后市民生成Actor时`ResumeFleeOnSpawn`接着逃。

`SetWalkInstantiable(bool)`：强制标记这趟行走不参与实例化(流式生成发现和已实例化市民重叠<1m时用)。

## 绿化区状态（2026-11-20）
`currentGreen`/`currentGreenCircle`(`GetCurrentGreen/GetCurrentGreenCircle/SetCurrentGreen`)：市民站在哪块绿化区的第几个活动圆里，和`currentRoom`**互斥**
(`SetCurrentGreen(非空)`清房间，`SetCurrentRoom(非空)`清绿化；`SetCurrentRoom(nullptr)`不碰绿化，所以出发/逃跑要显式`SetCurrentGreen(nullptr,-1)`)。
站在绿化里时`hasPosition`仍为true(圆内某一点)。**Citizen记录的位置统一是脚底高度**(和Core推算行走的路径点一致；2026-11-20起房间里的也改成脚底，不再是胶囊体中心)，UE层只在`ACitizenElement::Init`(生成)抬一个半胶囊高、在回收/存档/瞬移写回时减掉。
行进目的地可以是绿化区：`BeginWalkToGreen(path, green, circle, now, speed)`写`walkGreen/walkGreenCircle`(此时`walkDestination`为空)，`GetWalkGreen/GetWalkGreenCircle`读；
`IsWalking()`两种目的地都算。`AdvanceWalk`走完：目的地是绿化区=`SetCurrentGreen`+位置落在路径终点(不`ClearPosition`)，是房间=`SetCurrentRoom`+`ClearPosition`；
`RebaseWalk`(存档时改写剩余路径)和`BeginWalk`/`EndWalk`/`Die`/`Depart`都认绿化目的地并清绿化状态。
存档(`populace.cpp`，追加在人口段末尾)：`currentGreen`(`Map::GetGreens()`下标+圆序号)和`walkGreen`(同)，读档依赖地图绿化区先恢复。

## 身高体重(2026-12-22)

- **基础属性**里和身材有关的只有两项：成年身高`adultHeight`(厘米)、成年体重`adultWeight`(公斤)，新建市民时由`Populace::ResolveAttributes`定(`spawn_npc`写的 > 日程mod声明的 > 按性别的标准值随机，见`populace.md`"基础属性")，随存档保存(追加在市民记录最后，没升段版本)。
- **现在多高多重是推算出来的**，不存：
  - `GetHeight(now)`：15岁以前 = 成年身高 × 该年龄的标准身高 ÷ 15岁的标准身高，按月线性插值；15岁以后就是成年身高。
  - `GetWeight(now)` = 成年体重 × (现在身高 ÷ 成年身高)^2.7。成年70公斤的男性，出生约2.4公斤、5岁约20公斤、10岁约39公斤。
- **标准身高**(厘米，`citizen.cpp`的`kGrowthMale`/`kGrowthFemale`)：头两年长得最快，女孩10~12岁略高于男孩，15岁男175、女165(`StandardAdultHeight`)。

  | 年龄 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | 男 | 50 | 76 | 88 | 97 | 104 | 111 | 118 | 124 | 130 | 136 | 141 | 147 | 154 | 162 | 169 | 175 |
  | 女 | 49 | 74 | 86 | 95 | 103 | 110 | 116 | 122 | 128 | 134 | 141 | 148 | 154 | 159 | 163 | 165 |

- UE侧只用`GetHeight(now)`把角色缩放到这么高(`Forever/Element/CitizenElement.md`)；体重目前没有任何地方用，脚本也读不到身高体重。
- `SetGender`/`SetBirthday`只给`Populace::SpawnCitizen`在`spawn_npc`没写性别生日时补日程mod声明的值，别处不要用(性别生日牵涉配偶、亲子关系)。
