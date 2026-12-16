# room_airport.h / room_airport.cpp

## 职责

`AirportRoom`(`room_airport`)：room域的默认实现之一。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- 带`isWorkspace`的房间(商店/仓库/工坊)，Organization按容纳量一半定员。
- **`AirportRoom`**：`SetProperty()`为空。机位不再由房间定义：`building_airport.cpp`的1楼用`preset_station_plane_fg+`布局，布局里有2个`parkings`矩形(停机坪，位置在布局编辑器里调)，`AssignParking(0,i,spec)`(`spacing=-1`=整个矩形一个机位，`stocked`+`offRoad`)、只停`plane`；2026-12-16起2楼两间候机厅用它。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。
- **内饰**(2026-12-16)：候机厅：成排连排椅，登机口柜台，航班屏，售货机，充电桩。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
