# storage_bookstore.h / storage_bookstore.cpp

## 职责

`BookstoreStorage`(`storage_bookstore`)：`room_bookstore`的`storageType`，每间书店的书库存(2026-12-11)。

## 关键设计

- 照`storage_stall`：`canTake=false`/`canPut=true`(货只被市民买走)、`serviceTypeDemand={book:1.0}`(每天补到满；城里没有生产，全部进口)。
- `capacity=200`。仓库大只多占开店第一天的一次进货，以后每天只补卖掉的部分。
- `GetName()`全局唯一(static计数器+id+现拼)。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/industry/storage.h`消费；被`BookstoreRoom`按`storageType`引用。
