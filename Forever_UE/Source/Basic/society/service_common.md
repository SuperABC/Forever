# service_common.h / service_common.cpp

## 职责

各service mod的`DailyDemand`共用的S形饱和曲线`SaturatingDemand(wealth, low, high, midpoint, exponent)`(2026-12-12，取代原来按2000元/1万元分三档的跳变)：

```
x = wealth / midpoint
需求 = low + (high − low) × x^k / (1 + x^k)      wealth <= 0 时取 low
```

- `low`：没钱时的需求(原来的穷人值)；`high`：上限，钱再多也只会接近它(原来的富人值)。
- `midpoint`：需求正好在`low`和`high`中间的财富(分)。
- `k`(`exponent`)：S的陡峭程度。k=2时财富是中点一半走20%、2倍走80%、5倍走96%；k=3时一半走11%、2倍走89%。
- wealth是本人财富(余额+存款+国债本金)，同`ServiceMod::DailyDemand`的参数。结果有限、不为负(只要low、high不为负)。

`EmptyDemandCap(emptyDays, dailyDemand)`是各默认service的百分数换算共用的有效空窗上限：`dailyDemand<=0`返回0，否则返回`max(emptyDays*dailyDemand,1)`。与Core的`Service::MaxDemand`下限一致，避免`EMPTY_DAYS×daily<1`时需求永远买不到；服务mod自己的`DemandToPercent`/`PercentToDemand`都用它。

`DecayDemandPercent(percent, seconds, dailyDemand, emptyDays)`是默认service的玩家百分数扣减：按有效上限算，每天扣`100×dailyDemand/EmptyDemandCap(...)`个百分点。上限没被抬高时等于原来的`100/emptyDays`；上限被抬到1份时扣得慢一些，保证扣一天后需求仍正好增加`dailyDemand`(否则低需求的人一天会涨`1/emptyDays`份，和ModTest的daily契约及普通市民每天涨daily的路径不一致)。

## 依赖关系

- 依赖：无(只用`<cmath>`)。
- 被谁依赖：`service_haircut`/`service_beauty`/`service_photo`/`service_phone`/`service_massage`/`service_book`/`service_clothing`/`service_video`以及`service_food`的百分数换算；前八者的`DailyDemand`也用本文件的`SaturatingDemand`。
