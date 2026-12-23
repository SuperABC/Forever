# ForeverDamage.h / ForeverDamage.cpp

## 职责

`FForeverDamage`：`single_damage`/`area_damage`两个Change的UE层执行体(静态函数，没有状态)。伤害数值、距离衰减、部位倍率都由**脚本**算好传进来，
这里只做"扣血 + 致死则广播击杀事件并处理死亡"，以及范围伤害的圈选和遮挡判断。Core里没有枪/伤害的专用逻辑，`Citizen::TakeDamage`只管扣血。

## 关键设计

- `DamageCitizen(world, target, damage, source, weapon, part)`：目标是场景里的`ACitizenElement`(已死亡/没有`Citizen`什么都不做)。致死时构造`CitizenDeceaseEvent`
  (reason固定`"player"`，凶手=`source`姓名、武器种类=`weapon`、部位=`part`(空按`body`)、致死伤害、凶手是否可见、死亡地址)交给`BroadcastCitizenDecease`，再`HandleCitizenDeath`。
  凶手是否可见：死者和凶手(按`source`姓名找到的、场景里有Actor的市民)中心点连线没被`ECC_Visibility`射线挡住；凶手没实例化=false。
- `DamageArea(world, center, radius, damage, occlusion, power, source, weapon)`：用`OverlapMultiByObjectType(ECC_Pawn)`球查询圈出范围内的`ACitizenElement`(先收成弱指针再结算——致死处理会改场景)，
  逐个算伤害 `damage * (1 - (距离/半径)^power)`，距离≥半径跳过；`occlusion`为真时从中心抬高30cm到市民中心一条`ECC_Visibility`线，被挡住就跳过(目标自己忽略)。**只处理市民**：范围内的玩家当前操控的市民也是`ACitizenElement`，
  会被炸到；`Player`自己的血量(`Player::TakeDamage`)不在这里处理。载具伤害以后另加`DamageVehicle`。
- `ClassifyPart`：命中点在胶囊体上的相对高度，顶部20%=head、40%以下=legs、其余=body。`ParseVec3`：解析脚本里`"(x, y, z)"`字符串，`spawn_effect`/`area_damage`的`position`/`normal`共用。
- 为什么用`ECC_Visibility`做遮挡而命中判定用`ECC_Pawn`：命中射线要打到市民胶囊体(Pawn预设忽略Visibility，用Visibility会穿过去)；遮挡射线找的是墙/地形，市民本来就不该挡，用Visibility正好。

- **玩家被打死**(2026-11-27)：发完`citizen_decease`后先问`UForeverDeathFrameworkComponent::HandlePlayerDeath`，死的是玩家扮演的市民就由它接管(慢镜头/结算界面/复活)并直接返回，
  不调`HandleCitizenDeath`(尸体留着演慢镜头，继续游戏时它再撤)；其余市民照旧。

## 依赖关系

- 依赖：`Element/CitizenElement`、`Framework/ForeverFrameworkActor`/`ForeverStoryFrameworkComponent`/`ForeverPopulaceFrameworkComponent`、`story/event.h`、`populace/*`。
- 被谁依赖：`UForeverAssetFrameworkComponent::ApplySingleDamage/ApplyAreaDamage/ApplySpawnEffect`、`UForeverWeaponComponent`(`ClassifyPart`)。

## 补充说明
- **致死后的顺序**(2026-12-23)：`TakeDamage`把人打死以后——
  1. 算好事件要用的信息(凶手是否可见、死亡地址)；
  2. `UForeverPopulaceFrameworkComponent::CancelCitizenActivities`取消他手上的任务和通勤(要趁岗位还挂着，任务才能把岗位脚本的`task`清掉)；
  3. Core结算`Demography::SettleKilled`(遗产过户、岗位让出来、移出住户；玩家扮演的市民一样，见`Core/populace/demography.md`"被打死和复活")；
  4. 广播`citizen_decease`；
  5. 死的是玩家就交给`HandlePlayerDeath`；
  6. 其他市民`HandleCitizenKilled`变成倒在地上的尸体，留在世界里(`Framework/ForeverPopulaceFrameworkComponent.md`"尸体")。脚本在第4步里已经把他复活了的没有尸体，照旧`HandleCitizenDeath`撤掉Actor。
  结算放在广播之前：脚本在事件里马上`npc_revive`，复活的也是结算过的人(没有钱、没有工作)。
- 受伤事件：`DamageCitizen`里`TakeDamage`之后，没死就发`citizen_injured`(attacker=source、weapon、part、damage、health)，
  致死的那一击只发`citizen_decease`；单体/范围伤害都走这里不区分。
