# Tools/Internal/Props：道具网格

不是家具、但同样程序建模的网格：住宅园区围栏、红绿灯、建筑的楼梯/坡道/电梯轿厢。复用 `Tools/Internal/Furniture` 的 bpy 建模库（`flib.py`）、贴图和材质表（`materials.py`），按类别导到各自的文件夹。

## 文件

| 文件 | 作用 |
|---|---|
| `props.py` | 登记表：`@prop(名字, 类别, unit=..., complex_collision=...)`；类别决定导到哪、用哪个主材质 |
| `fam_fence.py` | 住宅园区围栏 `SM_Fence_Residence`（`/Game/Asset/Zone/Mesh`） |
| `fam_traffic.py` | 红绿灯框架和红黄绿三个灯片（`/Game/Asset/Roadnet/Traffic`） |
| `fam_parts.py` | 楼梯（折返 5 种 × 3 档级数、直跑 3 种 × 3 档）、坡道 2 种、轿厢 4 种（`/Game/Asset/Building/Mesh`） |
| `make_props.py` | 生成 glb 和 `props.json`（bpy 虚拟环境里跑） |
| `import_props.py` | 导入 UE：主材质、材质实例、网格、碰撞 |

## 步骤

1. 网格：`set FURN_TEX=C:/Workspace/furn_work/Texture`，`C:\Workspace\bpy_env\Scripts\python.exe make_props.py <输出目录> [--only 名字或前缀] [--family fam_parts] [--preview <目录>]`。
2. 导入：关掉编辑器，`set PROPS_DIR=<输出目录>`，用 UE 命令行跑 `import_props.py`（命令在文件头），最后一行 `done ok` 才算成功。只导几件用 `PROPS_ONLY`。

## 约定

- **园区围栏**：一段长 2 米沿 +X，原点在段中心地面，两端各半根砖柱（相邻两段拼成一根）。砖和压顶直接用建筑的 `BrickRed`、`Coping`（世界坐标铺贴，段与段之间砖缝接得上）。
- **红绿灯**：真实尺寸，四个网格共用灯杆底部中心为原点，灯片朝 -X。灯片材质 `M_TrafficLamp`：发光 = `LampColor` × lerp(`OffIntensity`, `OnIntensity`, 逐实例数据 0)，代码见 `Source/Forever/Element/TrafficLightElement.cpp`。灯片不开 Nanite。
- **建筑部件**：按真实参考尺寸建模（折返楼梯 4×6 米、直跑楼梯 4×6/8/10 米、坡道 8×12 米、轿厢 2.6~3.6 米见方，层高按级数档 4/5.5/8.5 米），烘完遮蔽再缩成边长 1 米的单位方块（UE 里边长 100，x,y∈[-50,50]，z∈[0,100]）。建模坐标 +Y 是开口，对应 UE 的 -Y。宽和长必须铺满；高度方向允许超出（栏杆伸进上一层），轿厢只占下面一截。
  - 运行时按 layout 矩形和层高非均匀缩放，所以部件用 `M_BuildingPart`：贴图坐标 = 局部位置 × 各轴物体缩放，按局部法线主轴三向投影。拉伸不变形，轿厢移动时贴图也不滑。玻璃仍用家具的 `M_FurnitureGlass`。
  - 楼梯每级一块碰撞盒（非均匀缩放下只能用不旋转的盒子）；坡道和轿厢用复杂碰撞当简单碰撞，Nanite 回退网格保留全部三角形。
  - 级数档和各建筑选哪种见 `Source/Basic/map/building_style.md` 的 `ApplyParts`。
- 命令行建的材质要勾"用于实例化网格"和"Nanite"（导入脚本已经设了）。
