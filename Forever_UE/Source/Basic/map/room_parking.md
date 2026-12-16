# room_parking.h / room_parking.cpp

## 职责

`ParkingRoom`(`room_parking`)：Shop/Factory地下停车场room，ShopBuilding和FactoryBuilding共用。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- 带`isWorkspace`的房间(商店/仓库/工坊)，Organization按容纳量一半定员。
- **`ParkingRoom`**：只表示"这个房间语义上是停车场"，`SetProperty()`为空——不再有任何车位信息。车位几何来自layout的`parkings`，由各停车场建筑的`Layout()`用`BuildingMod::AssignParking`挂到这个房间上(间距/可停种类直接写在各停车场建筑的`Layout()`里)，Core生成`ParkingSlot`，见`Core/map/room.md`"停车位"。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。
- **内饰**(2026-12-16)：停车房：只沿墙放消火栓、灭火器、垃圾桶。家具不挡车，绝不摆进车道和车位。天花板上吊灯盘`GarageLight`(`Tools/Internal/Furniture/fam_industry.py`，灯罩是自发光材质，常亮，不放真光源)：整间按约6米×8米分格，每格一盏，挂在离格子中心最近、又不在任何障碍区(`RoomLayoutInfo::blocked`：坡道/楼梯洞口、电梯、车位)上方的地方，所以灯都在车道上方，不会悬在坡道洞口里；格子里找不到就不挂。现在的停车房都在地下(各建筑的`-1`层及以下)。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
