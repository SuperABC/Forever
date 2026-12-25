# room_train_station.h / room_train_station.cpp

## 职责

`TrainStationRoom`(`room_train_station`)：火车站候车厅，`building_train_station`3楼南北两个大厅用它(single 0/1)。

## 关键设计

- 候车厅：临轨道一侧全敞开，留出上下车通道；里面成排连排椅，两端墙放售货机、时刻屏、饮水机。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。
- `Layout()`先把靠轨道的一侧留空(`p.Keep`)，再给楼梯口、电梯口到房间中心留通道并让它们周围不放东西；然后成排摆`WaitSeatDouble`、两端售货机/饮水机/垃圾桶、墙上的时刻屏、地面信息屏、充电桩和绿植，最后按`HangHallLamps()`挂灯。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)、同目录的`room_furnish.*`、`room_furniture_catalog.h`。
- 被谁依赖：`basic.cpp`注册；`building_train_station.cpp`按id分配。
