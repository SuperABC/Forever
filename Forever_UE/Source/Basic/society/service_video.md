# service_video.h / service_video.cpp

## 职责

`VideoService`(`service_video`)：看短视频需求。大类`video`，权重1，暂停面板显示名"短视频"，线上服务(不出门)。接口见`Dependence/society/service_mod.md`。

## 关键设计

数值写成文件顶部`VIDEO_*`宏：

- `DailyDemand`：不满18岁0份；18岁及以上按本人财富(账户余额+存款+国债本金)：不到2000元0份，2000~5000元1份，超过5000元2份。和原来写死在`economy.cpp`里的视频需求一样。
- `Budget(b) = 0.002 × b + 1000`(分)：整户余额的千分之二再加10元。现在只有一家质量0.1、单价10元的视频公司，只有一个质量档，预算不够也照样买最低档，所以结果和原来的固定档一样；以后有了不同档的视频供给才起作用。
- 换算：线性，`p = 100 × (1 − d / (4 × daily))`，即4天没看到视频掉到0%(有钱人每天2份，上限8份，4天正好累积满)。
- `DecayPercent`：每天固定扣25个百分点，和`daily`无关。`daily = 0`(不看视频的人)不扣，保持100%。
- 供给：`organization_video_company`报`type == "video"`的`ServiceOffer`。大类不是mod id，不写依赖。

## 依赖关系

- 依赖：`Dependence/society/service_mod.h`。
- 被谁依赖：`basic.cpp`注册(`RegisterModServices`)。
