# room_burger_factory.h / room_burger_factory.cpp

## 职责

`BurgerFactoryRoom`(`room_burger_factory`)(2026-12-08由`room_food_factory`改名：现在只产汉堡，不叫食品厂了)：room域的默认实现之一。

Room域的默认实现。`SetProperty()`里按类型声明房间的功能属性(`isResidence`/`isWorkspace`/`isStorage`/`isManufacture`及对应容量、房租、门规格)，没声明的属性保持`RoomMod`基类默认值。

## 关键设计

- 带`isWorkspace`的房间(商店/仓库/工坊)，Organization按容纳量一半定员。
- 三种工坊房间由`IndustryBuilding`等概率随机选一种；生产类型是`ManufactureMod`的id，Industry按它为房间生成`Manufacture`。
- **内饰**(2026-12-16)：汉堡车间：几条平行产线(搅拌-成型-烤炉-包装-码垛)，墙边控制柜、洗手台，原料和成品托盘。`Layout()`用共用布局库摆，见`room_furnish.md`；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`(`RoomMod`基类)。
