# weapon_pistol.h / weapon_pistol.cpp

## 职责

`PistolWeapon`(`weapon_pistol`)：手枪，weapon域的默认实现之一。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。Basic四把枪在各自`SetProperty()`里的数值：

| 武器 | 射速(秒/发) | 全自动 | 射程(cm) | 随机散射半角(度) | 弹匣 | 换弹(秒) |
|---|---|---|---|---|---|---|
| 手枪 | 0.2 | 否 | 5000 | 0 | 8 | 2 |
| 步枪 | 0.1 | 是 | 10000 | 0 | 30 | 1.5 |
| 霰弹枪 | 0.9 | 否 | 2500 | 2.5 | 6 | 2.5 |
| 狙击枪 | 1.5 | 否 | 30000 | 0 | 5 | 3 |

- 伤害不在mod里：开火(命中)后由`Resource/Story/weapon_pistol.script`的`weapon_fire`事件触发，命中点`spawn_effect`枪击特效，打中活着市民时`single_damage`，伤害=`20 × (1 - 距离/5000)`线性衰减。没有飞行弹道。
- **后坐力**：俯仰1.2~2、左右±1.2。
- **模型**是自制静态网格`/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Pistol`(`assetPath`，`Tools/Internal/Props/fam_weapon.py`建模、`import_props.py`导入)，真实尺寸所以`modelScale=1`；网格上有`sight`/`muzzle`/`grip`三个插槽。`attachOffset*`/`backOffset*`/`muzzleOffset*`是微调值。
- **`ammoType`**=`asset_ammo_pistol`，换弹时从背包按这个type扣减。
- **HUD**：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_PistolHud`(`Tools/Internal/make_weapon_huds.py`生成)，瞄准时显示小十字+中心点。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。
