# product_clothes_cheap.h / product_clothes_cheap.cpp

## 职责

`CheapClothesProduct`(`product_clothes_cheap`)：廉价服装(2026-12-11)，廉价服装店卖的货。

## 关键设计

- 没有原料、没有工坊生产(`batchSize=1`)：`storage_clothing_cheap`按产品补货时城里没有供给，全部进口(进口价里含关税)；进口进来的货只会被市民买走，不会出口。
- 价格(分)，零售>进口>出口：30000/15000/10000。
- `categories={clothes_cheap, textile, solid}`(品名/大类/物态)；`serviceType="clothing"`、`serviceQuality=0.3`。

## 依赖关系

- 依赖：`industry/product_mod.h`。
- 被谁依赖：`basic.cpp`注册；`asset_clothes_cheap`的`productType`；`Core/industry/product.h`消费。
