# asset_camera.h / asset_camera.cpp

## 职责

`CameraWeaponAsset`(`asset_camera`)：相机的物品形态，挂到肩膀上激活后装备`weapon_camera`。

## 关键设计

- `mobility=Object`、`weight=0.8`、`size=3.0`、`weapon=true`(只能挂左肩/右肩，左右手拒绝武器)、`weaponType="weapon_camera"`；没有`milestoneNames`/脚本。
- 网格用相机自己的模型 `/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Camera`，`meshScale=1`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`weapon_camera`)；`Core/player/asset.h`消费。