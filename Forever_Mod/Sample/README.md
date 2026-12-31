# 示例(Sample)

示例mod组：一个外部mod从C++、剧情脚本到UE资产的完整例子，mod作者可以照着做；开发时也拿它当试玩剧情用。
剧情是开局给你一套装备(背包、手枪、步枪、相机、手雷等)，然后让你直接操控城里一个随机的有家市民，方便马上上手试各个系统。
另带一栋自己建模的教堂(外部mod自带建筑、组合、房间、楼层模板和UE资产)、一座能坐上去的摩天轮、一辆坦克、一把火箭筒，以及一个迷你UE工程，放这些东西的模型、蓝图等UE资产。

## 自测

根目录的`Test.bat`先编`Cpp/Sample.sln`(Release)，再用ModTest(给mod作者用的mod自测程序，见`Forever_UE/Source/Test/Mod/ModTest.md`)测`Sample.dll`：
引用到的Basic里的mod用`--with`带上`Basic.dll`，每个mod的参数取`Resource/config_sample.json`。报告写到`Saved/ModTest/`，全部通过时退出码是0。
ModTest.exe还没编时它会先编`Forever_UE/Source/Test/Mod/ModTest.sln`。

## 安装

- **dll**：`config.json`的`dll_paths`加上`Sample.dll`所在目录(仓库里是`Forever_Mod/Sample/Cpp/x64/Release`)。
- **资源目录**：`resource_paths`加上：
  - `Forever_Mod/Sample/Resource`：测试剧情脚本，以及教堂的楼层模板(`.layout`)。
  - `Forever_Mod/Sample/UE/Sample`：迷你UE工程，里面的插件提供测试用的UE资产(按`Actor`/`Mesh`/`Material`/`Texture`/`Sound`/`Effects`/`UI`放在插件的`Content`下)。编辑器里直接用插件目录；打包版的游戏要用它`pak.bat`打出来的pak。
    这个工程没有C++源码、不用编译：里面放的是主工程编好的`Forever`模块(`Scripts/update_forever_binaries.ps1`从主工程拷，`pak.bat`每次自动跑)，所以能打开、cook父类在主程序里的蓝图(载具、特效)。要用主程序的编辑器工具生成的资产(坦克的蓝图和特效)是在主工程的编辑器里生成、直接存进这个工程的插件目录的。做法见`Forever_Mod/README.md`"用mod提供载具(含蓝图)"。
- **剧情**：
  - `story_scripts`里写`Forever_Mod/Sample/Resource/sample.script`。
  - `main_story`写`script_sample`。
- **示例配置**：`Resource/config_sample.json`是一份完整配置，可以在菜单里用"读取配置"直接加载。
  里面写的是开发机上的绝对路径，放到别的目录要改；相对路径按`config.json`自己所在的目录解析。

## 通用参数

`config.json`里每个mod写成`"mod_id 参数..."`，比如`"script_sample --seed 42"`。这组mod没有专有参数，只有游戏对所有mod都支持的通用参数：

| 参数 | 类型 | 作用 |
|---|---|---|
| `--seed N` | 非负整数 | 给这个mod的随机数定一个种子，同样的种子每次生成的结果一样。不写时由游戏统一安排。 |

## `script_sample` 测试主线

- **写在**：`script_mods`，并把`main_story`设成它。
- **作用**：开局时把剧情脚本里标记为`control`的那一步换成"操控一个随机的有家市民"。不当主线时不起作用。
- **参数**：无专有参数。可用`--seed`。
- **剧情脚本的要求**：
  - 在`game_start`触发的那一步里写一个占位`{ "type": "place_holder", "label": "control" }`，它会被替换成操控随机市民(见`sample.script`)。
  - 没有这个占位就什么都不换，脚本原样运行。
  - 要先给装备再操控时，把发装备的步骤写在占位前面。

## `building_church` 教堂(还有`component_church`、`room_church_hall`、`room_church_office`)

- **写在**：`building_mods`写`building_church`，`component_mods`写`component_church`，`room_mods`写`room_church_hall`和`room_church_office`(教堂依赖后三个，缺了会报依赖错误)。
- **作用**：低密度商业区里偶尔出现的一栋教堂(权重0.15)，外观是一整个自己建的带钟楼的砖砌会堂模型(占地24x15米，一层)，地块够大就按真实尺寸放，不够大水平方向等比缩小。楼里分礼拜堂和办公室两间房，陈设都在模型里，房间只用来划分范围和让人走进走出，不提供住处和工作岗位。
- **参数**：无专有参数。可用`--seed`。
- **使用前提**：
  - 要有低密度商业区(自动放置只在这种分区里，和那里的其它建筑一起按权重竞争，出现得不多)。
  - `resource_paths`里要有`Forever_Mod/Sample/Resource`(楼层模板)和迷你UE工程(模型)；没有模型时楼只剩房间和导航，看不到外观。
- **用到的资源**：`Resource/church_hall_fg.layout`(楼层模板，只有一层)，迷你UE工程插件里的`Mesh`/`Material`/`Texture`目录(`SM_Landmark_Hall`模型、材质、贴图)。
- **署名**：模型是自己建的(`Forever_UE/Tools/Internal/Props/fam_landmark.py`)，没有第三方资产。

## `building_ferris` 摩天轮

- **写在**：`building_mods`写`building_ferris`，不依赖别的mod。
- **作用**：全城唯一的一座摩天轮，放在第一块够大的高密度商业地块上：轮心高33.5米、直径60米，18个轿厢，7分半转一圈。从石板铺地走上站台，趁最低处的轿厢经过时走进去(门洞没有门扇)，就被带着转一圈，回到站台时走出来。不收费，市民不会去坐。
- **参数**：无专有参数。可用`--seed`。
- **使用前提**：
  - 要有高密度商业区，而且有一块地贴着路的一侧沿路和进深都至少40米(只要求底座在地块里，转轮约62米宽，可以伸出地块)。它在按权重随机盖楼之前先占位：要么把那条边占满，要么切完剩下的地最窄也有40米。没有这样的地块就没有摩天轮。
  - `resource_paths`里要有迷你UE工程(模型、蓝图)；没有时只有铺地，看不到摩天轮。
- **用到的资源**：迷你UE工程插件里的`Actor/BP_FerrisWheel`蓝图和`Mesh`的`SM_Ferris_*`(支架和站台、转轮、红黄蓝三种轿厢)及它们的材质。没有`Resource/`下的文件。
- **怎么重新生成**：都要关着编辑器。主工程`Forever_UE/Tools/Internal/Props`里`make_props.py <导出目录> --family fam_ferris`，再在主工程无界面跑`import_props.py`(环境变量`PROPS_DIR=<导出目录>`、`PROPS_PROJECT=sample`、`PROPS_PART=textures,materials,meshes`)，然后跑`UE/Sample/Scripts/make_ferris_blueprint.py`(命令见脚本开头)，最后跑迷你工程的`pak.bat`。转一圈的时间、显示距离在蓝图脚本顶部；设计和已知限制见`Cpp/Sample/building_ferris.md`。
- **署名**：模型是自己建的，没有第三方资产。

## `vehicle_tank` 坦克

- **写在**：`vehicle_mods`。
- **作用**：一辆可以开的中型坦克(自己建模)，种类是`tank`：现在没有车位收这种车，开局不会刷出来，要用脚本或测试代码生成。
- **怎么开**：靠近选"上车"。W/S 前进/倒车，A/D 转向(停着的时候是原地转，走着的时候是拐弯)，空格刹车，Q 下车。
  上车后右上角显示车速。能浮在水面上，开进深水里也能开(水上最快约 11 公里/小时，转得比陆地慢)。陡坡爬不快，超过约 30 度爬不上去。起步和刹车都比较慢(0 到最高速约 4 秒，全速松开约 2 秒停住)。
  转动镜头，炮塔会慢慢跟过去；按住鼠标右键瞄准(镜头移到炮塔顶上，车体不挡视线，屏幕中心出现准星)；按住 C 自由环视(炮塔停在原处不跟镜头，松开后转回来)；鼠标左键开炮(每 1.5 秒一发)，开炮有后坐力，炮弹落点爆炸并伤到附近的市民。行驶时排气管冒烟。
- **参数**：无专有参数。可用`--seed`。
- **使用前提**：
  - `resource_paths`里要有`Forever_Mod/Sample/Resource`(开炮脚本`vehicle_tank.script`)和迷你UE工程(模型、蓝图、特效)。没有蓝图时这种车生成不出来，日志里有加载失败的警告。
  - 种类是`tank`，目前没有车位收它，得自己用脚本或代码生成一辆来开。
- **用到的资源**：`Resource/vehicle_tank.script`；迷你UE工程插件按资源类型分目录：`Actor`是`BP_TankElement`、`BP_TankWheel`、`BP_TankShell`三个蓝图，`Mesh`/`Material`/`Texture`是自己建的坦克模型和灯罩网格，`UI`是车速 HUD 和准星，`Effects`是排气烟和爆炸，`Sound`是开炮声、爆炸声和爆炸声的距离衰减设置(爆炸声离得远会变小，400 米外基本听不见)。
- **怎么改**：速度、转向力度、炮塔转速、开炮间隔等数值在`UE/Sample/Scripts/make_tank_blueprints.py`顶部，改完在**主工程**的编辑器里重跑这个脚本(命令见脚本开头)，再跑`pak.bat`；设计和已知限制见`Cpp/Sample/vehicle_tank.md`，模型怎么来的见`UE/Sample/Scripts/TANK.md`。
- **署名**：模型是自己建的，没有第三方资产。

## `weapon_rpg` 火箭筒(还有`asset_rpg`、`asset_ammo_rpg`)

- **写在**：`weapon_mods`写`weapon_rpg`，`asset_mods`写`asset_rpg`(肩上激活时装备火箭筒)和`asset_ammo_rpg`(火箭弹)。
- **作用**：2026-12-11 从Basic整套搬来，验证外部武器mod能跑通：武器、两个资产、开火脚本、火箭弹蓝图、HUD、模型和声音都在这个mod里。
- **怎么用**：`sample.script`开局把火箭筒和10发火箭弹放进背包，拖到肩膀上按1/2切换；按住右键瞄准(屏幕中心出现V形标记和测距刻度，右上角显示"弹夹 / 备弹")，左键发射；火箭弹出膛后加速，拖着尾烟，飞远了会下坠(三条刻度从上到下约对应30、185、400米，把刻度对准目标)，撞到东西爆炸并伤到附近的人；R换弹，换弹时屏幕中下方有进度条。
- **参数**：无专有参数。可用`--seed`。
- **使用前提**：`resource_paths`里要有`Forever_Mod/Sample/Resource`(开火脚本`weapon_rpg.script`)和迷你UE工程(模型、火箭弹蓝图、HUD、声音)；爆炸特效借用坦克的`BP_ShellExplosion`。
- **用到的资源**：`Resource/weapon_rpg.script`；迷你UE工程插件按资源类型分目录：`Mesh`有`SM_Weapon_Rpg`发射器和`SM_Weapon_RpgRocket`火箭弹，`Actor/BP_Weapon_RpgRocket`是火箭弹蓝图，`Effects`是尾烟和尾焰，`Sound`是发射、飞行、爆炸声，`UI/WBP_RpgHud`是 HUD，`Texture/T_RpgReticle`是准星贴图。
- **怎么改**：火箭弹的速度、加速度、下坠、伤害在`UE/Sample/Scripts/make_rpg_blueprints.py`顶部，HUD在`make_rpg_hud.py`，改完在**主工程**的编辑器里重跑(命令见脚本开头)，再跑`pak.bat`；模型由主工程`Tools/Internal/Props`的`fam_weapon.py`建模、`import_props.py`导入；设计见`Cpp/Sample/weapon_rpg.md`。
- **署名**：模型是自己建的，没有第三方资产。

## `scheduler_sample` 自制人物模型的日程

让一部分市民用本mod自带的人物模型(动漫风格的一男一女)，其余的还是主程序的小白人加头像。用来演示日程mod怎么指定市民外观，也用来验证mod可以带自己的骨骼网格和骨架。

- **效果**：分到这个日程的市民，男的用`/Sample/Mesh/SKM_Human_Male`，女的用`/Sample/Mesh/SKM_Human_Female`，没有头像方块。
- **权重**是1，和`scheduler_basic`一样，两个都启用时市民各占约一半。
- **行为**：只有所有市民共用的基础反应(受伤逃跑、开局分车等)，没有测试用的对话选项，死后不会复活。
- **其它属性**不指定：性别、生日由游戏定，身高体重按性别的标准值随机。
- 没有参数(除了通用的`--seed`)。在配置的`scheduler_mods`里加上`"scheduler_sample"`启用。
- 模型是用`Forever_UE/Tools/Internal/Human`生成的。自己的mod想换模型：骨骼网格的骨骼名和父子关系必须和主程序的人物骨架完全一致，否则游戏打警告并退回小白人。

## `green_mountain` 山区绿化

`green_mountain` 是 Sample 的山区绿化区 mod。`config_small.json`（以及 `config_sample.json`）启用了它；它只处理路网文件里 `id` 显式写成 `green_mountain` 的多边形，随机权重为 0，不会自己跑到普通绿化区。

- 不铺地面、不生成活动圆；所有树都离多边形边至少 5m，避免树冠伸进相邻地块。现在**只放树**，全部走 `AddTreeSingle` 的植被管线，直接按地形 `SampleHeight` 落在坡面上；只按坡度加权，不再随海拔衰减。石头、灌木、倒木、树桩、中橡树和小高山松已全部去掉，不再摆放；保留的树保持原有种类配比，整体密度为原来的4倍，不把空出的名额补到别的树上。
- 当前实际使用的资产：Sample 的 `SM_Tree_MountainOak_L`（宽伞冠的山区橡树大）、`SM_Tree_MountainPine_L`（高山松大），以及主程序已有的 `SM_Tree_Pine_L/S`、`SM_Tree_Sophora_L/S`、`SM_Tree_Plane_L/S`（直接共用 `/Game/Asset/Vegetation/Mesh` 的资产）。仍在插件里但当前不再摆放的资产：`SM_Tree_MountainOak_M`、`SM_Tree_MountainPine_S`、`SM_Shrub_MountainHeath`、`SM_Deadwood_MountainLog_A`、`SM_Deadwood_MountainStump_A`、`SM_Rock_MountainBoulder_A/B/C`、`SM_Rock_MountainOutcrop_A`。自制资产的几何由 `Forever_UE/Tools/Internal/Props/fam_mountain.py` 用 bpy 生成，材质在 `mats_mountain.py`。
- 重新生成/导入：`make_props.py <临时目录> --family fam_mountain --preview <预览目录>` → 主工程编辑器跑 `import_props.py`（`PROPS_PROJECT=sample`、`PROPS_DIR=<临时目录>`、`PROPS_PART=materials,meshes`、`PROPS_ONLY=SM_Tree_Mountain,SM_Shrub_Mountain,SM_Rock_Mountain,SM_Deadwood_Mountain`）→ 重编 Sample（或直接用 `Sample/UE/Sample/pak.bat` 打包）。

## 第三方资产的来源和许可

这个 mod 没有第三方资产，模型都是自己建的，说明见`UE/Sample/Plugins/Sample/Content/SOURCE.md`；以后加第三方资产时在那里补一行。

## 资源文件(`Resource/`)

- `church_hall_fg.layout`：教堂的楼层模板(只有一层)，房间和行人导航按模型实测画的，模型或缩放规则改了要一起改。
- `vehicle_tank.script`：坦克的开炮脚本(坦克蓝图发"fire"事件，这里放音效并生成炮弹)。
- `weapon_rpg.script`：火箭筒的开火脚本(记开火者、放发射声、生成火箭弹；命中后的结算在火箭弹蓝图里)。
- `sample.script`：测试剧情。开局设好时间流速、发装备，最后一项是`control`占位。
- `config_sample.json`：完整的测试配置，`main_story`是`script_sample`，剧情只挂`sample.script`。
- 下面几份是针对单个系统的小配置，同样可以用"读取配置"加载：

  | 文件 | 测什么 | 用到的主要mod | 主线 |
  |---|---|---|---|
  | `config_test_building.json` | 建筑 | 只开`building_residence_high`，路网`roadnet_jing --length 0` | `script_sample` |
  | `config_test_green.json` | 绿化区 | `green_park`，路网用`roadnet_file`读`Forever_UE/Resource/Mod/Basic/test.roadnet`(这个文件目前已不在仓库里，要自己准备一份带绿化区的路网文件) | `script_sample` |
  | `config_test_roadnet.json` | 路网 | `roadnet_checkboard`，没有建筑 | `script_empty`，不挂剧情 |
  | `config_test_terrain.json` | 地形 | 海/山/河地形，路网`roadnet_empty`，没有建筑 | `script_empty`，不挂剧情 |
