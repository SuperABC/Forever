# Tools/Internal/Props：道具网格

不是家具、但同样程序建模的网格：住宅园区围栏、红绿灯、建筑的楼梯/坡道/电梯轿厢。复用 `Tools/Internal/Furniture` 的 bpy 建模库（`flib.py`）、贴图和材质表（`materials.py`），按类别导到各自的文件夹。

## 文件

| 文件 | 作用 |
|---|---|
| `props.py`、`kinds.py` | 登记表：`@prop(名字, 类别, unit=..., keep_origin=..., nanite=..., complex_collision=...)`；`kinds.py` 是不依赖 bpy 的类别表（类别决定导到哪个目录、用哪个主材质、是不是骨骼网格），还有 `glass()`/`glow()` 登记半透明玻璃和发光材质 |
| `fam_fence.py` | 住宅园区围栏 `SM_Fence_Residence`（`/Game/Asset/Basic/Zone/Mesh`） |
| `fam_traffic.py` | 红绿灯框架和红黄绿三个灯片、公交站牌 `SM_BusStop_Sign`（`/Game/Asset/Roadnet/Traffic`） |
| `fam_parts.py` | 楼梯（折返 5 种 × 3 档级数、直跑 3 种 × 3 档）、坡道 2 种、轿厢 4 种（`/Game/Asset/Building/Mesh`） |
| `fam_airport.py` | 机场跑道边线 `SM_Airport_RunwayEdge`（2m×0.12m 白线，`/Game/Asset/Building/Mesh`，`MI_Part_GlossWhite`，无碰撞） |
| `fam_door.py` | 门 8 扇（骨骼网格，`/Game/Asset/Basic/Door`），见 `Source/Basic/map/door_style.md` |
| `fam_window.py` | 窗 8 种（`/Game/Asset/Window`），见 `Source/Basic/map/window_style.md` |
| `fam_glass.py`、`mats_glass.py` | 碎窗的默认资产 3 件（`/Game/Asset/Window`）：发光假窗 `SM_Window_BrokenGlow`、飞溅的碎片 `SM_Glass_Shard`、地上的碎玻璃 `SM_Glass_Debris`，见 `Source/Forever/Framework/ForeverWindowFrameworkComponent.md` |
| `fam_plant.py` | 作物 6 种、草 4 种（`/Game/Asset/Vegetation`，材质 `M_Foliage`），见 `Source/Basic/map/plant_style.md` |
| `fam_tree.py`、`treelib.py`、`mats_tree.py` | 树 10 棵：杨、樱、松、梧桐、槐各大小两棵（类别 `tree`，材质 `M_Tree`），见下面“树”；`fam_willow.py` 是 Sample mod 的柳树（类别 `sample_tree`）；`fam_mountain.py`、`mats_mountain.py` 是 Sample mod 的山区橡树/松/灌丛、风化岩石、露岩、倒木和树桩（类别 `sample_tree`/`sample_static`，导到 `/Sample`） |
| `fam_weapon.py` | 手枪、步枪、霰弹枪、狙击枪、相机、手雷、烟雾弹（`/Game/Asset/Basic/Weapon`）；火箭筒和火箭弹归 Sample mod（`/Sample`） |
| `fam_item.py` | 物品掉落模型 11 件（`/Game/Asset/Basic/Item`） |
| `fam_auto.py`、`fam_truck.py`、`fam_craft.py` | 私家车 5 款（见下面“私家车”；`auto_sheet.py` 出六视图拼图，`mats_auto.py` 车漆和所有载具共用的车窗玻璃）、卡车 5 款和公交、飞机/渔船/快艇/火车车厢（骨骼网格和灯罩网格，`/Game/Asset/Vehicle`） |
| `fam_infra.py` | 铁轨 4 种、路灯、园区步道/车行道/门卫亭/道闸 |
| `fam_tank.py`、`fam_landmark.py`、`fam_ferris.py` | Sample mod 的坦克、教堂和摩天轮（`/Sample`） |
| `mats_*.py` | 各家族自己要的材质（颜色、玻璃、发光），`make_props.py` 和导入脚本都会自动读 |
| `coplanar.py` | 查叠层：找不同部件之间同向、离得近、互相盖住的面（会闪烁），bpy 虚拟环境里跑：`TH=<门槛米> ONLY=<名字,...> ..\bpy_env\Scripts\python.exe coplanar.py -- <fam模块...>` |
| `make_props.py` | 生成 glb 和 `props.json`（bpy 虚拟环境里跑）。骨骼网格在 `props.json` 里带骨骼位置、每根骨骼上部件的包围盒和插槽 |
| `import_props.py` | 导入 UE：主材质、材质实例、静态网格、碰撞、插槽（跳过骨骼网格） |
| `import_rigs.py` | 导入骨骼网格：骨架、物理资产（门：门扇跟随动画的盒 + 固定部分；载具：`rig_physics.py` 里的车身盒）、材质槽 |
| `make_vehicle_actors.py` | 给载具骨骼网格建载具蓝图（`/Game/Asset/Basic/Vehicle/Actor`）：复制同类蓝图，换网格、轮半径、灯罩和前灯位置；车灯参数调 `set_vehicle_lights.apply` |
| `make_train_actor.py` | 火车车头蓝图 `BP_Train_Coach`(2026-12-21)：不复制别的载具蓝图，直接新建(父类 `AVehicleElement`)，车身 `SKM_Train_Coach`，勾只做运动学、不走路网，第一视角在 `seat_driver`。`SKM_Train_Coach` 和静态网格 `SM_Train_Coach`(尾车用)是 `fam_craft.py` 同一个模型，座位分别是骨骼和插槽 |
| `make_door_actors.py` | 给门骨骼网格建门蓝图（`/Game/Asset/Basic/Door/Actor/BP_Door_*`，父类 `ADoorElement`）：只设 `DoorMesh` 的网格和动画类。新增一种门：`fam_door.py` 建模 → 导入 → 跑它 → 在 `Source/Basic/map/door_style.h` 登记 |
| `packed.py`、`packed_palette.json` | 载具材质合并(`kinds.KINDS` 里 `packed=True` 的类别)：普通材质并进一个槽 `VehiclePacked`，编号写进 UV1；编号表只增不删、随 git 提交；导入时建主材质 `M_VehiclePacked` 和贴图数组、自动生成 LOD。做法见 `Source/Basic/traffic/vehicle_common.md` |
| `set_vehicle_lights.py` | 主程序载具蓝图里的车灯：半径上限 18 米、间接光强度 0(不进 Lumen)。改了上限就重跑一次(关着编辑器) |
| `make_lamp_actor.py` | 路灯蓝图 `/Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp` |
| `make_cow.py`、`import_cow.py` | 奶牛：建模、蒙皮、5 段原地循环动画，导入成骨骼网格和动画序列（`/Game/Asset/Basic/Animal/Cow`） |

## 步骤

1. 网格：贴图目录`FURN_TEX`默认`Tools/Internal/Furniture/Texture`，`..\bpy_env\Scripts\python.exe make_props.py <输出目录> [--only 名字或前缀] [--family fam_parts] [--preview <目录>]`。
2. 导入：关掉编辑器，`set PROPS_DIR=<输出目录>`，用 UE 命令行跑 `import_props.py`（命令在文件头），最后一行 `done ok` 才算成功。只导几件用 `PROPS_ONLY`。

3. 骨骼网格（门、载具）：先跑 `import_props.py`（建材质，顺带导入同一批里的静态网格），再同样设 `PROPS_DIR` 跑 `import_rigs.py`。载具接着跑 `make_vehicle_actors.py`。
4. Sample mod 的类别（`sample_static`、`sample_vehicle`，路径以 `/Sample` 开头）：加环境变量 `PROPS_PROJECT=sample`，仍在主工程的编辑器里跑，脚本把 Sample 插件的内容目录挂成 `/Sample`；主材质、贴图、车灯材质在插件里另放一份（mod 的资产不能硬引用主程序的 `/Game` 资产）。

## 约定

- **不许叠层**：同一朝向、离得很近又互相重叠的面不允许出现（贴片、垫板、贴花式的薄片都算），细节用凸起的实体、凹槽或把面分段换材质来做。
- **骨骼网格**：刚性蒙皮，每个面整块绑一根骨骼；骨骼只有平移没有旋转（载具轮子、门扇的动画都按骨骼自己的局部轴转）。建模坐标 +X 是正面/车头、+Y 是左，导入 UE 后 Y 取反。
- **载具**：骨骼 `root` + `Phys_Wheel_FL/FR/BL/BR`（飞机 `Phys_Wheel_Nose/L/R`、`Propeller_L/R`；船没有轮骨），座位是定位骨 `seat_driver`、`seat_passenger_N`；车灯是单独的静态网格 `SM_<名字>_Lamps`，槽名 `Head/Tail/Red/Green` 指到现成的 `/Game/Asset/Basic/Vehicle/Material/MI_VehicleLamp_*`。
- **门**：标称洞口宽沿 X、高沿 Z，原点在洞口底边中点；门扇骨骼名 `leaf`（单开）、`leaf_l`/`leaf_r`（双开）、`panel`（上掀），动画由 `Source/Forever/Element/DoorNativeAnimInstance` 按名字驱动；固定且挡人的部分写 `a.hit`。
- **窗**：原点在洞口底边中点、墙厚正中，建模 +Y 是室外；可拼接的两端是平切面。
- **植物**：导出时把“高度比例”写进顶点色 B 通道，材质 `M_Foliage` 用它当随风摆动的权重。

- **园区围栏**：一段长 2 米沿 +X，原点在段中心地面，两端各半根砖柱（相邻两段拼成一根）。砖和压顶直接用建筑的 `BrickRed`、`Coping`（世界坐标铺贴，段与段之间砖缝接得上）。
- **红绿灯**：真实尺寸，四个网格共用灯杆底部中心为原点，灯片朝 -X。灯片材质 `M_TrafficLamp`：发光 = `LampColor` × lerp(`OffIntensity`, `OnIntensity`, 逐实例数据 0)，代码见 `Source/Forever/Element/TrafficLightElement.cpp`。灯片不开 Nanite。
- **建筑部件**：按真实参考尺寸建模（折返楼梯 4×6 米、直跑楼梯 4×6/8/10 米、坡道 8×12 米、轿厢 2.6~3.6 米见方，层高按级数档 4/5.5/8.5 米），烘完遮蔽再缩成边长 1 米的单位方块（UE 里边长 100，x,y∈[-50,50]，z∈[0,100]）。建模坐标 +Y 是开口，对应 UE 的 -Y。宽和长必须铺满；高度方向允许超出（栏杆伸进上一层），轿厢只占下面一截。
  - 运行时按 layout 矩形和层高非均匀缩放，所以部件用 `M_BuildingPart`：贴图坐标 = 局部位置 × 各轴物体缩放，按局部法线主轴三向投影。拉伸不变形，轿厢移动时贴图也不滑。玻璃仍用家具的 `M_FurnitureGlass`。
  - 楼梯每级一块碰撞盒（非均匀缩放下只能用不旋转的盒子）；坡道和轿厢用复杂碰撞当简单碰撞，Nanite 回退网格保留全部三角形。
  - 级数档和各建筑选哪种见 `Source/Basic/map/building_style.md` 的 `ApplyParts`。
- 命令行建的材质要勾"用于实例化网格"和"Nanite"（导入脚本已经设了）。


## 树（fam_tree.py / treelib.py，2026-12-19 重做）

替换了旧的六种树(伞形行道树、樱花、银杏、棕榈、造型松、圆冠树：都是“光杆顶一团球”，认不出树种)。草和作物没动。

| 网格 | 高 × 冠幅(米) | 面数 | 用在哪 |
|---|---|---|---|
| `SM_Tree_Poplar_L` / `_S` 杨树 | 10.8 × 4.3 / 4.8 × 2.1 | 2.6 万 / 0.7 万 | 大树=行道树；小树=院子、公园 |
| `SM_Tree_Cherry_L` / `_S` 樱树(开花) | 8.0 × 8.5 / 3.6 × 4.2 | 3.1 万 / 1.1 万 | 大树=园区围墙一圈、公园；小树=院子、公园 |
| `SM_Tree_Pine_L` / `_S` 松树 | 10.0 × 6.2 / 4.1 × 2.7 | 1.8 万 / 0.9 万 | 同上 |
| `SM_Tree_Plane_L` / `_S` 梧桐(悬铃木) | 10.9 × 7.8 / 4.7 × 3.4 | 2.9 万 / 0.9 万 | 同上 |
| `SM_Tree_Sophora_L` / `_S` 槐树 | 9.6 × 9.5 / 4.2 × 3.6 | 3.1 万 / 1.0 万 | 同上 |
| `SM_Tree_Willow` 柳树(Sample mod) | 8.7 × 11 | 3.3 万 | 只在 Sample 的教堂地块四角。大枝先升后弯成拱形，柳条顺着枝条的方向长出去、在一米左右的弧里转成朝下(`fam_willow.py` 的 `hang_path`，2026-12-20 用户要求：不能直线升到顶再折一个锐角) |

- **造型**(`treelib.py`)：按生长规则生成分级枝干(主干 → 大枝 → 小枝)，两种树形：`leader_tree` 主干通顶(杨、松)，`fork_tree` 主干在某个高度分成几根大枝(樱、梧桐、槐、柳)。树冠轮廓由“包络”(每个高度允许长到多远)和枝条共同决定，枝条长出包络就停。小树按幼树的参数单独生成，不是大树缩小。
- **叶**：几何片，不用透明贴图；主材质双面，所以只出一层。不画最末一级细枝和叶柄：叶根离枝最多 `spread` 米，并偏向树冠外侧(叶子集中在看得见的外面)。超过 `max_leaves` 就均匀抽稀。叶片法线统一朝树冠外(不用每片叶自己的朝向)，避免单片反光。
- **内芯**：小枝上隔一段垫一个 20 面的深色小椭球挡叶缝。**要小**(用户两次嫌大)：半径 0.1~0.2 米，只垫在枝条跟前，不能鼓成看得见的一团；柳树通透，不垫。
- **树皮贴图**(`Furniture/textures.py`)：`BarkSmooth`(杨、樱：光滑带横向皮孔)、`BarkFurrow`(槐、松、柳：竖向裂沟)、`BarkPlane`(悬铃木斑驳)。
- **碰撞**：只有树干一根胶囊(用户定)，从地面起(下半球埋在地下)到第一根大枝的高度，不低于 2.2 米、不超过树高的六成；树冠不挡。
- **材质 `M_Tree`**(`import_props.py` 的 `build_tree_master`)：表面同家具，叶子粗糙度拉到 0.9 以上；2026-12-26 用户看到逆光时成片叶面反成白色，`MP_SPECULAR` 从 0.2 直接降到 0，只留漫反射和 AO。风摆三层 + 阵风，代码是同文件的 `TREE_WIND`：
  1. 整树弯：离地越高越大，顺风偏着摆，每棵树一个相位；
  2. 大枝摆：同一根大枝上的枝、叶、内芯相位相同，离枝根越远越大；柳条另有“垂条”一项，像钟摆，越往下摆得越大；
  3. 叶片抖：只有叶片，每片一个相位，快而小。
  阵风让强弱随时间变，并沿风向一波一波扫过去。之前两种做法不行的原因：按顶点位置算相位，同一根枝被扯散；整棵树同一个动作，内部没有相对运动。
- **顶点上的风摆数据**(`treelib.py` 记在顶点上，`make_props.py` 的 `tree_data` 写出去)：顶点色 G=枝权重(沿枝走 7 米=1)、B=垂条权重(垂 4 米=1)、A=枝相位，R 仍是遮蔽；第二套 UV=(叶权重, 叶相位)。
- **重新生成**：`make_props.py <输出目录> --family fam_tree`，再设 `PROPS_DIR` 跑 `import_props.py`。注意导入脚本每次都会顺带重建载具合并材质 `M_VehiclePacked`(2026-12-19 那次它的三张贴图数组保存报“无效负载”，我把 `M_VehiclePacked` 用 git 还原了)；只导树可以设 `PROPS_PART=materials,meshes` 跳过主材质那一步。反过来只重建某几个主材质：`PROPS_PART=masters` 加 `PROPS_REBUILD_MASTERS=M_WindowGlass`(逗号分隔)，这时不碰 `M_VehiclePacked`；`PROPS_DIR` 指向一个只放了空 `props.json`(内容 `{}`)的目录就行。
- **检查**：ModTest、CoreTest(mods/world/green)通过；游戏里截图看过杨树行道树、园区樱树、院子小树显示正常，相隔 0.6 秒的两帧树冠有变化、树干根部不动、树形没有被扯散。**风摆好不好看要人在游戏里看**，幅度和快慢都是 `M_Tree` 的参数(`BranchAmp`、`HangAmp`、`LeafAmp`、`Height`)和 `TREE_WIND` 里的倍数。

### 已知限制(树)

- 大树面数比旧树高(1.8 万~3.1 万，旧树 0.7 万~1.8 万)，没有做前后帧时间对比。
- 樱树只有开花的样子；没有季节变化。
- 贴近看叶片是平的几何片，树皮和枝条的接缝是直接插进去的。
- 远处(80 米外)的树不摆，没改。

## 私家车（fam_auto.py）

2026-12-19 替换了旧的 `fam_car.py` 三款(三厢轿车、两厢车、城市 SUV，网格/蓝图/车漆材质都已删)。

| 网格 / 蓝图 | mod | 风格 | 尺寸(长×宽×高，米，宽含后视镜) | 车漆 | 轮半径 | 面数 |
|---|---|---|---|---|---|---|
| `SKM_Car_Super` / `BP_Car_Super` | `vehicle_supercar` | 超跑(楔形、中置，两座) | 4.55 × 2.26 × 1.13 | `AutoPaintYellow` | 0.35 | 2.2 万 |
| `SKM_Car_Exec` / `BP_Car_Exec` | `vehicle_sedan` | 行政轿车(三厢) | 4.92 × 2.09 × 1.50 | `AutoPaintBlack`(深石墨) | 0.355 | 2.2 万 |
| `SKM_Car_Fastback` / `BP_Car_Fastback` | `vehicle_fastback` | 溜背轿跑 | 4.67 × 2.09 × 1.43 | `AutoPaintSilver` | 0.34 | 2.3 万 |
| `SKM_Car_Offroad` / `BP_Car_Offroad` | `vehicle_offroad` | 越野车(方盒子、背备胎、行李架) | 4.99 × 2.15 × 1.90 | `AutoPaintOlive` | 0.40 | 2.8 万 |
| `SKM_Car_Bug` / `BP_Car_Bug` | `vehicle_bug` | 甲壳虫(独立翼子板、圆灯、镀铬保险杠) | 4.11 × 1.78 × 1.51 | `AutoPaintCream` | 0.31 | 2.6 万 |

每款另有灯罩 `SM_Car_<Name>_Lamps`(槽名 `Head`/`Tail`)。骨骼：`root`、`Phys_Wheel_FL/FR/BL/BR`、`seat_driver`、`seat_passenger_N`(超跑 1 个乘客位，甲壳虫 3 个，其余 4 个)；生成时每款打印一行 `AUTOINFO`(尺寸、轴距、各骨骼位置)。物理盒在 `rig_physics.py`，蓝图参数(轮半径、前灯位置)在 `make_vehicle_actors.py`，五个蓝图都是从同一个私家车蓝图复制的。

**手感参数**(2026-12-19 按车型和几何定的，在 `make_vehicle_actors.py` 的 `car(...)`；进游戏试开后再调)：

| 车 | 质量 kg | 扭矩 / 最高转速 | 主减速比 / 升挡转速 / 换挡秒 | 风阻 / 下压力 | 重心偏移 cm(前后配重、重心高) | 转向角 | 抓地力 | 相机臂长 / 高 |
|---|---|---|---|---|---|---|---|---|
| 超跑 | 1450 | 750 / 8000 | 3.2 / 7200 / 0.15 | 0.30 / 0.8 | (-22, 0, -26)(42/58、0.45 m) | 34° | 3.6 | 560 / 40 |
| 行政轿车 | 1800 | 650 / 6000 | 3.08 / 5200 / 0.35 | 0.27 / 0.3 | (17, 0, -28)(52/48、0.55 m) | 38° | 3.0 | 620 / 55 |
| 溜背轿跑 | 1550 | 560 / 6500 | 3.2 / 5800 / 0.25 | 0.26 / 0.4 | (25, 0, -26)(55/45、0.53 m) | 38° | 3.2 | 600 / 50 |
| 越野车 | 2100 | 900 / 4800 | 3.9 / 3800 / 0.45 | 0.45 / 0.1 | (14, 0, -34)(50/50、0.75 m) | 36° | 2.6 | 680 / 90 |
| 甲壳虫 | 900 | 260 / 4500 | 3.6 / 3800 / 0.5 | 0.48 / 0.1 | (-12, 0, -32)(40/60、0.55 m) | 42° | 2.6 | 540 / 55 |

超跑的物理盒底面离地 0.30 m(2026-12-20 从 0.14 抬高，车库坡道上总卡住)，比看到的车身(离地 0.10 m)高，矮的东西会从车底穿过去。

第一视角(`first_person`)：相机在座位骨骼 `seat_driver` 往上 57~70cm、往前 6cm(超跑车顶最低取 57，轿车/甲壳虫 62~64，越野 70)，卡车往上 78、往前 20，公交往上 78、往后 5，渔船往上 75，快艇往上 85(2026-12-29 按要求抬高 10cm)，飞机往上 35(整体缩到 0.7 倍，再高就冒出风挡，用户要求过两次往下)；私家车和卡车 2026-12-20 按用户要求往前挪过，截图确认相机还在挡风玻璃后面；高度是按截图调到车顶内衬不挡太多视线的(见 `Source/Forever/Element/VehicleElement.md`"第一视角")。飞机仪表盘一组(遮光罩、仪表板和屏幕、驾驶盘)由 `fam_craft.py` 的 `PL_DASH_DZ` 整体下移。车窗玻璃 `VehicleGlass` 2026-12-29 再调透明：`c4d2d6`/正面不透明度 0.06、斜视光泽项 0.65(原来 0.10/0.85)；参数在 `mats_auto.py`(`mats_craft.py`/`mats_truck.py` 同值)，`M_Glass` 用 `Opacity`/`GlancingOpacity` 两个标量乘菲涅尔。

迎风面宽高按车身实际尺寸填。重心偏移相对物理盒中心：Z 把重心从盒中心降到真实车的重心高度，X 按发动机位置(前置/中置/后置)换算到前后配重。降挡转速 = 升挡 × 0.45。模板原值：1500 kg、500 / 5730、3.08 / 4500 / 0.4、0.3 / 0.3、(0, 0, -20)、40°、3、600 / 50。悬挂和驱动轮五款相同(后驱)：Chaos 里这两样跟着轮子类走，按车改会改到所有车(见 `Source/Forever/Element/VehicleElement.md`)。

- **做法**：粗控制笼 + 细分曲面两级，折痕权重控制棱线软硬。控制笼是格点表面 (i 站位, j 横向列, k 高度层)：下车体是 Kt+1 条环绕全车的层线(每条给侧视高度曲线和俯视半宽曲线)，座舱是顶面上一块往上拔两层，轮拱是侧面挖掉的一块、洞口格点摆在圆上。每个笼面带标签，细分后按标签加工：钣金缝(沿边界内收一圈 4.5 毫米细条换黑)、玻璃黑边/镀铬窗框、格栅和进气口内凹、轮罩、灯罩(灯位的面缩进后抬 6 毫米单独成件)。车身外皮是一张连通网格。
- **加一款车**：在文件末尾照着写一份参数(`levels`/`cap`/`green`/`rules`/`creases`/`seats`)，加进 `SPECS`。参数含义见 `EXEC` 上面的注释；特殊部件(圆灯、翼子板、备胎、行李架)写成 `extra` 函数，参考 `offroad_extra`、`bug_extra`。然后照上表补 `rig_physics.py`、`make_vehicle_actors.py` 和一个 mod(照 `Source/Basic/traffic/vehicle_bug.*`)。
- **调外形**：`..\bpy_env\Scripts\python.exe auto_sheet.py <Name> <输出目录>`，一次出六视图拼图(约 20 秒)。黑车看不清形体时加 `AUTO_PAINT=AutoPaintSilver`。
- **重新生成**：`..\bpy_env\Scripts\python.exe make_props.py <输出目录> --family fam_auto`，然后按上面“步骤”跑 `import_props.py`、`import_rigs.py`、`make_vehicle_actors.py`(`VEHICLE_ONLY=BP_Car_Super,...`)。
- 叠层检查 `coplanar.py -- fam_auto` 通过(0 处)。

### 已知限制

- 内饰很粗(方块座椅、仪表台、方向盘、门板)，只保证隔着玻璃看不穿帮。
- 车灯形状跟着控制笼的格子走，只能是带圆角的四边形(越野车和甲壳虫的圆灯是单独的旋转体)。
- 超跑的侧进气口是一块内凹的矩形，没有做导流片；格栅是内凹面加横条/竖条，没有网纹。
- Blender 预览里玻璃和深色车漆上的白斑是预览材质的高光，不是模型问题。
