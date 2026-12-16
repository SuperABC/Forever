# room_roof.h / room_roof.cpp

## 职责

`RoofRoom`(`room_roof`)：屋顶设备：成排空调外机、冷却塔或机组、主风管、排风机、水箱、太阳能、天线。小屋顶偏热水器和晾晒，大屋顶偏空调机组。2026-12-16新增。

## 关键设计

- 没有工位、房租、仓储，不影响经济；市民也不会被分到这里。
- 声明tag `roof`(权重1)，没有自带component：以后加同tag的新房间，把这里的权重改成0就会被取代。
- **内饰**：`Layout()`用共用布局库摆(`room_furnish.md`)，只看房间大小、门窗和障碍区，不认识具体建筑；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`、同目录的`room_furnish.*`、`room_furniture_catalog.h`(生成的尺寸表)。
- 被谁依赖：`basic.cpp`注册；各住宅/办公/商业楼的屋面层(`*_fr`模板)，按`roof` tag分配，component由建筑给(`component_empty`)。
