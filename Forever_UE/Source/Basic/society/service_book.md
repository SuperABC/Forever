# service_book.h / service_book.cpp

## 职责

`BookService`(`service_book`)：书店的服务需求(2026-12-11)。大类`book`，权重1，暂停面板显示名"阅读"，线下服务。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`SVC_*`宏：

- `DailyDemand`：不满6岁0份；按本人财富(账户余额+存款+国债本金)走S形饱和曲线`SaturatingDemand`(见`service_common.md`)：下限1 / 60份/天、上限1 / 7份/天、中点1万元、指数2，钱越多需求越高。2026-12-12起，之前是三档跳变：不到2000元1 / 60、2000元~1万元1 / 20、超过1万元1 / 7。
- `Budget(b) = b / 30`：整户财富(全体成员余额+存款+国债，2026-12-12起)摊到一个月。现在只有一个质量档，预算不够也照样买。
- 换算：线性，`p = 100 × (1 − d / (30 × daily))`，即30天没享受到掉到0%。
- `DecayPercent`：每天固定扣100/30个百分点，和`daily`无关；`daily = 0`时不扣。
- 供给：`organization_bookstore`报`type == "book"`的`ServiceOffer`；asset_book用`satisfy_service`满足1份。大类不是mod id，不写依赖。
- 波动(2026-12-15)：每人每天±50%，全城每天±20%。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
