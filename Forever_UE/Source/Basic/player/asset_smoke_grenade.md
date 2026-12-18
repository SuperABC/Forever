# asset_smoke_grenade.h / asset_smoke_grenade.cpp

## 职责

`SmokeGrenadeAsset`(`asset_smoke_grenade`)：asset域的默认实现之一。

物品/背包系统的默认资产，共14个`AssetMod`：

## 关键设计

- 武器资产的`weaponType`指向`WeaponMod` id(`weapon_pistol`等，见`weapon_*.md`)：在肩膀上激活时装备对应武器(激活只走肩膀；`weapon=true`的资产左右手拒绝)，桥接机制见`Core/player/player.h`的`ActivateShoulderWeapon`。武器资产的`milestoneNames={"asset_test"}`，对应`Resource/Story/asset_test.script`的测试脚本(捡起/测试获得/测试扣除/测试丢弃/测试扣除过量选项，`get_asset`/`lose_asset`里程碑`debug_print`)。
- 备弹资产重量/体积很小(0.01~0.02)；武器资产重量3~4.5、体积8~10；`WeaponMod::ammoType`引用备弹资产id。
- 投掷物是`Object`机动性：能拿在手上、放进容器，不能挂肩膀。烟雾弹网格是自己建的`/Game/Asset/Weapon/Mesh/SM_Weapon_SmokeGrenade`(真实尺寸，`meshScale=1`)；`milestoneNames={"asset_smoke_grenade"}`(`Resource/Story/asset_smoke_grenade.script`)：扔出去2秒后用`spawn_effect`生成烟雾特效`/Game/Asset/Effects/Weapon/BP_SmokeGrenadeSmoke`(`Tools/Internal/make_smoke_effect.py`生成：喷18秒、约26秒散尽)，20秒后弹体销毁。烟只是视觉效果，不挡子弹也不影响市民的视线。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。
- `GetDisplay()`返回"烟雾弹"(投掷列表显示，2026-11-29)。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册(依赖表里武器资产->武器->备弹资产)；`Core/player/asset.h`消费。
