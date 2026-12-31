# room_security.h / room_security.cpp

## 职责

`SecurityRoom`(`room_security`)：安检：中间留通道，两边一组组安检机+安检门顺着人流摆，前面排队隔离带。2026-12-16新增。

## 关键设计

- 没有工位、房租、仓储，不影响经济；市民也不会被分到这里。
- **内饰**：`Layout()`用共用布局库摆(`room_furnish.md`)，只看房间大小、门窗和障碍区，不认识具体建筑；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`、同目录的`room_furnish.*`、`room_furniture_catalog.h`(生成的尺寸表)。
- 被谁依赖：`basic.cpp`注册；`building_train_station`1楼南北门厅、`building_airport`1楼临街偏东。
