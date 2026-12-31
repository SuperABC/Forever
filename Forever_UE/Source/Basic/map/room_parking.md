# room_parking.h / room_parking.cpp

## 职责

`ParkingRoom`(`room_parking`)：地下停车场room，商业楼、办公楼、住宅高密度楼和汉堡厂的地下车库用它。`SetProperty()`为空：只表示这个房间语义上是停车场，不带车位信息。

## 关键设计

- **车位**：几何来自layout的`parkings`，由各停车场建筑的`Layout()`用`BuildingMod::AssignParking`挂到这个房间上(间距/可停种类直接写在各停车场建筑的`Layout()`里)，Core生成`ParkingSlot`，见`Core/map/room.md`"停车位"。
- **内饰**：停车房：只沿墙放消火栓、灭火器、垃圾桶。家具不挡车，绝不摆进车道和车位。天花板上吊灯盘`GarageLight`(`Tools/Internal/Furniture/fam_industry.py`，灯罩是自发光材质，常亮，不放真光源)：约6米×8米一盏，用`Planner::HangGrid`挂，避开坡道/楼梯洞口、电梯和车位，所以灯都在车道上方。现在的停车房都在地下(各建筑的`-1`层及以下)。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
