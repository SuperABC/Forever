# asset_ammo_sniper.h / asset_ammo_sniper.cpp

## 职责

`SniperAmmoAsset`(`asset_ammo_sniper`)：狙击枪备弹，换弹时消耗的物品。

## 关键设计

- `mobility=Containee`、`weight=0.015`、`size=0.015`；无`usable`/`weapon`/脚本。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoSniper`，`meshScale=1.5`。
- `WeaponMod::ammoType`按id引用它：`weapon_sniper`的`ammoType="asset_ammo_sniper"`(见`weapon_sniper.md`)。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`weapon_sniper`存在依赖它(换弹扣减)；`Core/player/asset.h`消费。