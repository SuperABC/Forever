# 新手教学(Tutorial)

新手教学关卡：一张小地图，向导林夏带你一章一章熟悉走路、手机、物品、开枪、开车、坐公交/火车/船/飞机等玩法，教学对话带配音。
这组mod只放教学里才用得到的东西：小地图的地形和路网、手机上的"新手教程"App、向导和练枪陪练的专用日程。教学流程写在脚本里。

## 安装

最简单的办法是在菜单里用"读取配置"加载`Resource/config_tutorial.json`，它只用了Basic、Empty、Tutorial三组mod。
里面写的是开发机上的绝对路径，放到别的目录要改；相对路径按`config.json`自己所在的目录解析。

手动配置时：

- **dll**：`dll_paths`加上`Tutorial.dll`所在目录(仓库里是`Forever_Mod/Tutorial/Cpp/x64/Release`)。
- **资源目录**：`resource_paths`加上`Forever_Mod/Tutorial/Resource`。教学的辅助脚本和`Voice/`里的配音都在这里，按文件名查找，子目录也会找到。
- **剧情**：
  - `story_scripts`里写`Forever_Mod/Tutorial/Resource/tutorial.script`。
  - `main_story`写`script_empty`(Empty组的通用主线)。
- **地图**：示例配置和Test组的`config_small.json`一样，用bake好的小地图文件：`terrain_file --path=.../Forever_UE/Resource/Mod/Basic/small.terrain`(加`terrain_empty`)和`roadnet_file --path=.../small.roadnet`，`map_size`写`[256, 256]`。本组的`terrain_small`/`roadnet_small`(见下)仍可用，但示例配置已经不用。教学的商店一章去超市(`room_market`)买汉堡，所以要启用低密度商业`building_commerce_low`。
- **辅助脚本要挂到Basic的mod上**：教学要知道你用了物品、开了枪、上了车、进了站，这些事件只发给物品/武器/载具自己的脚本。所以要用这些mod的`--script`参数挂上中继脚本：

  | 写法 | 写在 |
  |---|---|
  | `asset_burger --script tut_asset`、`asset_grenade --script tut_asset` | `asset_mods` |
  | `weapon_pistol --script tut_weapon`、`weapon_camera --script tut_weapon` | `weapon_mods` |
  | `vehicle_supercar`/`vehicle_sedan`/`vehicle_fastback`/`vehicle_offroad`/`vehicle_bug --script tut_car`、`vehicle_bus --script tut_bus`、`vehicle_train --script tut_train`、`vehicle_boat --script tut_boat`、`vehicle_plane --script tut_plane` | `vehicle_mods` |

  `--script`是这些Basic mod自己的参数，不是本组的；示例配置里已经写好。

## 通用参数

`config.json`里每个mod写成`"mod_id 参数..."`，比如`"app_tutorial --seed 42"`。这组mod都没有专有参数，只有游戏对所有mod都支持的通用参数：

| 参数 | 类型 | 作用 |
|---|---|---|
| `--seed N` | 非负整数 | 给这个mod的随机数定一个种子，同样的种子每次生成的结果一样。不写时由游戏统一安排。 |

## `terrain_small` 小地图地形

- **写在**：`terrain_mods`。
- **作用**：教学用小地图的地形，数据直接编在dll里。效果和Basic的`terrain_file --path=<small.terrain>`一样，但不用读文件。
- **参数**：无专有参数(没有`--path`)。可用`--seed`。
- **使用前提**：
  - `map_size`要和小地图一样大(`[256, 256]`)。不一样时地图照样能开，多出来的部分补成平地，少的部分截掉。
  - 地图里的山、海、河要有正确的材质，就把`terrain_mountain`、`terrain_ocean`、`terrain_river`也启用并加`--skip`：它们只提供材质，不再自己生成地形。示例配置就是这么写的。

## `roadnet_small` 小地图路网

- **写在**：`roadnet_mods`(路网只能启用一个)。
- **作用**：教学用小地图的道路和地块，数据直接编在dll里。效果和Basic的`roadnet_file --path=<small.roadnet>`一样，但不用读文件。
- **参数**：无专有参数(没有`--path`)。可用`--seed`。
- **使用前提**：要和`terrain_small`一起用，单独配别的地形时道路和地形对不上。

## `app_tutorial` 新手教程App

- **写在**：`app_mods`。
- **作用**：手机桌面上的"新手教程"，按场景分页列出默认按键和各个系统的简介，随时可以查。
  写的是默认按键，改过键位以设置里为准。
- **参数**：无专有参数。可用`--seed`。

## `scheduler_tutorial_guide` 向导林夏的日程

- **写在**：`scheduler_mods`。
- **作用**：只给向导林夏用。被你打伤时她会指责你；被打死会更严厉地指责并复活回到教学位置。
  她不会被随机分给普通市民，只有教学脚本生成林夏时会指定它，所以也必须启用。
- **参数**：无专有参数。可用`--seed`。
- **资源**：日程脚本`tut_guide.script`，在`Resource/`里。

## `scheduler_tutorial_sparring` 练枪陪练的日程

- **写在**：`scheduler_mods`。
- **作用**：只给练枪陪练(周强、吴明)用。被打倒后过几秒在练枪的停车场复活，可以反复练。
  同样不会被随机分给普通市民，只有教学脚本生成陪练时会指定它，所以也必须启用。
- **参数**：无专有参数。可用`--seed`。
- **资源**：日程脚本`tut_sparring.script`，在`Resource/`里。

## 资源文件(`Resource/`)

- `tutorial.script`：教学主线，按章节串起来。当前这一步的目标显示在Tab暂停页上。"走到某处"由脚本每秒检查你的位置判断。
- `tut_asset`/`tut_weapon`/`tut_car`/`tut_bus`/`tut_train`/`tut_boat`/`tut_plane.script`：中继脚本，把物品、开枪、上下车、进站这些事件转告教学主线，靠上面的`--script`挂上去。
- `tut_guide.script`/`tut_sparring.script`：林夏和陪练的日程脚本。
- `Voice/`：教学对话的配音。
- `config_tutorial.json`：教学关卡的完整配置。
