# room_checkin.h / room_checkin.cpp

## 职责

`CheckinRoom`(`room_checkin`)：自助值机厅：值机柜台靠里，中间几组背靠背自助机，行李推车和航班屏。2026-12-16新增。

## 关键设计

- 没有工位、房租、仓储，不影响经济；市民也不会被分到这里。
- **内饰**：`Layout()`用共用布局库摆(`room_furnish.md`)，只看房间大小、门窗和障碍区，不认识具体建筑；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`、同目录的`room_furnish.*`、`room_furniture_catalog.h`(生成的尺寸表)。
- 被谁依赖：`basic.cpp`注册；`building_airport`1楼临街正中。
