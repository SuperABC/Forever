# room_burger_factory.h / room_burger_factory.cpp

## 职责

`BurgerFactoryRoom`(`room_burger_factory`)：汉堡厂的车间房间，`building_burger_factory`用它。`SetProperty()`设`isManufacture`、`manufactureTypes={"manufacture_burger"}`、`isWorkspace`、`workspaceCapacity=10`、`rent=5000`。

## 关键设计

- **内饰**：汉堡车间：几条平行产线(搅拌-成型-烤炉-包装-码垛)，墙边控制柜、洗手台，原料和成品托盘。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
