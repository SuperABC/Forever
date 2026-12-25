# manufacture_farm.h / manufacture_farm.cpp

## 职责

`FarmManufacture`(`manufacture_farm`)：农场的工坊类型，只在`SetTargets()`里声明目标。

## 关键设计

- `SetTargets()`：`targets["product_wheat"] = 40`，即每天40批(每批10份)=400份小麦，无原料；`outputFluctuation=3`，每天产能按期望1随机波动(同类工坊当天共用一个系数)。配方(原料、批大小)写在`ProductMod`身上，见`product_wheat.md`。
- 房屋通过`manufactureTypes`引用本id：`room_farm`生产小麦，`room_ranch`生产牛肉(`manufacture_ranch`)，`room_burger_factory`生产汉堡(`manufacture_burger`)。
- `GetName()`全局唯一：static计数器+id+`GetName`里现拼，见`CONVENTIONS.md`；`GetInstanceCounter`/`SetInstanceCounter`供存档保存/恢复该计数器，见`Dependence/common/mod.md`。
- 每日三阶段(`WorkAccount` -> `Distribute` -> `StartProduce`)见`Core/industry/industry.md`。

## 依赖关系

- 依赖：`industry/manufacture_mod.h`。
- 被谁依赖：`basic.cpp`注册；`room_farm`的`manufactureTypes`引用；`Core/industry/manufacture.h`消费。
