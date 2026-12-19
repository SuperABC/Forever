# Tools/Internal/Props：道具网格

不是家具、但同样程序建模的网格：住宅园区围栏、红绿灯、建筑的楼梯/坡道/电梯轿厢。复用 `Tools/Internal/Furniture` 的 bpy 建模库（`flib.py`）、贴图和材质表（`materials.py`），按类别导到各自的文件夹。

## 文件

| 文件 | 作用 |
|---|---|
| `props.py`、`kinds.py` | 登记表：`@prop(名字, 类别, unit=..., keep_origin=..., nanite=..., complex_collision=...)`；`kinds.py` 是不依赖 bpy 的类别表（类别决定导到哪个目录、用哪个主材质、是不是骨骼网格），还有 `glass()`/`glow()` 登记半透明玻璃和发光材质 |
| `fam_fence.py` | 住宅园区围栏 `SM_Fence_Residence`（`/Game/Asset/Zone/Mesh`） |
| `fam_traffic.py` | 红绿灯框架和红黄绿三个灯片（`/Game/Asset/Roadnet/Traffic`） |
| `fam_parts.py` | 楼梯（折返 5 种 × 3 档级数、直跑 3 种 × 3 档）、坡道 2 种、轿厢 4 种（`/Game/Asset/Building/Mesh`） |
| `fam_door.py` | 门 7 扇（骨骼网格，`/Game/Asset/Door`），见 `Source/Basic/map/door_style.md` |
| `fam_window.py` | 窗 8 种（`/Game/Asset/Window`），见 `Source/Basic/map/window_style.md` |
| `fam_plant.py` | 行道树、观赏树、作物、草共 16 种（`/Game/Asset/Vegetation`），见 `Source/Basic/map/plant_style.md` |
| `fam_weapon.py` | 手枪、步枪、霰弹枪、狙击枪、相机、手雷、烟雾弹（`/Game/Asset/Weapon`）；火箭筒和火箭弹归 Sample mod（`/Sample/Model`） |
| `fam_item.py` | 物品掉落模型 11 件（`/Game/Asset/Item`） |
| `fam_car.py`、`fam_truck.py`、`fam_craft.py` | 私家车 3 款、卡车 5 款和公交、飞机/渔船/快艇/火车车厢（骨骼网格和灯罩网格，`/Game/Asset/Vehicle`） |
| `fam_infra.py` | 铁轨 4 种、路灯、园区步道/车行道/门卫亭/道闸 |
| `fam_tank.py`、`fam_landmark.py` | Sample mod 的坦克和教堂（`/Sample/Model`） |
| `mats_*.py` | 各家族自己要的材质（颜色、玻璃、发光），`make_props.py` 和导入脚本都会自动读 |
| `coplanar.py` | 查叠层：找不同部件之间同向、离得近、互相盖住的面（会闪烁），bpy 虚拟环境里跑：`TH=<门槛米> ONLY=<名字,...> ..\bpy_env\Scripts\python.exe coplanar.py -- <fam模块...>` |
| `make_props.py` | 生成 glb 和 `props.json`（bpy 虚拟环境里跑）。骨骼网格在 `props.json` 里带骨骼位置、每根骨骼上部件的包围盒和插槽 |
| `import_props.py` | 导入 UE：主材质、材质实例、静态网格、碰撞、插槽（跳过骨骼网格） |
| `import_rigs.py` | 导入骨骼网格：骨架、物理资产（门：门扇跟随动画的盒 + 固定部分；载具：`rig_physics.py` 里的车身盒）、材质槽 |
| `make_vehicle_actors.py` | 给载具骨骼网格建载具蓝图（`/Game/Asset/Vehicle/Actor`）：复制同类蓝图，换网格、轮半径、灯罩和前灯位置 |
| `make_lamp_actor.py` | 路灯蓝图 `/Game/Asset/Roadnet/Lamp/BP_StreetLamp` |
| `make_cow.py`、`import_cow.py` | 奶牛：建模、蒙皮、5 段原地循环动画，导入成骨骼网格和动画序列（`/Game/Asset/Animal/Cow`） |

## 步骤

1. 网格：贴图目录`FURN_TEX`默认`Tools/Internal/Furniture/Texture`，`..\bpy_env\Scripts\python.exe make_props.py <输出目录> [--only 名字或前缀] [--family fam_parts] [--preview <目录>]`。
2. 导入：关掉编辑器，`set PROPS_DIR=<输出目录>`，用 UE 命令行跑 `import_props.py`（命令在文件头），最后一行 `done ok` 才算成功。只导几件用 `PROPS_ONLY`。

3. 骨骼网格（门、载具）：先跑 `import_props.py`（建材质，顺带导入同一批里的静态网格），再同样设 `PROPS_DIR` 跑 `import_rigs.py`。载具接着跑 `make_vehicle_actors.py`。
4. Sample mod 的类别（`sample_static`、`sample_vehicle`，路径以 `/Sample` 开头）：加环境变量 `PROPS_PROJECT=sample`，仍在主工程的编辑器里跑，脚本把 Sample 插件的内容目录挂成 `/Sample`；主材质、贴图、车灯材质在插件里另放一份（mod 的资产不能硬引用主程序的 `/Game` 资产）。

## 约定

- **不许叠层**：同一朝向、离得很近又互相重叠的面不允许出现（贴片、垫板、贴花式的薄片都算），细节用凸起的实体、凹槽或把面分段换材质来做。
- **骨骼网格**：刚性蒙皮，每个面整块绑一根骨骼；骨骼只有平移没有旋转（载具轮子、门扇的动画都按骨骼自己的局部轴转）。建模坐标 +X 是正面/车头、+Y 是左，导入 UE 后 Y 取反。
- **载具**：骨骼 `root` + `Phys_Wheel_FL/FR/BL/BR`（飞机 `Phys_Wheel_Nose/L/R`、`Propeller_L/R`；船没有轮骨），座位是定位骨 `seat_driver`、`seat_passenger_N`；车灯是单独的静态网格 `SM_<名字>_Lamps`，槽名 `Head/Tail/Red/Green` 指到现成的 `/Game/Asset/Vehicle/Material/MI_VehicleLamp_*`。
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
