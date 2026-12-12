# asset_book.h / asset_book.cpp

## 职责

`BookAsset`(`asset_book`)：书(2026-12-11)，玩家在书店找店员选"购物"买到的物品。

## 关键设计

- `productType="product_book"`：商店按这个产品的零售价卖(`Economy::ListShopItems`)。
- 可使用一次(`usable=1`)：背包里"使用"时发`use_asset`给自己的脚本`Resource/Story/asset_book.script`，脚本`satisfy_service`让使用者`book`大类的需求减1份("阅读"随之上升)；用一次`count`-1，到0销毁由UE层做。地上时可以"捡起"(同汉堡)。
- 网格：还没有书的模型，用`/Game/Asset/Common/Mesh/Cube`缩到`meshScale=0.25`占位。
- 参数`--script a,b`同`asset_burger`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(消费依赖`product_book`)；`Core/player/asset.h`消费。
