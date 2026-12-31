# asset_wheat.h / asset_wheat.cpp

## 职责

`WheatAsset`(`asset_wheat`)：小麦，食材。

## 关键设计

- `mobility=Containee`、`weight=0.1`、`size=0.1`；无`usable`/`weapon`/脚本。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_Wheat`，`meshScale=1`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/asset.h`消费。