# product_book.h / product_book.cpp

## 职责

`BookProduct`(`product_book`)：书(2026-12-11)，书店卖的货。

## 关键设计

- 没有原料、没有工坊生产(`batchSize=1`)：`storage_bookstore`按服务类型补货时城里没有供给，全部进口(进口价里含关税)；进口进来的货只会被市民买走，不会出口。
- 价格(分)，零售>进口>出口：8000/4000/2000。
- `categories={book, paper, solid}`(品名/大类/物态)；`serviceType="book"`、`serviceQuality=0.3`。

## 依赖关系

- 依赖：`industry/product_mod.h`。
- 被谁依赖：`basic.cpp`注册；`asset_book`的`productType`；`Core/industry/product.h`消费。
