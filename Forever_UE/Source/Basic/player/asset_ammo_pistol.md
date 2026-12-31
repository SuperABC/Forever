# asset_ammo_pistol.h / asset_ammo_pistol.cpp

## 职责

`PistolAmmoAsset`(`asset_ammo_pistol`)：手枪备弹，换弹时消耗的物品。

## 关键设计

- `mobility=Containee`、`weight=0.01`、`size=0.01`；无`usable`/`weapon`/脚本。
- 网格 `/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoPistol`，`meshScale=2`。
- `WeaponMod::ammoType`按id引用它：`weapon_pistol`的`ammoType="asset_ammo_pistol"`(见`weapon_pistol.md`)。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`weapon_pistol`存在依赖它(换弹扣减)；`Core/player/asset.h`消费。