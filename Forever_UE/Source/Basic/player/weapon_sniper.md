# weapon_sniper.h / weapon_sniper.cpp

## 职责

`SniperWeapon`(`weapon_sniper`)：狙击枪，weapon域的默认实现之一。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。Basic四把枪在各自`SetProperty()`里的数值：

| 武器 | 射速(秒/发) | 全自动 | 射程(cm) | 随机散射半角(度) | 弹匣 | 换弹(秒) |
|---|---|---|---|---|---|---|
| 手枪 | 0.2 | 否 | 5000 | 0 | 8 | 2 |
| 步枪 | 0.1 | 是 | 10000 | 0 | 30 | 1.5 |
| 霰弹枪 | 0.9 | 否 | 2500 | 2.5 | 6 | 2.5 |
| 狙击枪 | 1.5 | 否 | 30000 | 0 | 5 | 3 |

- 伤害不在mod里：开火(命中)后由`Resource/Story/weapon_sniper.script`的`weapon_fire`事件触发，命中点`spawn_effect`枪击特效，打中活着市民时`single_damage`，伤害=`150 × (1 - 距离/30000)`线性衰减。没有飞行弹道。
- **后坐力**：俯仰4~6、左右±0.8。
- **模型**是自制静态网格`/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Sniper`(`assetPath`，`Tools/Internal/Props/fam_weapon.py`建模、`import_props.py`导入)，真实尺寸所以`modelScale=1`；网格上有`sight`/`muzzle`/`grip`三个插槽。`attachOffset*`/`backOffset*`/`muzzleOffset*`是微调值。
- **`ammoType`**=`asset_ammo_sniper`，换弹时从背包按这个type扣减。
- **HUD**：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_SniperHud`(`Tools/Internal/make_weapon_huds.py`生成)，瞄准时显示全屏瞄准镜(镜外全黑，镜内细十字+密位点)；`aimFov=20`，瞄准时视野放大约4.5倍、转视角同比变慢。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。
