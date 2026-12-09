# 测试(Test)

开发用的测试剧情：开局给你一套装备(背包、手枪、步枪、相机、手雷等)，然后让你直接操控城里一个随机的有家市民，方便马上上手测试各个系统。
另带一栋用成品模型做的独栋小楼Mohar(测外部mod自带建筑、楼层模板和UE资产)，以及一个迷你UE工程，放测试用的模型、载具蓝图等UE资产。

## 安装

- **dll**：`config.json`的`dll_paths`加上`Test.dll`所在目录(仓库里是`Forever_Mod/Test/Cpp/x64/Release`)。
- **资源目录**：`resource_paths`加上：
  - `Forever_Mod/Test/Resource`：测试剧情脚本，以及Mohar小楼的楼层模板(`.layout`)。
  - `Forever_Mod/Test/UE/Test`：迷你UE工程，里面的插件提供测试用的UE资产(Mohar小楼的模型和材质也在这里)。编辑器里直接用插件目录；打包版的游戏要用它`pak.bat`打出来的pak。
- **剧情**：
  - `story_scripts`里写`Forever_Mod/Test/Resource/test.script`。
  - `main_story`写`script_test`。
- **示例配置**：`Resource/config_test.json`是一份完整配置，可以在菜单里用"读取配置"直接加载。
  里面写的是开发机上的绝对路径，放到别的目录要改；相对路径按`config.json`自己所在的目录解析。

## 通用参数

`config.json`里每个mod写成`"mod_id 参数..."`，比如`"script_test --seed 42"`。这组mod没有专有参数，只有游戏对所有mod都支持的通用参数：

| 参数 | 类型 | 作用 |
|---|---|---|
| `--seed N` | 非负整数 | 给这个mod的随机数定一个种子，同样的种子每次生成的结果一样。不写时由游戏统一安排。 |

## `script_test` 测试主线

- **写在**：`script_mods`，并把`main_story`设成它。
- **作用**：开局时把剧情脚本里标记为`control`的那一步换成"操控一个随机的有家市民"。不当主线时不起作用。
- **参数**：无专有参数。可用`--seed`。
- **剧情脚本的要求**：
  - 在`game_start`触发的那一步里写一个占位`{ "type": "place_holder", "label": "control" }`，它会被替换成操控随机市民(见`test.script`)。
  - 没有这个占位就什么都不换，脚本原样运行。
  - 要先给装备再操控时，把发装备的步骤写在占位前面。

## `building_mohar` Mohar小楼

- **写在**：`building_mods`。
- **作用**：低密度住宅区里偶尔出现的一栋独栋小楼，外观是一整个成品模型(带台基、室外楼梯和屋顶露台)，地块大小不同时模型会等比缩放放进地块。楼里的房间都是空房，只用来划分范围和让人走进走出，不提供住处。
- **参数**：无专有参数。可用`--seed`。
- **使用前提**：
  - 要有低密度住宅区(自动放置只在这种分区里，和别墅一起按权重竞争，出现得不多)。
  - `resource_paths`里要有`Forever_Mod/Test/Resource`(楼层模板)和迷你UE工程(模型)；没有模型时楼只剩房间和导航，看不到外观。
- **用到的资源**：`Resource/3rdparty_mohar_fg1/fu2/fu3/fu4.layout`(各层的楼层模板)，迷你UE工程插件里的`Mohar`文件夹(模型、材质、贴图)。
- **署名**："Mohar" by Francesco Coldesina，CC BY 4.0(https://www.fab.com/listings/caa6e576-14b7-4717-9fa6-6b482ee5828c)。

## 资源文件(`Resource/`)

- `3rdparty_mohar_fg1/fu2/fu3/fu4.layout`：Mohar小楼各层的楼层模板，房间和行人导航按模型实测画的，模型或缩放规则改了要一起改。
- `test.script`：测试剧情。开局设好时间流速、发装备，最后一项是`control`占位。
- `config_test.json`：完整的测试配置，`main_story`是`script_test`，剧情只挂`test.script`。
- 下面几份是针对单个系统的小配置，同样可以用"读取配置"加载：

  | 文件 | 测什么 | 用到的主要mod | 主线 |
  |---|---|---|---|
  | `config_test_building.json` | 建筑 | 只开`building_residence_high`，路网`roadnet_jing --length 0` | `script_test` |
  | `config_test_green.json` | 绿化区 | `green_park`，路网用`roadnet_file`读`Forever_UE/Resource/Mod/Basic/test.roadnet`(这个文件目前已不在仓库里，要自己准备一份带绿化区的路网文件) | `script_test` |
  | `config_test_roadnet.json` | 路网 | `roadnet_checkboard`，没有建筑 | `script_empty`，不挂剧情 |
  | `config_test_terrain.json` | 地形 | 海/山/河地形，路网`roadnet_empty`，没有建筑 | `script_empty`，不挂剧情 |
