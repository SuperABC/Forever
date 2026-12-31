# asset_shotgun.h / asset_shotgun.cpp

## 职责

`ShotgunWeaponAsset`(`asset_shotgun`)：霰弹枪的物品形态，挂到肩膀上激活后装备`weapon_shotgun`。

## 关键设计

- `mobility=Object`、`weight=3.5`、`size=9.0`、`weapon=true`(只能挂左肩/右肩，左右手拒绝武器)、`weaponType="weapon_shotgun"`。
- `milestoneNames={"asset_test"}`：`Resource/Story/asset_test.script`的测试脚本(捡起/测试获得/测试扣除/测试丢弃/测试扣除过量选项，`get_asset`/`lose_asset`里程碑`debug_print`)。
- 网格用自己的武器模型 `/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Shotgun`，`meshScale=1`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`weapon_shotgun`)；`Core/player/asset.h`消费。