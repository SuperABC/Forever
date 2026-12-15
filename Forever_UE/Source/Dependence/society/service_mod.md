# service_mod.h

## 职责

`ServiceMod`：一类市民需求的定义(2026-12-11)——属于哪个大类、每天涨多少需求、预算怎么定、需求值和玩家状态百分数怎么换算。
Core侧的领域类是`Core/society/service.h`，持有者是`Society`，消费方是`Economy::RunServices`(未被操控的市民)和`Society::TickPlayerServices`(玩家)，见`Core/society/service.md`。

## 关键设计

- **纯数据+无状态函数**：mod不保存运行时状态，市民的需求值存在Core的`Citizen`上。Core开局对每个启用的id建且只建一个实例(同武器/党派)，一局里不增删。以后需要运行时逻辑再加。
- **大类和权重是注册时的static函数**(`ServiceFactory`的`CategoryFunc`/`PowerFunc`，见`service_factory.md`)：大类(比如`"food"`)把需求和组织的供给(`ServiceOffer::type`)对上；同一大类可以有多个service mod，Core按"姓名+大类"的哈希和权重把每个市民稳定地分给其中一个。权重限制在[0,1](见`Core/common/registry.md`"权重上限")。大类不是mod id，不进依赖声明。
- **字段**(`SetProperty()`里填，`ServiceFactory::CreateService`创建后立刻调)：
  - `statusName`：这个大类在暂停面板里的显示名。同一大类多个mod写的不同时Core按id排序取第一个并警告。
  - `online`：线上服务不需要出门(视频)，线下服务以后会产生实际出行。现在只存着。
- **函数**(都是`const`，可以用随机数，Core调用时包在这个实例自己的随机流里)：
  - `personalFluctuation`/`cityFluctuation`(字段，2026-12-15)：每天需求的上下浮动幅度[0,1]，默认0。未被操控的市民每天涨`DailyDemand`×个人系数×全城系数，系数在[1−幅度, 1+幅度]均匀随机(期望1)；个人系数每人每天抽，全城系数每种服务每天抽一次。只有个人系数时几千人加起来总需求几乎不变，要有旺淡得靠全城系数。
  - `DailyDemand(wealth, age)`：这个市民每天涨多少需求。`wealth`是本人的账户余额+存款+国债本金(分)，`age`是周岁，成年线由mod自己定。Core每人每天只调一次，玩家在跨天/换操控时调一次，不每帧调(否则随机流消耗和帧率有关)。
  - `Budget(wealth)`：预算=f(整户财富)，分。整户财富=全体成员的余额+存款+国债本金(2026-12-12起，之前只看活期余额：投资逻辑会把超过备用金的钱都转走，活期一直很少，高档服务没人买得起)。Core拿"预算÷整户今天这个大类要买的份数"当单位预算，在当天单价够得着的质量档里按质量的平方加权随机挑一档(2026-12-15，之前总挑最高档)，一档都够不着就选最低档。除以30天、不看钱、余额的若干比例加底数，都用这一个函数表示。
  - `DemandToPercent(demand, daily)`/`PercentToDemand(percent, daily)`：需求值(份)和状态百分数([0,100])互相换算。`DemandToPercent(0, daily)=100`，`PercentToDemand(0, daily)`是需求上限(有限，累积到上限就不再涨；`daily`为0时可以为0)。
  - `DecayPercent(percent, seconds, daily)`：玩家被操控期间百分数按游戏秒数扣减。
  - 三个换算函数都带`daily`，由mod决定百分数和每天需求怎么挂钩。比如"任何人4天没看视频都掉到0"：换算写`p=100×(1−d/(4×daily))`，扣减固定每天25个百分点；`daily=0`的人要自己处理成不扣减。
  - **一致性**(ModTest检查)：需求值→百分数→需求值不变；需求值→百分数→扣减一天(86400秒)→需求值=需求值+daily(超过上限按上限)。这样玩家操控期间按秒扣百分数、放手后按天涨需求值，两种算法对得上。
- **买一份服务**=需求值−1，百分数由换算函数得出，不单独声明"一份加多少百分数"。
- 存档：同其它concept，`SaveState/LoadState/GetStateVersion/GetInstanceCounter`，见`common/mod.md`。

## 依赖关系

- 依赖：`common/mod.h`、`common/utility.h`。
- 被谁依赖：`service_factory.h`；`Core/society/service.*`消费；具体实现在`Source/Basic/society/service_*.h`。
