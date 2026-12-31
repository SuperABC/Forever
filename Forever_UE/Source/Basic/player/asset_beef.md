# asset_beef.h / asset_beef.cpp

## 职责

`BeefAsset`(`asset_beef`)：牛肉，食材。

## 关键设计

- `mobility=Containee`、`weight=0.1`、`size=0.1`；无`usable`/`weapon`/脚本。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_Beef`，`meshScale=1.5`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/asset.h`消费。