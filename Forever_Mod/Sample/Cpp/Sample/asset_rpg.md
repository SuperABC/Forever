# asset_rpg.h / asset_rpg.cpp

## 职责

`RpgWeaponAsset`(`asset_rpg`)：火箭筒的背包资产。`weapon=true`、`weaponType="weapon_rpg"`，在肩膀上激活时装备`weapon_rpg`(桥接机制见`Core/player/player.h`的`ActivateShoulderWeapon`)。

## 关键设计

- `mobility=Object`、重量7、体积12(比狙击枪更重更大)；`milestoneNames={"asset_test"}`(同其它武器资产)。
- 掉在地上显示自己建的`/Sample/Model/Mesh/SM_Weapon_Rpg`(`assetPath`，`meshScale=1`)，和`weapon_rpg`手上用的是同一个网格。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`mod_sample.cpp`注册(依赖表里武器资产->武器，2026-12-11从Basic搬来)；Sample的`sample.script`开局放进背包。
