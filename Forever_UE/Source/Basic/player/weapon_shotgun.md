# weapon_shotgun.h / weapon_shotgun.cpp

## 职责

`ShotgunWeapon`(`weapon_shotgun`)：霰弹枪，weapon域的默认实现之一。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。Basic四把枪在各自`SetProperty()`里的数值：

| 武器 | 射速(秒/发) | 全自动 | 射程(cm) | 随机散射半角(度) | 弹匣 | 换弹(秒) |
|---|---|---|---|---|---|---|
| 手枪 | 0.2 | 否 | 5000 | 0 | 8 | 2 |
| 步枪 | 0.1 | 是 | 10000 | 0 | 30 | 1.5 |
| 霰弹枪 | 0.9 | 否 | 2500 | 2.5 | 6 | 2.5 |
| 狙击枪 | 1.5 | 否 | 30000 | 0 | 5 | 3 |

- **一次开火射出`pelletCount=8`颗弹丸**：每颗独立散射、各发一次`weapon_fire`事件、独立结算伤害。伤害在`Resource/Story/weapon_shotgun.script`里，是**单颗弹丸**的`single_damage`：`15 × (1 - 距离/2500)`线性衰减(8颗全中约120)；命中点各有`spawn_effect`。没有飞行弹道。
- **后坐力**：俯仰3~4.5、左右±1.5。
- **模型**是自制静态网格`/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Shotgun`(`assetPath`，`Tools/Internal/Props/fam_weapon.py`建模、`import_props.py`导入)，真实尺寸所以`modelScale=1`；网格上有`sight`/`muzzle`/`grip`三个插槽。`attachOffset*`/`backOffset*`/`muzzleOffset*`是微调值。
- **`ammoType`**=`asset_ammo_shotgun`，换弹时从背包按这个type扣减。
- **HUD**：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_ShotgunHud`(`Tools/Internal/make_weapon_huds.py`生成)，瞄准时显示圆环(散布范围)。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。
