# ForeverDamage.h / ForeverDamage.cpp

## 职责

`FForeverDamage`：`single_damage`/`area_damage`两个Change的UE层执行体(静态函数，没有状态)。伤害数值、距离衰减、部位倍率都由**脚本**算好传进来，
这里只做"扣血 + 受伤/致死事件 + 死亡流程"，以及范围伤害的圈选和遮挡判断。Core里没有枪/伤害的专用逻辑，`Citizen::TakeDamage`只管扣血。

## 关键设计

- `DamageCitizen(world, target, damage, source, weapon, part)`：目标是场景里的`ACitizenElement`(已死亡/没有`Citizen`什么都不做)。先`citizen->TakeDamage(damage)`；没死就广播`citizen_injured`(attacker=`source`、weapon、part、damage、health)并返回，致死的那一击只走下面的`citizen_decease`。
  凶手=`source`姓名，部位=`part`(空按`body`)。凶手是否可见：死者和凶手(按`source`姓名找到的、场景里有Actor的市民)中心点连线没被`ECC_Visibility`射线挡住(两人自己忽略)；凶手没实例化=false。死亡地址由`AForeverFrameworkActor::DescribeLocation`给出。
- **致死后的顺序**：
  1. `TakeDamage`打死以后，先算好事件要用的信息(凶手是否可见、死亡地址)；
  2. `UForeverPopulaceFrameworkComponent::CancelCitizenActivities`取消他手上的任务和通勤(要趁岗位还挂着，任务才能把岗位脚本的`task`清掉)；
  3. Core结算`Demography::SettleKilled`(遗产过户、岗位让出来、移出住户；玩家扮演的市民一样，见`Core/populace/demography.md`)；
  4. 构造`CitizenDeceaseEvent`(`reason`固定`"player"`，带凶手/武器/部位/致死伤害/可见/地址)并广播`citizen_decease`；
  5. 死的是玩家操控的市民就交给`UForeverDeathFrameworkComponent::HandlePlayerDeath`，由它接管(慢镜头/结算界面/复活)，这里直接返回，尸体先留着，继续游戏时再撤；`HandlePlayerDeath`还会再查一次`IsDead()`，已复活就不接管。
  6. 其他市民交给`HandleCitizenKilled`变成倒在地上的尸体，留在世界里(`Framework/ForeverPopulaceFrameworkComponent.md`"尸体")。若脚本在第4步广播里已经把他复活(`npc_revive`)，则照旧`HandleCitizenDeath`撤掉Actor。
  7. **玩家被同步复活**：`citizen_decease`是同步广播的，脚本可以在回调里立刻`npc_revive`或切操控。是否玩家受害者在广播前就记下；广播后死者已不`IsDead()`就不进死亡流程，也不走普通NPC的`HandleCitizenDeath`，保留当前Pawn(结算已经做过，复活仍按无钱无工作处理)。
  结算放在广播之前：脚本在事件里马上复活，复活的也是结算过的人(没有钱、没有工作)。
- `DamageArea(world, center, radius, damage, occlusion, power, source, weapon)`：`radius<=0`或`damage<=0`直接返回，`power<=0`当1。用`OverlapMultiByObjectType(ECC_Pawn)`球查询圈出范围内的`ACitizenElement`(去重、先收成弱指针再结算——致死处理会改场景)，
  逐个按到中心的距离算伤害 `damage * (1 - (距离/半径)^power)`，距离≥半径跳过；`occlusion`为真时从中心抬高30cm到市民中心一条`ECC_Visibility`线，被挡住就跳过(目标自己忽略)。**只处理市民**：范围内的玩家当前操控的市民也是`ACitizenElement`，会被炸到；`Player`自己的血量(`Player::TakeDamage`)不在这里处理。
- `ClassifyPart`：按命中点在胶囊体竖直范围里的相对高度：>=80%=`head`、>=40%=`body`、其余=`legs`。`ParseVec3`：解析脚本里`"(x, y, z)"`字符串，`spawn_effect`/`area_damage`的`position`/`normal`共用。
- 为什么用`ECC_Visibility`做遮挡而命中判定用`ECC_Pawn`：命中射线要打到市民胶囊体(Pawn预设忽略Visibility，用Visibility会穿过去)；遮挡射线找的是墙/地形，市民本来就不该挡，用Visibility正好。

## 依赖关系

- 依赖：`Element/CitizenElement`、`Framework/ForeverFrameworkActor`/`ForeverStoryFrameworkComponent`/`ForeverPopulaceFrameworkComponent`/`ForeverDeathFrameworkComponent`、`story/event.h`、`populace/citizen.h`/`populace.h`/`demography.h`。
- 被谁依赖：`UForeverAssetFrameworkComponent::ApplySingleDamage/ApplyAreaDamage`，`UForeverAssetFrameworkComponent::ApplySpawnEffect`(复用`ParseVec3`)、`UForeverWeaponComponent`(`ClassifyPart`)。
