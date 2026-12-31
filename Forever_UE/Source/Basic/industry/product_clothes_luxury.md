# product_clothes_luxury.h / product_clothes_luxury.cpp

## 职责

`LuxuryClothesProduct`(`product_clothes_luxury`)：高档服装(2026-12-12)，高档服装店卖的货。

## 关键设计

- 没有原料、没有工坊生产(`batchSize=1`)：`storage_clothing_luxury`按产品补货时城里没有供给，全部进口(进口价里含关税)；进口进来的货只会被市民买走，不会出口。
- 价格(分)，零售>进口>出口：150000/75000/50000(廉价服装的5倍)。
- `categories={clothes_luxury, textile, solid}`(品名/大类/物态)；`serviceType="clothing"`、`serviceQuality=0.6`(廉价服装0.3)：服务按质量分档，预算够的市民(主要是富人)会选它，见`Core/society/economy.md`。

## 依赖关系

- 依赖：`industry/product_mod.h`。
- 被谁依赖：`basic.cpp`注册；`asset_clothes_luxury`的`productType`；`Core/industry/product.h`消费。
