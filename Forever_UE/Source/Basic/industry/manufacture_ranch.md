# manufacture_ranch.h / manufacture_ranch.cpp

## 职责

`RanchManufacture`(`manufacture_ranch`)：manufacture域的默认实现之一。

## 关键设计

- 只在`SetTargets()`里声明`targets`(产品id -> 每天产几批)：农场`product_wheat` x40批、牧场`product_beef` x40批、食品加工厂`product_burger` x200批(2026-12-11全部翻倍，城里从进口变成出口)；配方(原料、批大小)写在`ProductMod`身上，见`product_*.md`。
- 单个工坊满负荷日产能：小麦400份(40批x10)、牛肉400份(40批x10)、汉堡500份(100批x5，日耗小麦300、牛肉200)。
- 验证`Industry::Tick()`每日三阶段(`WorkAccount` -> `Distribute` -> `StartProduce`)，见`Core/industry/industry.md`。
- `GetName()`全局唯一：static计数器+id+`GetName`里现拼，见`CONVENTIONS.md`；`GetInstanceCounter`/`SetInstanceCounter`供存档保存/恢复该计数器，见`Dependence/common/mod.md`。
- `outputFluctuation=3`(2026-12-15)：每天产能按期望1的指数随机波动，同类工坊当天共用一个系数。

## 依赖关系

- 依赖：`industry/manufacture_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/industry/manufacture.h`消费。
