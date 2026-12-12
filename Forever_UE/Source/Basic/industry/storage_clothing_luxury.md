# storage_clothing_luxury.h / storage_clothing_luxury.cpp

## 职责

`LuxuryClothingStorage`(`storage_clothing_luxury`)：`room_clothing_luxury`的`storageType`，每间高档服装店的高档服装库存(2026-12-12)。

## 关键设计

- 照`storage_stall`：`canTake=false`/`canPut=true`(货只被市民买走)、`productDemand={product_clothes_luxury:1.0}`(每天补到满；城里没有生产，全部进口。2026-12-12从`serviceTypeDemand={clothing:1.0}`改成按产品补：按服务类型补会进口同服务类型里最便宜的那种衣服，高档店就会被塞进廉价服装)。
- `capacity=50`。仓库大只多占开店第一天的一次进货，以后每天只补卖掉的部分。
- `GetName()`全局唯一(static计数器+id+现拼)。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/industry/storage.h`消费；被`LuxuryClothingRoom`按`storageType`引用。
