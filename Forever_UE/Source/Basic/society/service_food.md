# service_food.h / service_food.cpp

## 职责

`FoodService`(`service_food`)：吃饭需求。大类`food`，权重1，暂停面板显示名"饱食度"，线下服务。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`FOOD_*`宏：

- `DailyDemand`：和财富无关。0岁0.4份，到15岁线性涨到1份，15岁及以上都是1份。
- `Budget(b) = b / 30`：整户财富(全体成员余额+存款+国债，2026-12-12起)摊到一个月。超市(商品质量、零售价)、路边摊(商品质量+0.1、零售价1.2倍)、餐厅(质量0.5、零售价2倍)三档，钱越多的户选得起越高的档。
- 换算：线性，`p = 100 × (1 − d / (2 × daily))`，即2天没吃到饭掉到0%(需求上限=2天的量)。
- `DecayPercent`：每天固定扣50个百分点，和`daily`无关。一整天不吃饭从100%掉到50%，第二天掉到0%。`daily = 0`时不扣。
- 供给：`organization_restaurant`/`organization_stall`/`organization_shop`报`type == "food"`的`ServiceOffer`；汉堡`asset_burger`用`satisfy_service`满足1份。大类不是mod id，不写依赖。
- 波动(2026-12-15)：每人每天±20%，全城每天±10%。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
