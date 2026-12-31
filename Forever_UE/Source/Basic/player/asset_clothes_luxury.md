# asset_clothes_luxury.h / asset_clothes_luxury.cpp

## 职责

`LuxuryClothesAsset`(`asset_clothes_luxury`)：高档服装，玩家在高档服装店找店员选"购物"买到的物品。

## 关键设计

- `mobility=Object`、`weight=0.5`、`size=0.5`、`usable=1`(用一次`count`-1，到0销毁由UE层做)。
- `productType="product_clothes_luxury"`：商店按这个产品的零售价卖(`Economy::ListShopItems`)。
- `milestoneNames={"asset_clothes_luxury"}`，脚本`Resource/Story/asset_clothes_luxury.script`：使用(`use_asset`)时`satisfy_service`让使用者`clothing`大类的需求减1份("着装"随之上升)；地上时可以"捡起"。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_ClothesLuxury`，`meshScale=1.2`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(消费依赖`product_clothes_luxury`)；`Core/player/asset.h`消费。