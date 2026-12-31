# service.h / service.cpp（市民服务需求，2026-12-11）

## 职责

`Service`：一个service mod实例的Core侧包装(同`Party`)。独占一个`ServiceMod`，记注册id、大类、夹紧后的权重；所有对mod的调用都包`MOD_CALL`、
在这个实例自己的随机流里执行，并把返回值合法化(NaN/无穷/越界：每天需求和需求值按0、百分数夹到[0,100])。不保存运行时状态。

整个服务需求系统由`Society`持有和驱动，`Economy::RunServices`消费。mod接口见`Dependence/society/service_mod.md`。

## 关键设计

- **生命周期**：`Society`构造时(新开局和读档都走构造)对`ServiceFactory::GetRegisteredIds()`(按id排序)每个启用的id建一个`Service`，`~Society`删除；一局里不增删(同武器/党派)。
  建实例在专用域流`core.service`里(mod构造函数/`SetProperty`抽随机数不影响其它域)。Society已经在UE`EndPlay`卸载mod之前删除。
- **大类**(`Society::ServiceCategory`)：按大类id排序；只收权重>0的service，一个大类全部权重都是0就不出现(不产生需求、暂停面板不显示)。显示名取按id排序第一个service的`statusName`，后面不同的舍弃并打Warning。
- **按姓名稳定分配**(`Society::AssignedService`)：64位FNV-1a哈希"姓名|大类"映射到[0,1)，在大类的service(按id排序)上按权重累积分布挑。不用随机数、不存档，新出生/迁入的人也自动有归属，同一个人永远落到同一个service。
- **需求值**存在`Citizen::serviceDemand`(大类 -> 份)，随人口段存档；没记录的大类由`Society::GetServiceDemand`用"姓名#大类"的哈希小数[0,1)当初始值，大家不会在同一天集体去买，也不用随机数。
- **未被操控的市民**(`Economy::RunServices`每天一次)：大类今天有供给者时先涨`DailyDemand(本人财富, 年龄)`×个人系数×全城系数(幅度是`ServiceMod::personalFluctuation`/`cityFluctuation`，夹到[0,1]；玩家不波动)(不超过上限`PercentToDemand(0, daily)`)，再按整数部分买，买到几份减几份，没买到的留着下次买；没有供给者的大类不涨。选档用`Budget(整户财富)÷整户这个大类今天要买的总份数`，整户财富=全体成员的余额+存款+国债本金(2026-12-12起，之前只看活期余额)。见`economy.md`"每日顺序"。
- **购买上限至少1份**(2026-12-26)：`Service::MaxDemand(daily)`返回`max(PercentToDemand(0,daily),1)`(仅`daily>0`；`daily=0`仍是0)。否则上限`EMPTY_DAYS×daily<1`时浮点需求永远凑不满`floor(需求)>=1`，这些人再久也买不到(包括低欲望的书/美容和小婴儿吃饭)。默认service mod的百分数换算用`EmptyDemandCap`同步按这个有效上限，外部mod即使百分比公式没改，Core的购买上限也兜底。**每日百分数扣减也按有效上限算**(`DecayDemandPercent`)：上限被抬到1份时一天仍然只涨`dailyDemand`，不能按原`EMPTY_DAYS`天数扣而变成一天涨`1/EMPTY_DAYS`份。
- **玩家**(`Society::TickPlayerServices`，`WorldStep::Step`每步调一次，玩家=`protectedCitizen`，开车坐车也算)：
  - 换了人：按当前需求值和每天需求算出各大类的百分数(这一步不扣)；跨天：每天需求重算，百分数不变，按新的每天需求换回需求值。
  - 之后每步`percent = DecayPercent(percent, 经过的游戏秒数, daily)`，再`PercentToDemand`写回需求值。百分数缓存在Society里(避免每帧来回换算产生误差)，不存档，读档后第一步从需求值重新算。
  - `DailyDemand`每人每天只调一次(玩家在换人/跨天时调)：mod可以在里面用随机数，调用次数不随帧率变，同种子可复现。
  - 跳时间走同一条路径。玩家不在`RunServices`里涨需求也不自动购买(同户其他人照常)，所以从A早上切到B晚上切回A，A这段时间的需求不变(用户认可的简化)。
- **满足需求**：`Society::SatisfyService(citizen, category, count)`让需求值减少count份(不低于0)，是正在推进的玩家时百分数跟着更新；脚本的`satisfy_service` Change(汉堡=1份food)走这里。
- **暂停面板**：`GetServiceCategories()`(显示名)+`GetPlayerServicePercent(player, index, percent)`，见`Forever/UI/PausePanelWidget.md`。
- **状态值低没有惩罚**：现在服务百分数到0%不会怎样，只有清醒度到0会强制睡觉，见根目录`TODO.md`。
- **出行**：`ServiceMod::online`现在只存着；以后线下服务会让市民实际出门去买。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`/`service_factory.h`、`common/error.h`(`MOD_CALL`)、`common/random.h`。
- 被谁依赖：`society/society.*`(持有和分配)、`society/economy.cpp`(每天的需求和购买)、UE的`PausePanelWidget`/`ForeverAssetFrameworkComponent`(经Society)。
