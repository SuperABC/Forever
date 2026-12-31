# emigration.h / emigration.cpp

## 职责
离开城市：一户里所有在场（`IsActive`）的成年人净资产都为负，整户搬走。

## 关键设计
- **净资产**（`NetWorth`）= 账户余额 + 存款 + 国债本金 + 持股按当前股价的市值。目前市民没有别的资产。
- **每月检查**（`Monthly`，由`Economy::Monthly`调用，不引入新的存档状态）：遍历有户的住宅房间，户里至少有一个在场成年人且全部净资产<0就整户离开。玩家当前控制的市民所在的户跳过（`protectedCitizen`）。
- 剧情角色的户(`Household::HasStoryMember`)也跳过，他们只由脚本安排，不会因为没钱离城。
- **离开流程**（`Depart`）：
  1. 清算：持股按市价卖给组织库存股、取回存款、提前赎回国债；
  2. 账户归零：负余额由城市外账户核销（`DEBT_WRITE_OFF`），正余额付给城市外（`EMIGRATE`）；
  3. 名下房产(园区、建筑、房间三层独立扫描)全部转成政府公有(`owner=nullptr`、`stated=true`)；随后`Map::BuildEstateAssets()`重建不动产资产，旧`EstateAsset`从离城者名下删掉，新增的公有房产交给`Society::SetGovernmentAssets()`。这是所有权承接，不做房屋估值/补偿转账；
  3b. 名下`VehicleAsset`对应的车直接删除，不转给政府/继承人、也不折价。Core只登记待删车名，UE先拆掉仍持有原始`Vehicle*`的Actor/替身/Controller(玩家在车内则先强制下车)，之后`Traffic::FlushPendingVehicleRemovals()`才真正删Core对象；`WorldStep`在`onDeparted`回调之后统一flush。`remove_npc`的`inherit=true`若已把财产过户给继承人，则不再碰继承后的房产/车辆；
  4. `Citizen::Depart()`：置`departed`标记、断开岗位、结束行进、离开当前房间并清位置；
  5. `Room::RemoveResident`：移出住户，整户都走了的房子变回空房，迁入的人能住进来。
- 市民对象保留（和`isDead`一样用标记），存档下标不变；`departed`随人口段存档。家(`GetRoom`)留着当记录，但人已经移出户。`Monthly`遍历户表和成员表的拷贝(Depart会改它们)。
- 第1步的清算是`Emigration::Liquidate`，第1~3b步是`Settle`，离城和被移除共用。自然死亡不走这里，遗产原样过户给继承人(`populace/demography.md`)。`Economy::Daily`和`Emigration::Remove`把`Map*`/`Traffic*`传进`Settle`；不接地图的纯Core测试可留空(只保留旧的房间房主清理)。
- **剧情移除**(`Remove`，2026-11-28，`remove_npc`用)：只移这一个人，不连带整户；清掉怀孕和待搬出标记，`Settle`(结算和离城完全一样，钱带出城；`remove_npc`写了`inherit`时UE层先调`Demography::Bequeath`把财产过户给继承人，这里就没有东西可结了)，`Citizen::Remove()`打上`removed`，再`Room::RemoveResident`。已经不在场的什么都不做。UE层`AForeverFrameworkActor::ApplyRemoveNpc`调用，调之前先`HandleCitizenDeath`撤Actor、取消通勤和任务。
- UE层：`Economy::Daily`把当天离城的市民放进`DailyReport::departed`，`AForeverFrameworkActor`据此调用`UForeverPopulaceFrameworkComponent::HandleCitizenDeath`销毁Actor，之后流式生成都因`!IsActive()`跳过他们。

## 依赖关系
- 依赖：`Society`（账本、Treasury、Market）、`Organization`、`Room`、`Household`、`Citizen`。
- 被谁依赖：`Economy`。
