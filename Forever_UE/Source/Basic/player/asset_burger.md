# asset_burger.h / asset_burger.cpp

## 职责

`BurgerAsset`(`asset_burger`)：汉堡，食物。

## 关键设计

- `mobility=Object`(能拿在手上)、`weight=0.2`、`size=0.2`、`usable=1`(用一次`count`-1，到0销毁由UE层在事件处理完后做)。
- `productType="product_burger"`：商店按这个产品的零售价卖(`Core/player/asset.md`)。`Asset`只存这个type字符串，不持有`Product`实例。
- `milestoneNames={"asset_burger"}`，脚本`Resource/Story/asset_burger.script`：使用(`use_asset`)时`satisfy_service`让使用者food大类的需求减1份(饱食度随之上升，到100%为止)；地上时可以"捡起"。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_Burger`，`meshScale=1.5`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(消费依赖`product_burger`)；`Core/player/asset.h`消费。