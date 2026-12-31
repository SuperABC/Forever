# storage_shop.h / storage_shop.cpp

## 职责

`ShopStorage`(`storage_shop`)：storage域的默认实现之一。

## 关键设计

- `SetProperty()`里填`categories`和`capacity`；`categories`分别对应`product_*.md`里三个产品的`categories`，任一交集即可入库。
- `capacity`是共享容量池，不是每种产品各自的配额，见`Dependence/industry/storage_mod.md`。
- `ShopStorage`(`storage_shop`)是`room_warehouse`的`storageType`：`canTake=false`/`canPut=true`(只能放不能取，物流不能搬出去，货只被市民买走)，`serviceTypeDemand={food:1.0}`——市民买走汉堡后空出的容量就是向上游补货的需求。单个仓库房间容量1000(2026-12-11从30调大：只有超市有仓库房间，一座城往往只有几间，30份远不够最低档的日需求；商场里的商店没有仓库)。见`Core/industry/industry.md`。
- `GetName()`全局唯一(static计数器+id+现拼)，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/industry/storage.h`消费；`ShopStorage`被`WarehouseRoom`按`storageType`引用(见`map/room_*.md`)。
