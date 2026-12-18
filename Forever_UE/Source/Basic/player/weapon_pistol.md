# weapon_pistol.h / weapon_pistol.cpp

## 职责

`PistolWeapon`(`weapon_pistol`)：weapon域的默认实现之一。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。四把枪的数值差异：

| 武器 | 伤害 | 射速(秒/发) | 全自动 | 射程(cm) | 散射(度) | 弹匣 | 换弹(秒) |
|---|---|---|---|---|---|---|---|
| 手枪 | 20 | 0.2 | 否 | 5000 | 0 | 8 | 2 |
| 步枪 | 40 | 0.1 | 是 | 10000 | 0 | 30 | 1.5 |
| 霰弹枪 | 90 | 0.9 | 否 | 2500 | 2.5 | 6 | 2.5 |
| 狙击枪 | 150 | 1.5 | 否 | 30000 | 0 | 5 | 3 |

- **霰弹枪**一次开火只有一条射线：`WeaponMod`还没有"一次射出多颗弹丸"的字段，用单发高伤害+小散射近似。

- **后坐力**逐枪调：手枪轻(俯仰1.2~2、左右+-1.2)，步枪连发时准心明显上爬(0.8~1.5、+-0.8)，霰弹枪单发大(3~4.5、+-1.5)，狙击枪单发很大、左右漂得少(4~6、+-0.8)，仿PUBG手感，具体数值留给PIE里试。

- **模型**是自己建的静态网格`/Game/Asset/Weapon/Mesh/SM_Weapon_Pistol`(`firstPersonMeshPath`，`fam_weapon.py`建模、`import_props.py`导入)，真实尺寸所以`modelScale=1`；网格上有`sight`/`muzzle`/`grip`三个插槽，带细致瞄具。`attachOffset*`/`backOffset*`/`muzzleOffset*`是在Core基础位置上的微调，按新模型算的，还没在游戏里调过。
- **瞄具插槽**：网格上有`sight`插槽(照门后25厘米，眼睛该在的位置，+X沿瞄准线)，2026-12-18 试过把瞄准时的相机放上去、用户测好位置后改回腰射+UI准星；插槽一直留在网格里(`fam_weapon.py`)，以后要做光学瞄准直接用。

- **`ammoType`**对应`Basic/player`里的备弹资产(`asset_ammo_pistol`/`rifle`/`shotgun`/`sniper`)，换弹时从背包按这个type扣减。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

- **HUD**(2026-12-11)：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_PistolHud`(`Tools/Internal/make_weapon_huds.py`生成)，瞄准时显示小十字+中心点；右上角弹药(弹夹 / 备弹)、换弹进度条是各HUD共有的。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。

## 补充说明
- 开火后的表现和伤害在`Resource/Story/weapon_pistol.script`(`milestoneNames={"weapon_pistol"}`)：`weapon_fire`事件→命中点`spawn_effect`枪击特效+打中市民`single_damage`(线性衰减，数值和以前的`damage`/`maxRange`一致)。没有飞行弹道(2026-11-17取消)。
