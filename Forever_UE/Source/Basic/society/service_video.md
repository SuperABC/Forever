# service_video.h / service_video.cpp

## 职责

`VideoService`(`service_video`)：看短视频需求。大类`video`，权重1，暂停面板显示名"短视频"，线上服务(不出门)。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`VIDEO_*`宏：

- `DailyDemand`：不满18岁0份；18岁及以上按本人财富(账户余额+存款+国债本金)走S形饱和曲线`SaturatingDemand`(见`service_common.md`)：下限0、上限5份/天、中点1万元、指数3。2000元约0.04份、5000元约0.56份、1万元2.5份、2万元约4.44份。2026-12-12起，之前是不到2000元0份、2000~5000元1份、超过5000元2份的三档跳变。
- `Budget(b) = 0.002 × b + 1000`(分)：整户财富(全体成员余额+存款+国债，2026-12-12起)的千分之二再加10元。现在只有一家质量0.1、单价15元(2026-12-12从10元调高)的视频公司，只有一个质量档，预算不够也照样买最低档，所以结果和原来的固定档一样；以后有了不同档的视频供给才起作用。
- 换算：线性，`p = 100 × (1 − d / (4 × daily))`，即4天没看到视频掉到0%(有钱人每天2份，上限8份，4天正好累积满)。
- `DecayPercent`：每天固定扣25个百分点，和`daily`无关。`daily = 0`(不看视频的人)不扣，保持100%。
- 供给：`organization_video_company`报`type == "video"`的`ServiceOffer`。大类不是mod id，不写依赖。
- 波动(2026-12-15)：每人每天±50%，全城每天±20%。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
