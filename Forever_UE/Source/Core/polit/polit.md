# polit.h / polit.cpp

## 职责
政治域，和Map/Populace/Society平级。首个concept是党派`Party`(Dependence/Core/Basic三级)。持有党派、`GovernmentPolicy`、
`PowerCatalog`；每月进入新月份时全体在城成年市民自动投票选出执政党，执政党的提议调整政策基础值；党内由脚本式党代会选党首；
党首/执政党可分配Core定义的权力词汇。**城市运转不依赖任何职位**；没启用任何党派时所有政策保持默认，什么都不做。

## 生命周期
- `Polit()`取工厂；`Bind(map, populace, society)`接上其它域并`society.BindPolicy(&policy)`(Polit必须比Society活得久；
  UE侧删除顺序是先polit后society，Polit析构不碰Society)；
- `Init(request, now)`只在新开局调用：每个启用的党派id建一个`Party`，党员按mod的`memberCount`从"在城成年人"池无放回随机抽(跨党互斥，池不够就抽到没人)，
  再选会议室：mod在`ChooseMeetingRoom`里`Get "random room"`(type=`room_meeting`)，Core校验地址有效且没被前面的党占用，否则重调，**最多4次**，仍失败则无会议室(地图上没有`room_meeting`时也是这样；没有会议室的党党代会线上召开，见下)；
  读档**不再调**(存档值为准，见`polit.md`)；
- `Step(now)`每个WorldStep调一次(不受crossedDay限制，所以步长<=1小时才不会漏党代会窗口)：月份变化→选举；每党推进党代会；清理离城/死亡党员。

## 选举
- 开局没有执政党。`Step`第一次只记下当前`lastMonthKey`不选举；月份第一次变化（进入第二个月的第一`Step`）才举行第一次选举，之后每次进入新月份（月初）选一次。
- 选民=在城成年人（不参与模拟的市民不投票、也不进候选党员池，见`populace/citizen.md`）。身份=财富百分位`pct`(`Emigration::NetWorth`排名0~1)、是否退休、是否失业、所在户有无未成年。
- 每党对每项政策的有效比例`r=clamp(target/current, 0.9, 1.1)`(没提议=1，当前值<=0时也是1；Core夹的是比例，所以mod不能一步调超过±10%)。
- 选民利益权重`w`：税类`-(TAX_BASE+TAX_WEALTH*pct)`；福利类`(1-pct)*(BENEFIT_OTHER+(1-BENEFIT_OTHER)*是否该项受益人)`；移民`(pct-0.5)*2`。
  效用`u=sum w*(r-1)`，支持度`S=exp(VOTE_K*u)*(当前执政? 1/(1+FATIGUE*terms):1)`，投给S最大者，平局用`core.polit`随机流。
  系数是polit.cpp里的`POLIT_*`宏(TAX_BASE 0.1、TAX_WEALTH 0.3、BENEFIT_OTHER 0.5、VOTE_K 4.0、FATIGUE 0.1)。
- 得票最多者执政(平票随机)；同党连任`terms++`，否则`terms=1`并清掉旧执政党的权力；然后把胜者的`r`乘到政策基础值上(夹[min,max])，
  立即`AssignPowers`(不依赖党首)。

## 党代会
- 日程由mod的`GetCongress(year, month)`给(`day==0`本月不开)；内置两党都是每月1号12:00~15:00。
- 执政党执政期间不开党代会(落选后恢复)；候选人排除缺席者。start/end同一步都已过(跳时间)就依次补发。
- 到点入队start通知；end时先统计到场，再选党首，再入队end通知。到场的算法分两种：
  - 有会议室：`Room::GetOccupants()`∩党员，也就是这时候真的在会议室里的党员。
  - **没有会议室(`Party::MeetsOnline()`)：线上召开**。通知照发但`address`为空，收到通知的人不用去任何地方(内置的`citizen_common.script`只在地址非空时才导航，所以不产生任何寻路)；全体在城党员都算到场，党首照常选。这样地图上没有会议室、或者会议室被别的党占了，都不影响党首选举。
- 党首选举：投票人=到场党员，候选人=到场党员(不含自己)；权重=投票人`GetAcquaintances()`里有该候选人则`respect*2`、没有则1，
  每人按权重加权随机抽一票，得票最多者当党首(平票随机)；到场不足2人不选，沿用旧党首。
- 通知队列`ConsumeMeetingNotices()`：Core不发脚本事件，UE层(`ForeverFrameworkActor`的`onPoliticsTicked`)取走后对每个党员(跳过玩家操控的)
  调`UForeverStoryFrameworkComponent::BroadcastMeeting`，由`citizen_common.script`的`common_meeting_start/end`里程碑让党员去会议室/回家(线上召开时地址为空，脚本什么都不做)。

## 成员与权力
- 死亡、离城和被移除的党员每步清除(`RemoveGoneMembers`只看`IsActive`)；党首被移出则清空党首；新生/迁入市民不动态入党。
- `AssignPowers`校验：mod返回的姓名必须是党员、权力id必须已在`PowerCatalog`登记，否则忽略(日志`power_rejected`)。
  `PowersOf(citizen)`/`HoldersOf(powerId)`做C++查询。

## 随机与日志
- Core自己的随机用`CORE_RANDOM_SCOPE("core.polit")`；各党mod的流走`RandomRegistry::BindInstance`。
- 所有政治事件都写政治日志，见`polit.md`。

## 依赖关系
- 依赖：Map/Populace/Society、`PartyFactory`、`PolicyCatalog`、`PowerCatalog`。被`WorldStep`(`WorldDomains::polit`)调用。
- 政治日志落点由`ForeverFrameworkActor`(UE)和`suite_polit.cpp`(CoreTest)设置。
- 存档`PolitSaveCodec`被谁依赖：`save.cpp`(BuildArchive/Load)、`ForeverFrameworkActor`(读档)、`ForeverSaveSubsystem`(往返校验)、`suite_save.cpp`(CheckPolitRoundTrip)。

## 党首当选/卸任通知(2026-11-28)
`LeaderNotice{party, partyName(Party::GetDisplayName), citizen, elected, reason, other}`队列，`ConsumeLeaderNotices()`取走(同`ConsumeMeetingNotices`)：
- `ElectLeader`选出的人和原党首不是同一个人时：原党首非空先入一条卸任(`reason=replaced`，`other`=新党首)，再入一条当选(`other`=前任，可空)。连任、到场不足2人沿用都不发。
- `RemoveGoneMembers`清空党首时入一条卸任，`reason`=`dead`/`departed`/`removed`(被`remove_npc`移除)，`other`为空。
- 每条写政治日志`leader_notice`。UE层`onPoliticsTicked`在党代会通知之后取走，发`party_leader`事件(`action=elected/ended`，见`Dependence/story/event.md`)；跳时间时这个hook每一步都跑。

## 政治日志

政治域日志：Core里所有政治事件只调`PolitLog(now, category, body)`，由调用方用`SetPolitLogSink`决定落点——
CoreTest的sink写stdout(带`--out dir`时同时写`polit.log`)，UE的sink接`LogPolit`(PIE日志里搜"LogPolit")。没设sink时丢弃。

### 格式
机器可grep的单行：`[polit] <游戏时间> <类别> key=value ...`。小数统一用`PolitNum`(保留3位)。

### 类别一览
- 初始化：`init`(各党成员数)、`party`(党派mod id/成员名单)、`meeting_room`(会议室每次尝试的地址、是否重叠、最终结果)；
- 月初选举：`election`(选民人数/汇总/胜者/terms)、`proposal`/`proposal_rejected`(各党逐项政策的提议比例及被拒原因)、`votes`(各党得票)、
  `policy`(每项政策旧值→新值，是否触到上下限)、`power`/`power_rejected`(权力分配及被拒原因)、`ruling_lost`(旧执政党权力清空)；
- 党代会：`congress_plan`(本月日程)、`congress_skipped`(执政党本月不开)、`congress_start`(通知了多少党员；线上召开带`mode=online`、地址为空)、`attendance`(到场名单；线上召开带`mode=online`，名单是全体在城党员)、
  `leader_vote`(逐个投票人投给谁及权重，有关系的标出respect)、`leader_tally`(各候选人得票)、`leader`(最终党首)、
  `leader_cleared`、`congress_end`；
- 成员：`member_removed`(死亡/离城)。

CoreTest的断言既解析这些行也读`Polit`状态，二者互相印证。

### leader_notice(2026-11-28)
党首当选/卸任通知入队时写一行：`party=<id> citizen=<姓名> kind=elected|ended [reason=replaced|dead|departed|removed] other=<前任/继任>`，见`polit.md`。

## 存档(PolitSaveCodec)

政治域的存档读写：`PolitSaveCodec::Save/Load`，段名`world.polit`(`SAVE_SECTION_POLIT`)，版本见`GetSaveSectionVersions`。
不升版本、不写迁移(旧档缺这一段读不回，按项目约定接受)；读档失败时`ForeverFrameworkActor`退回重新生成。

### 段内容(二进制，按顺序)
`lastMonthKey`；政策值(按目录：id+值)；党派列表，每党：mod id、mod state、`meetingAddress`、`terms`、`ruling`、党首(市民下标)、
党员(市民下标列表)、当月党代会进度(`monthKey`/`day`/start/end/`started`/`ended`/`skipLogged`)、权力分配((权力id, 担任者下标))。

### 关键设计
- 市民用`Populace::GetCitizens()`的下标引用，所以必须在Populace按同一份存档恢复之后读。
- 会议室只存地址，读档时`Map::LocateRoom`重新解析，**不再调`ChooseMeetingRoom`**。
- 政策值通过`PolicyCatalog::Apply`写回(同样夹[min,max])。
- `Polit::Load`成功时已经`Bind`好。
