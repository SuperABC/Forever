# daylight.h / daylight.cpp

## 职责

由游戏日期和纬度算太阳的赤纬、日出日落，以及"现在该不该亮灯"。天空、路灯、车灯、室内灯都用这一份，改一处全变。

## 关键设计

- **`Daylight::Compute(时间, 纬度)`**：黄经从春分(约第81天)起均匀走一年，赤纬=asin(sin23.44°·sin黄经)；半昼弧=acos(-tan纬度·tan赤纬)，日出=12-半昼弧、日落=12+半昼弧。算出来超出范围是极昼(`polarDay`)或极夜(`polarNight`)，这时日出日落没意义。
- **`Sun::IsNight(钟点)`**：日落前`kLampMarginMinutes`(20分钟)到日出后20分钟算夜里。极昼恒为白天，极夜恒为夜里。这是"亮灯"的夜里，天空自己的明暗过渡在`ForeverSkyFrameworkComponent.md`。
- 不存状态，每次现算；纬度是全局设置(`GlobalSettings::kLatitude`，默认北纬30度)，由调用方传进来。

## 依赖关系

- 依赖：`common/utility.h`(`Time`)。
- 被谁依赖：`Core/map/room_light`、`ForeverSkyFrameworkComponent`(画太阳)、`ForeverLampFrameworkComponent`(路灯，车灯读它的亮度)。
