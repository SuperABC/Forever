# asset_container.h / asset_container.cpp

## 职责

`ContainerAsset`(`asset_container`)：背包容器，带`backpack=true`、`volume=80.0`。

## 关键设计

- `mobility=Object`、`weight=2.0`、`size=5.0`、`volume=80.0`、`backpack=true`。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_Container`，`meshScale=1.5`。
- 容量就是`volume`；往背包里放东西时`Asset::AddContent`体积不够会静默返回false、物品直接丢掉。玩家开局拿到哪些物品由剧情脚本用`grant_asset`决定(见`Source/Forever/Player/ForeverCharacter.cpp`)，改开局物品要先核对总体积。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/asset.h`消费。