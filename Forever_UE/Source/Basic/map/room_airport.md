# room_airport.h / room_airport.cpp

## 职责

`AirportRoom`(`room_airport`)：机场候机厅，`building_airport`2楼两间用它。

## 关键设计

- **`AirportRoom`**：`SetProperty()`为空。机位不由房间定义：`building_airport.cpp`的`Layout()`里1楼用`preset_station_plane_fg+`布局，布局里有2个`parkings`矩形(停机坪，位置在布局编辑器里调)，`AssignParking(0,i,spec)`(`spacing=-1`=整个矩形一个机位，`stocked`+`offRoad`)、只停`plane`。
- **内饰**：候机厅：成排连排椅，登机口柜台，航班屏，售货机，充电桩。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
