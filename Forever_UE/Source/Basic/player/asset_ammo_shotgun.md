# asset_ammo_shotgun.h / asset_ammo_shotgun.cpp

## 职责

`ShotgunAmmoAsset`(`asset_ammo_shotgun`)：霰弹枪备弹，换弹时消耗的物品。

## 关键设计

- `mobility=Containee`、`weight=0.02`、`size=0.02`；无`usable`/`weapon`/脚本。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoShotgun`，`meshScale=2`。
- `WeaponMod::ammoType`按id引用它：`weapon_shotgun`的`ammoType="asset_ammo_shotgun"`(见`weapon_shotgun.md`)。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`weapon_shotgun`存在依赖它(换弹扣减)；`Core/player/asset.h`消费。