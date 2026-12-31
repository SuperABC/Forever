# service_clothing.h / service_clothing.cpp

## 职责

`ClothingService`(`service_clothing`)：服装店的服务需求(2026-12-11)。大类`clothing`，权重1，暂停面板显示名"着装"，线下服务。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`SVC_*`宏：

- `DailyDemand`：不满0岁0份；按本人财富(账户余额+存款+国债本金)走S形饱和曲线`SaturatingDemand`(见`service_common.md`)：下限1 / 60份/天、上限1 / 5份/天、中点1万元、指数2，钱越多需求越高。2026-12-12起，之前是三档跳变：不到2000元1 / 60、2000元~1万元1 / 20、超过1万元1 / 5。
- `Budget(b) = b / 30`：整户财富(全体成员余额+存款+国债，2026-12-12起)摊到一个月。两个质量档(2026-12-12)：廉价服装0.3/300元、高档服装0.6/1500元，单位预算够1500元的户(主要是富人)选高档，其余买廉价；一档都够不着也照样买廉价。
- 换算：线性，`p = 100 × (1 − d / (60 × daily))`，即60天没享受到掉到0%。
- `DecayPercent`：每天固定扣100/60个百分点，和`daily`无关；`daily = 0`时不扣。
- 供给：`organization_clothing_cheap`(廉价服装，质量0.3、300元)和`organization_clothing_luxury`(高档服装，质量0.6、1500元)都报`type == "clothing"`的`ServiceOffer`，市民按预算选档(2026-12-12拆成两档)；`asset_clothes_cheap`/`asset_clothes_luxury`用`satisfy_service`满足1份。大类不是mod id，不写依赖。
- 波动(2026-12-15)：每人每天±50%，全城每天±20%。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
