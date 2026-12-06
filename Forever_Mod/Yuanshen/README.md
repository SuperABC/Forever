# 原神角色楼(Yuanshen)

一段个人示例剧情：城市中心有一栋带电梯的高楼，原神的30个角色被传送进楼里各个房间，对话时显示角色头像。
这组mod提供那栋楼和一个空的主线mod，角色的安排全写在脚本里。

## 安装

- **dll**：`config.json`的`dll_paths`加上`Yuanshen.dll`所在目录(仓库里是`Forever_Mod/Yuanshen/Cpp/x64/Release`)。
- **资源目录**：`resource_paths`加上：
  - `Forever_Mod/Yuanshen/Resource`：楼层模板。
  - `Forever_Mod/Yuanshen/UE/Yuanshen`：角色头像。编辑器里直接用这个迷你UE工程里的插件；打包版的游戏要用它`pak.bat`打出来的`Plugins/Yuanshen_Pak/Yuanshen.pak`。
  - `Forever_UE/Resource/Story`：楼里电梯和出入事件用到的通用脚本`elevator_cabin_basic.script`、`elevator_front_basic.script`、`entity_event.script`在这里。
- **剧情**：`story_scripts`里写`Forever_Mod/Yuanshen/Resource/ys.script`。
- **示例配置**：`Resource/config_ys.json`是一份完整配置，可以在菜单里用"读取配置"直接加载。
  里面写的是开发机上的绝对路径，放到别的目录要改；相对路径按`config.json`自己所在的目录解析。
- `ys.script`是个人脚本，没有提交进仓库(`.gitignore`忽略了它)，从仓库拿到这组mod时要自己准备。

## 通用参数

`config.json`里每个mod写成`"mod_id 参数..."`，比如`"building_yuanshen --seed 42"`。这组mod都没有专有参数，只有游戏对所有mod都支持的通用参数：

| 参数 | 类型 | 作用 |
|---|---|---|
| `--seed N` | 非负整数 | 给这个mod的随机数定一个种子，同样的种子每次生成的结果一样。不写时由游戏统一安排。 |
| `--skip` | 开关 | 只对建筑/园区有效：不按位置要求主动摆放这种楼。 |

## `building_yuanshen` 原神角色楼

- **写在**：`building_mods`。
- **作用**：放角色的那栋高楼，全城只有一栋，在城市正中心的地块上贴路摆放，有一部从1楼通到顶层的电梯。它不会出现在别的地方。
- **参数**：无专有参数。可用`--seed`。**不要加`--skip`**：这栋楼只靠主动摆放才会出现，加了就整栋楼都不生成，剧情找不到楼。
- **使用前提**：
  - 路网要能产生"中心测试地块"(`AREA_TEST`)，比如Basic的`roadnet_jing`(井字路网)；用`roadnet_file`读地图文件时，文件里要有标成`AREA_TEST`的地块。没有这种地块时楼不生成。
  - 中心地块里剩下的空地要放得下这栋楼，放不下也不生成。
  - 楼的层数和房间是按`ys.script`里的角色数排好的，改脚本里的角色和目的房间时要和楼对得上。
- **资源**：楼层模板`yuanshen_fg+.layout`(1楼)、`yuanshen_fu+-.layout`(2楼以上)，在`Resource/`里。
- **剧情脚本找它**：`record_object`的`kind`写`building_yuanshen`就能拿到这栋楼的地址。

## `script_yuanshen` 原神主线

- **写在**：`script_mods`。
- **作用**：空的主线mod，脚本照原样运行，不做任何改动。启用它的意义在于菜单会把`building_yuanshen`一起启用。
  示例配置里`main_story`用的是Empty组的`script_empty`，效果一样。
- **参数**：无专有参数。可用`--seed`。

## 资源文件(`Resource/`)

- `ys.script`：示例剧情，角色传送全在脚本里；角色头像写成`/Yuanshen/<名字>.<名字>`，指向`UE/Yuanshen`插件里的贴图。
- `yuanshen_fg+.layout`/`yuanshen_fu+-.layout`：楼的1楼和2楼以上模板，各带一口电梯井。模板里没有楼内行人导航，路人走不进这栋楼。
- `config_ys.json`：完整的示例配置。
