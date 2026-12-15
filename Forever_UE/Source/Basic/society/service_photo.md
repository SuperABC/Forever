# service_photo.h / service_photo.cpp

## 职责

`PhotoService`(`service_photo`)：照相馆的服务需求(2026-12-11)。大类`photo`，权重1，暂停面板显示名"留影"，线下服务。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`SVC_*`宏：

- `DailyDemand`：不满0岁0份；按本人财富(账户余额+存款+国债本金)走S形饱和曲线`SaturatingDemand`(见`service_common.md`)：下限1 / 180份/天、上限1 / 30份/天、中点1万元、指数2，钱越多需求越高。2026-12-12起，之前是三档跳变：不到2000元1 / 180、2000元~1万元1 / 90、超过1万元1 / 30。
- `Budget(b) = b / 30`：整户财富(全体成员余额+存款+国债，2026-12-12起)摊到一个月。现在只有一个质量档，预算不够也照样买。
- 换算：线性，`p = 100 × (1 − d / (180 × daily))`，即180天没享受到掉到0%。
- `DecayPercent`：每天固定扣100/180个百分点，和`daily`无关；`daily = 0`时不扣。
- 供给：`organization_photo`报`type == "photo"`的`ServiceOffer`。大类不是mod id，不写依赖。
- 波动(2026-12-15)：每人每天±50%，全城每天±20%。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
