# building_ferris.h / building_ferris.cpp

## 职责

`FerrisBuilding`(`building_ferris`)：摩天轮(2026-12-22)。一栋没有房间的"建筑"，整座摩天轮是一个 Actor 蓝图，用`AddDecoration`摆出来；转轮一直在转，玩家从站台走进最低处的轿厢就被带着转一圈。
做成建筑而不是园区；同时是"mod 的 Actor 自己定显示距离"(主程序的`ASceneElement`)的测试用例。

## 放在哪

- 代码：`Forever_Mod/Sample/Cpp/Sample/building_ferris.{h,cpp}`，编进`Sample.dll`；`mod_sample.cpp`里和教堂一起由`GetModBuildings`/`RegisterModBuildings`注册，依赖为空。
- UE资产(游戏里挂载成`/Sample/...`)：蓝图`/Sample/Ferris/Actor/BP_FerrisWheel`，网格`/Sample/Model/Mesh/SM_Ferris_*`，材质在`/Sample/Model/Material`。
- 配置：`building_mods`里写`building_ferris`。已写进`Forever_UE/Resource/Config/config.json`、`Forever_Mod/Sample/Resource/config_{checkboard,sample,small}.json`、`Forever_Mod/Wxdj/Resource/config_wxdj.json`、`Forever_Mod/Yuanshen/Resource/config_ys.json`。`Forever_UE/Source/Test`的`config.json`和`perf_config.json`没加。

## 模型

`Forever_UE/Tools/Internal/Props/fam_ferris.py`(材质`mats_ferris.py`：白漆钢和红黄蓝三种轿厢漆；木板、混凝土、金属、玻璃、橡胶用家具现成的)。5 个静态网格，都开 Nanite：

| 网格 | 内容 | 原点 | 三角形 | 碰撞体 |
|---|---|---|---|---|
| `SM_Ferris_Base` | A 字支架、主轴、上客站台、台阶、栏杆 | 轮心正下方的地面 | 13068 | 16 |
| `SM_Ferris_Wheel` | 两圈轮辋、辐条、18 个吊点横轴 | 轮心 | 29808 | 无(够不着) |
| `SM_Ferris_Gondola_Red`/`Yellow`/`Blue` | 轿厢：两条长凳、三面带窗、前面开门洞 | 吊点 | 各 1968 | 10 |

尺寸(2026-12-22 用户让整体放大到 1.5 倍，轿厢和站台不变)：轮心离地 33.5 米，吊点半径 30 米(转轮直径 60 米)，18 个吊点；底座占地东西约 29.4 米(支架墩子)、南北约 11.8 米；站台台面高 0.60 米，轿厢最低时地板正好 0.60 米，和站台内沿缝宽 0.20 米；门洞宽 1.0、高 2.25 米，没有门扇、没有门槛。台阶在站台外沿(背离转轮的一侧)。

重新生成(编辑器都关着)：`make_props.py <导出目录> --family fam_ferris` → 在主工程无界面跑`import_props.py`(环境变量`PROPS_DIR=<导出目录>`、`PROPS_PROJECT=sample`、`PROPS_PART=textures,materials,meshes`) → 跑`make_ferris_blueprint.py` → 跑 Sample 迷你工程的`pak.bat`。模型尺寸改了，蓝图脚本顶部的常数和`building_ferris.cpp`里的站台尺寸要一起改。

## FerrisBuilding

- **整座是一个装饰**：`AddDecoration`摆蓝图，`yaw=0`(模型按朝北做：转轮平面东西向，站台在北侧)；`direction`为 -1 时从有边界路的方向里随机挑一个回写，其余朝向 Core 自动旋转。
- **楼层**：`layers=1`、层高 3 米，但不`AssignFloor`(空楼层)——没有模板、没有房间，只为了铺地和做进出检测。
- **楼体footprint**：只取上客站台那一块(东西 12 米×南北 5.35 米)，放在地块正中，所以转轮平面在地块中线往后 3.825 米。
- **铺地**：`gapMaterial`用主程序的石板铺地`/Game/Asset/Building/Material/Flagstone`(只按路径引用)。铺地上表面比楼体地面基准高 19 厘米，Actor 装饰主程序不会自动抬，所以`z`给 0.019 地图单位。
- **不缩放**：轿厢要进得去人。转轮连轿厢约 62 米宽，**可以伸出地块**(用户定：只要底座在地块里就行)；底座约 30 米宽，占地沿路至少 40 米。
- **放在哪块地**(2026-12-22 用户定)：全城只有一座，由`Assign`放，`GetPower`恒为 0(不参加按权重的随机填充)。
  - 按`lots`的顺序找第一块放得下的高密度商业地块(`AREA_COMMERCE_HIGH`)：四个方向依次问`Lot::FindAdaptivePlacement`，要求那一侧有路、沿路至少 40 米(`FERRIS_MIN_FRONTAGE`)、进深至少 40 米(`FERRIS_MIN_DEPTH`)，第一个成的方向就用。
  - **要么占满，要么剩下的也够 40 米**：`FindAdaptivePlacement`自己的规则是居中摆、剩 30 米就切，这里不用它算出来的边距，按命中的那块空地重新算。
    沿路摆在一个角上只切一刀，切口有一条 10 米的小路，所以沿路的空隙不到 10+40 米就不切、整条边占满；
    进深的空隙不到 40 米就整个进深占满——背后本来就有路时 Core 直接一分为二、不加小路，背后没路时也要多留 10 米小路。
  - 这样切出来的两块剩余地(沿路旁边那块、背后那块)最窄都不小于 40 米。实际占地可能比 40×40 大，`Layout()`按`quad`的实际尺寸排，多出来的是石板铺地。
  - 地图里没有高密度商业地块、或者都放不下时，没有摩天轮(不报错)。CoreTest 用主配置生成过(2026-12-22)：小地图第一块高密度商业地块可用区 82×118 米，沿路剩 37 米不够，占满 82 米；进深切 40 米，背后剩 78 米。
  - 切剩的地由按权重的随机填充接着盖：高密度商业区只有商场(`building_commerce_high`)有权重，它的面积下限是 6000 平方米(2026-12-22 为这件事从 8000 调低)，上面那块 78×82 米(约 6400 平方米)的剩余地盖的是商场的小楼。剩余地不到 6000 平方米时仍然空着。
  - `RandomAcreage`等面积函数只是注册时要给，权重是 0 所以用不上。

## 蓝图

`Forever_Mod/Sample/UE/Sample/Scripts/make_ferris_blueprint.py`生成(在主工程的编辑器里跑，命令见脚本开头)。父类`SceneElement`，`loadDistance`=150000(1500 米，`unloadDistance`不填，1725 米销毁)：不跟所在建筑的近处加载(160 米)走。

- **组件**：`Base`(支架和站台，根，不动) → `Axle`(转轴，只有它在转) → `Wheel`(转轮网格)和`Gondola_00`..`17`(18 个轿厢，红黄蓝轮换)；外加引擎的`RotatingMovementComponent`(`Spin`)。
- **转轴为什么单独一个组件、还横过来放**(2026-12-22 用户发现转轮不转)：转轮的轴是模型的 Y 轴，第一版直接转`Wheel`，等于改它的俯仰角。引擎把相对朝向存成偏航/俯仰/翻滚三个角，俯仰离正负 90 度不到 0.08 度时会被取整成正好 90 度；转轮每帧只转 0.02 度，转到四分之一圈、四分之三圈就每帧被取整回去，停住不动。10 倍速时每帧 0.2 度能跨过去，所以第一次测试没发现。
  现在`Axle`先绕竖轴转 90 度，让自己的 X 轴对着转轮的轴，`Spin`改成绕 X 轴(翻滚)转，俯仰始终是 0；`Wheel`网格再转回 -90 度，样子不变。轿厢挂在`Axle`上，位置换算到它的坐标里是`(0, -R cos, R sin)`。无界面测试验证过：原速经过 90 度和 270 度各 6 秒，都转了 7.20 度(应为 7.2)；旧做法在这两处停在 90.00 和 270.00。
  **以后做慢速转动的东西别让它绕俯仰轴转**，换成偏航或翻滚。
- **事件图只在开始时跑一串**：把`Spin`要转的组件设成`Axle`(默认会转根组件，整座都转，所以关掉了自动指定)；把每个轿厢的朝向设成和 Actor 一样。轿厢组件开了"绝对旋转"，所以位置跟转轮、朝向不跟，地板一直水平、门一直朝站台。没有每帧执行的节点。
- **速度**：450 秒一圈(放大后为了保持轿厢线速度，原来 300 秒)，轿厢线速度约 0.42 米/秒，经过站台时人来得及走进去。
- **载人**：没有专门代码，人站在轿厢地板上靠引擎自带的"站在移动物体上"被带着走。

下面是放大之前(直径 40 米、12 个轿厢、转轴改动之前)验证的，放大和改转轴之后没有重跑载人和距离的检查，只重跑了原速过 90/270 度(改转轴后、放大前)：

验证过(2026-12-22，带画面的临时测试，测试代码已删)：1200 米外还在、2000 米外销毁、回来重现；人放进最低的轿厢，正常速度 6 秒和 10 倍速转到顶(升高 39.5 米)都一直站在轿厢里。

## 已知限制

- 门洞没有门，人可以在半空走出去。
- 市民不会去坐(Core 不知道它：没有房间、岗位、导航)。
- 没有收费和玩法。
- 坐着的时候存档，读档后转轮是重新生成的、角度从头开始，人会掉下来。
- 超过约 1.7 公里整座消失(包括支架)。
- 转轮杆件细，远看发淡。
- 全城只有一座；地图里没有够大的高密度商业地块时没有。地块沿路不到 62 米时转轮两头悬在地块外的半空，旁边有高楼时可能穿进楼里(没有检查)。

## 依赖关系

- 依赖：`Forever_UE/Source/Dependence/map/building_mod.h`(`BuildingMod`基类、`DecorationSpec`)、`common/utility.h`(`GetRandom`)；运行时靠主程序的`ASceneElement`(蓝图父类，见`Forever_UE/Source/Forever/Element/SceneElement.md`)和石板铺地材质。
- 被谁依赖：没有。
