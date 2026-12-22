# building_church.h / building_church.cpp

## 职责

`ChurchBuilding`(`building_church`)：教堂(2026-12-18，代替原来用下载模型做的 Mohar 楼)。用`AddDecoration`放一栋**自己建的**成品建筑模型，并和楼层/房间/行人导航融合，
当作"外部mod自带建筑+layout+UE资产+配套的组合和房间 mod"的测试用例。教堂系列一共四个 mod：`building_church`、`component_church`、`room_church_hall`、`room_church_office`。

## 放在哪

- 代码：`Forever_Mod/Sample/Cpp/Sample/building_church.{h,cpp}`等，编进`Sample.dll`；`mod_sample.cpp`导出`GetModBuildings`/`GetModComponents`/`GetModRooms`及对应的`Register*`/`Finish*`注册它们，
  `GetModDependencies`里`building_church`依赖同一个dll里的`component_church`、`room_church_hall`、`room_church_office`。
- layout：`Forever_Mod/Sample/Resource/church_hall_fg.layout`，靠`config.json`的`resource_paths`里有`Forever_Mod/Sample/Resource`才找得到。
- UE资产：Sample迷你工程的插件`Forever_Mod/Sample/UE/Sample/Plugins/Sample/Content/Model/{Mesh,Material,Texture}`，游戏里挂载成`/Sample/Model/...`。模型`SM_Landmark_Hall`由
  `Forever_UE/Tools/Internal/Props/fam_landmark.py`生成，`import_props.py`(环境变量`PROPS_PROJECT=sample`，在主工程的编辑器里跑、把插件目录挂成`/Sample`)导入；
  主材质、贴图在插件里自带一份，不引用主程序的资产。

## 模型

带钟楼的砖砌会堂，真实尺寸。占地 24×15 米(东西×南北)，檐口 6.3 米、屋脊 9.6 米，东北角的钟楼到 21 米(四面钟面)。整个占地下面是 0.30 米高的石台基(摆进游戏后台基顶离楼体地面基准 0.49 米，见下面"常驻")，室内地面全楼同一标高。
- 大门在北墙偏西(中心在楼体中心以西 3 米)，宽 3 米，门扇固定敞开；门前在台基里切了两级踏步。
- 一道隔墙(楼体中心以东 6 米)把室内分成西边的礼拜堂和东边的办公室，隔墙正中一个 1.6 米宽的门洞。
- 礼拜堂：西端 0.3 米高的讲台和讲桌，两列长椅(中间过道 2.4 米，正对大门的那一排北列断开)，露出木屋架。办公室：办公桌、椅子、书架，平吊顶。
- 碰撞是模型自带的 32 个盒子：墙(门洞留空)、台基和踏步、讲台、长椅、桌子、书架、屋顶和钟楼。窗洞装了玻璃，算墙。
- 网格开 Nanite(约 7.5 万面，常驻显示，必须开)。窗玻璃`LandmarkGlass`是抖动镂空(和家具的玻璃同一种做法，主材质`M_FurnitureGlass`)，不是半透明：半透明材质开不了 Nanite。代价是近看玻璃有细密的网点。

## ChurchBuilding

- **常驻**：`DecorationSpec::outdoor=true`。模型和外壳一样常驻、远处也看得见(钟楼 21 米高，只在 160 米内出现太突兀)，碰撞进这栋楼的常驻组合碰撞体；640 米外不投影(主程序的外壳阴影距离)。
  主程序会把`outdoor`的静态网格抬高 19 厘米站在铺地上面，所以台基顶离楼体地面基准是 0.49 米(0.30+0.19，实测玩家脚底在 0.52 米)，门前踏步正好落在石板铺地上。
- **朝向**：模型的大门朝北，和楼层模板"朝北"(face=2)的约定一致，`DecorationSpec::yaw=0`；其余朝向 Core 自动旋转。
- **楼体footprint** = 模型占地(`CHURCH_BODY_X/Y`=2400×1500 厘米)，放在地块正中。远处 LOD 的灰方块、进出建筑的检测盒都是这个范围。
- **缩放**：水平缩放 = min(1, 地块宽/楼体宽, 地块进深/楼体进深)，地块够大就按真实尺寸；竖直方向不缩放。
- **楼层**：只有一层，层高 10 米(盖过屋脊；钟楼伸出去，不算楼层)。模板`church_hall_fg`：两个 single 槽位，0=礼拜堂(西 3/4)，1=办公室(东 1/4)，分界在隔墙中线；
  `buildShell=false`，框架不画墙壁/地板/天花板。
- **行人导航**(模板里 5 个节点，`height`=0.03，是按台基顶没抬高时填的，现在比实际的台基顶低 19 厘米)：楼体北边线上门前 → 踏步上 → 礼拜堂中间过道(正对大门) → 过道东头 → 办公室里；礼拜堂和办公室各接一个节点。
  路线走的都是模型里留空的地方(大门正前方那块和中间过道)。房间自己的导航节点是 Core 放在房间矩形中心、高度=层底面，比台基顶低 0.49 米。
- **房间**：`room_church_hall`、`room_church_office`，挂在`component_church`下；陈设在模型里，房间 mod 不摆家具，也不提供居住和工作岗位。
- **gap材质**：主程序的石板铺地`/Game/Asset/Building/Material/Flagstone`(只按路径引用)。
- **出现在哪**：走权重 CDF，`GetPower`只在低密度商业区(`AREA_COMMERCE_LOW`)是 0.15，其余分区 0；`RandomAcreage`在 1500~3000 平方米之间。
  `config.json`的`building_mods`/`component_mods`/`room_mods`里要有这四个 id，`dll_paths`里要有 Sample 的 dll 目录。

## 柳树

`LayoutTrees`在地块四角各种一棵柳树(`/Sample/Model/Mesh/SM_Tree_Willow`，Sample插件自己的树，只种在教堂自己的地块里)。位置离地块边`treeInset`：`Layout()`里按楼体和地块之间的空隙算(两个方向取窄的，种在空隙正中偏外，最多离边0.4)，空隙不到0.5就不种。读档时树由Core恢复，不会再调`LayoutTrees`。

柳树是"脱离主工程的mod带一棵会随风摆的树"的例子：模型由主工程的工具生成(`Forever_UE/Tools/Internal/Props/fam_willow.py`)，材质是插件里另放的一份`M_Tree`，风的参数读主程序的`MPC_Wind`。它依赖主工程的哪些东西、怎么带过来，见`Forever_Mod/README.md`"mod里的树"。柳条垂下来，摆得最大的是垂下来的梢：模型给柳条和上面的叶写了"垂条权重"，`M_Tree`按它做钟摆式的摆动。

## 已知限制

- 教堂只是一栋能进去的建筑：没有经营它的组织，没有礼拜之类的玩法，市民不会主动去。
- 钟面的指针是固定的(10:10)，不走时。
- 钟楼塔身里面和办公室吊顶上面是空的，镜头钻进去会看穿。

## 依赖关系

- 依赖：`Forever_UE/Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；同 dll 的`component_church`、`room_church_hall`、`room_church_office`。
- 被谁依赖：没有。
