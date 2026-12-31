# storage_stall.h / storage_stall.cpp

## 职责

`StallStorage`(`storage_stall`)：`room_stall`的`storageType`，每个路边摊摊位一点food库存(2026-12-09)。

## 关键设计

- 照`storage_restaurant`：`categories={food}`、`canTake=false`/`canPut=true`(货只被市民买走，摊位之间不互搬)、`serviceTypeDemand={food:1.0}`(每天向汉堡厂补到满)。
- `capacity=10`(2026-12-11从5调到10；餐厅2026-12-15调到了100，摊位没跟着改)。
- `GetName()`全局唯一(static计数器+id+现拼)，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/industry/storage.h`消费；被`StallRoom`按`storageType`引用。
