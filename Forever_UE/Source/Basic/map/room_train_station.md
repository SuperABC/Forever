# room_train_station.h / room_train_station.cpp

## 职责

`TrainStationRoom`(`room_train_station`)：TrainStationRoom/AirportRoom：火车站候车厅/机场候机厅。TrainStationRoom是纯普通房间， AirportRoom声明了停机位。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- 带`isWorkspace`的房间(商店/仓库/工坊)，Organization按容纳量一半定员。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。
- **内饰**(2026-12-16)：候车厅：临轨道一侧全敞开，留出上下车通道；里面成排连排椅，两端墙放售货机、时刻屏、饮水机。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
