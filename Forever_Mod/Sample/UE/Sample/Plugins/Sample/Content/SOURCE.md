# Sample mod 的资产来源

这个插件目录(`Forever_Mod/Sample/UE/Sample/Plugins/Sample/Content`，游戏里是 `/Sample/...`)里**没有第三方资产**(2026-12-18 起)。原来下载的 Mohar 楼、T-34-85 坦克、RPG7 火箭筒都换成了自己建的模型：

| 文件夹 | 内容 | 怎么来的 |
|---|---|---|
| `Model/Mesh` | `SM_Landmark_Hall`(教堂)、`SKM_Tank_Medium` 及骨架和物理资产、`SM_Tank_Medium_Lamps`、`SM_Weapon_Rpg`、`SM_Weapon_RpgRocket` | 主工程 `Forever_UE/Tools/Internal/Props` 的 `fam_landmark.py`、`fam_tank.py`、`fam_weapon.py` 用脚本建模，`import_props.py`/`import_rigs.py`(环境变量 `PROPS_PROJECT=sample`)导入 |
| `Model/Material`、`Model/Texture` | 上面这些模型的主材质、材质实例和贴图 | 同上；主材质和贴图是脚本生成的，插件里自带一份，不引用主程序的资产 |
| `T-34-85/Actor`、`Effects`、`Sound`、`UI` | 坦克的蓝图、特效、音效、界面(文件夹名是早先沿用下来的) | 迷你工程 `Scripts/make_tank_blueprints.py`、`make_tank_sounds.py` 生成 |
| `RPG7/Actor`、`Effects`、`Sound`、`UI` | 火箭弹蓝图、尾焰特效、音效、界面(文件夹名同上) | 迷你工程 `Scripts/make_rpg_blueprints.py`、`make_rpg_hud.py` 生成 |

以后往这个目录加第三方资产时，在这里补上商品、作者、许可和改动说明。

本文件不是 UE 资产，不会被 cook 进 pak。
