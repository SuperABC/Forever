# 载具制作流程（静态网格 → 可驾驶 Chaos 载具）

> 2026-12-18：工程里的第三方载具已全部换成自己建的模型(`Tools/Internal/Props` 的 `fam_auto.py`(私家车，2026-12-19 替换了 `fam_car.py`)、`fam_truck.py`、`fam_craft.py` + `import_rigs.py` + `make_vehicle_actors.py`)。这套工具是给下载来的模型补骨骼用的，现在工程里没有它的输入了，留作以后再接第三方模型时参考；文中的 `/Game/3rdParty/...` 路径都已不存在。

把一个**静态网格**载具模型（轮子和车身在同一个网格里）做成能被操控、轮子会转的载具。公交（PAZ_652）、货车（ZIL-130）、三款私家车（Cars_for_Arcade_Demolition_Racing_Games、Cicada、Generic_Sedan_Car）都是这么做的，以后新载具照这个流程。
自带骨骼但骨架不符合约定(`root` + `Phys_Wheel_FL/FR/BL/BR`)的模型(比如 Sketchfab 导出的整棵节点树)也走这个流程：导出骨骼网格体的 FBX，用 `--wheel-bones` 按蒙皮认轮子，重做骨架。

## 总览

```
静态网格(UE)  --导出FBX-->  make_vehicle_glb.py  --生成带权重GLB-->  导入成骨骼网格体
   --> 物理资产 --> 载具蓝图(继承AVehicleElement) --> Basic里注册VehicleMod --> config/停车位
```

整个过程**不需要 Blender，也不需要手刷权重**：轮子靠材质和连通性自动识别，由脚本写权重。

## 前置条件（模型要满足）

- 轮胎和轮毂用**不同材质**，且轮胎材质只用在轮胎上（干净的几个轮子）。
- 车头有可区分的材质（散热格栅、前大灯），用来自动判断车头朝向。
- 有几个轮子都行：脚本固定输出 4 根轮骨 `Phys_Wheel_FL/FR/BL/BR`，要求前后各一根轴；后桥双胎会合并成一根骨骼（骨骼放在两胎中间）。
- 备胎如果也用轮胎材质，脚本按“离地”识别并留在 root 上不转。

## 一、导出 FBX（UE 里）

输出日志底部切到 **Python** 模式，执行（改资产路径和文件名）：

```python
import unreal; t=unreal.AssetExportTask(); t.object=unreal.load_asset('/Game/3rdParty/XXX/StaticMeshes/Car'); t.filename='C:/Users/13630/xxx_export.fbx'; t.automated=True; t.prompt=False; t.replace_identical=True; unreal.Exporter.run_asset_export_task(t)
```

## 二、生成带权重的 GLB（本目录脚本）

```bash
python Tools/Internal/VehicleRig/make_vehicle_glb.py <export.fbx> <out.glb> --mesh <网格名> --hub-mat <轮毂材质> --tire-mat <轮胎材质> --front-mats <车头材质,逗号分隔> [--drop-in-wheel <材质,...>] [--forward auto|+X|-X|+Y|-Y] [--no-recenter]
```

| 参数 | 含义 |
|---|---|
| `--mesh` | FBX 里网格（Geometry）的名字，和 UE 里静态网格资产同名（`Car`、`zil_130_body_lowpoly`） |
| `--hub-mat` / `--tire-mat` | 轮毂 / 轮胎材质名（UE 材质槽名） |
| `--front-mats` | 车头一侧才有的材质，用来判断车头朝向 |
| `--drop-in-wheel` | 落进轮子圆柱范围内的这些材质的面**直接删除**（比如轮拱内衬片被误当成轮子时用） |
| `--forward` | 默认 `auto`；自动判断错了才手填（UE 坐标下车头方向） |
| `--no-recenter` | 不重新定原点/朝向，保持 UE 里的坐标 |
| `--wheel-bones` | 源模型是**骨骼网格体**时用：4 个轮子骨骼名(逗号分隔，顺序无关)，蒙皮到该骨骼或其子骨骼的面就是这个轮子；给了就不再按 `--hub-mat`/`--tire-mat` 认轮子(轮胎和车身同材质时只能这样) |
| `--drop-mats` | 这些材质的面全部删除(比如模型自带的地面阴影片)，包围盒/原点也不算它们 |
| `--straighten-front` | 模型里前轮是打方向的状态：按轮胎最窄的投影方向算出转角，把前轮里的面(轮胎、轮毂、刹车盘等，按顶点连通块整块取舍)绕轮心竖直轴转回正向 |
| `--whole-parts` | 挂轮子还是车身按顶点连通块整块决定(块里过半的面在轮子里才整块挂上)，免得弹簧、轮拱这类零件被拆成两半、一半跟着轮子转。新车都建议带上 |
| `--body-lift` | 抬高底盘：车身（root 上的面）相对轮子整体上移，单位是**轮子直径的倍数**（前后轮直径取平均），如 `0.25`。轮子和轮骨不动。物理资产的 Box 要跟着上移同样的高度（脚本会打印厘米数），`Tools/Internal/VehicleRig/reimport_vehicle.py` 会一起改 |

脚本做的事：

1. 解析二进制 FBX（`fbxparse.py`），读顶点、三角形、材质分组。
2. 轮胎/轮毂材质的面按顶点位置做**连通分块**，每个轮子一块。
3. 直径大于最大值 0.7 倍的轮胎候选里，底部离地低于 0.15 倍直径的是触地轮，其余是备胎（留 root）。
4. 触地轮胎按 x 分成前后两轴、按 y 分左右（车头 +X 时左 = -Y），归到四根骨骼；后桥双胎共用一根，骨骼放在均值位置。
5. 轮毂等小块归最近的轮子；距离超过 0.8 倍轮径的留 root（比如车头灯旁的同材质件）。
6. 其他材质的面落在轮子圆柱里（半径 0.92 倍、y 方向在轮宽内）也归该轮，除非在 `--drop-in-wheel` 里。
7. 车头朝向由 `--front-mats` 材质重心偏移判断，整车旋转成车头 +X，x/y 居中，地面 z=0。
8. 写出 GLB：`root` + 4 根轮骨，每个面只受一根骨骼 100% 权重。

脚本会打印：识别到的轮子数、各骨骼位置和半径、每根骨骼的面数、车身包围盒。**先读这些输出再继续**，要核对：

- `tires: 4 on ground`（或有备胎时的 `N off ground`）；
- 骨骼位置对称、半径合理；
- `tris per bone` 里四个轮子面数接近；
- 脚本打印的轮子相关小块清单里，没有明显不是轮子的东西被归进去（否则用 `--drop-in-wheel` 删或调整）。

坐标约定：UE 里 (x, y, z) 写进 GLB 时为 `(x, z, y)/100`，导入 UE 后还原。骨骼 Z = 轮子半径，原点在车身中心的地面。

## 三~五一次做完：`create_vehicle.py`（不用开编辑器）

下面三、四、五节的手工步骤可以用 `create_vehicle.py` 一次做完：导入 GLB、骨架改名、材质槽按槽名指回原材质目录里的同名材质、复制模板车(默认轿车 `BP_VehicleElement`)的物理资产并按新车尺寸改 Box、复制模板蓝图只换骨骼网格体和 `Wheel Radius`。复制出来的蓝图父类仍是 `VehicleElement`，质量、扭矩、重心偏移、相机、轮子类全部和模板一样(要"除了外观都一样"就用这个)。用法和环境变量见脚本头部；关掉编辑器后：

```powershell
$env:VEHICLE_GLB = "C:/Users/13630/generic_sedan_skinned.glb"
$env:VEHICLE_SKM = "/Game/3rdParty/Generic_Sedan_Car/generic_sedan_car/SkeletalMeshes/SKM_GenericSedan"
$env:VEHICLE_MATERIAL_DIR = "/Game/3rdParty/Generic_Sedan_Car/generic_sedan_car/Materials"
$env:VEHICLE_BP = "/Game/3rdParty/Generic_Sedan_Car/Actor/BP_GenericSedanElement"
$env:VEHICLE_WHEEL_RADIUS = "34.4"
& "C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Workspace\UE5\Projects\Forever\Forever_UE\Forever.uproject" -ExecutePythonScript="C:/Workspace/UE5/Projects/Forever/Forever_UE/Tools/Internal/VehicleRig/create_vehicle.py" -unattended -stdout -FullStdOutLogOutput -nosplash
```

日志里搜 `VEHICLECREATE`，最后一行 `done ok` 才算成功；目标资产已存在会直接失败(不覆盖)。物理 Box 默认按模板车的比例换算(底面高度按轮子半径、顶面按车顶留空)，要别的值设 `VEHICLE_BOX_BOTTOM_Z`/`VEHICLE_BOX_TOP_Z`。模型自带的用不上的资产(原骨骼网格体、动画、阴影片材质)确认没被引用后手动删掉。

## 三、导入 GLB 为骨骼网格体（UE 里）

1. 把 GLB 拖进内容浏览器，对话框设置：
   - 「骨骼网格体」页签：**骨架一项清空**（不要沿用已有骨架，否则骨骼对不上），强制类型选**骨骼网格体**。
   - 材质：Interchange 里 Material Import 选 **Do Not Import**（该项在 GLTF Assets Pipeline 下，找不到就跳过，导入后手动指）。
2. 导入后检查材质槽，**没对上的手动指回原材质**（槽名就是原材质名）。
3. 骨骼编辑器检查：骨骼树是 `root` 下挂 `Phys_Wheel_FL/FR/BL/BR`；逐根点中轮骨按 **E**，拖 **Y 轴（绿）**，对应轮子应绕车轴原地滚动，车身、其他轮子不动；四个轮位都试一次。
   - 骨骼局部坐标 Y 是车轴、Z 是转向轴（`UVehicleWheelAnimInstance` 按这个约定叠加滚动/转向旋转）。

## 四、物理资产（UE 里）

1. 右键骨骼网格体 → 创建 → Physics Asset，默认选项。
2. 打开后**删掉四个轮骨上的刚体**，只保留 `root` 上**一个 Box**：尺寸取脚本输出的车身包围盒（长×宽×高），中心大约在 Z = 高度的一半；Query and Physics。
3. 底盘高度由 Box 底面、轮子半径、悬挂行程共同决定；Box 底面不要低于车身。

## 五、载具蓝图（UE 里）

右键 → 蓝图类 → 父类 **`VehicleElement`**（`AVehicleElement`）。基类已经配好 CarMesh、VehicleMovement、4 个轮子的 WheelClass（前/前/后/后）、CameraBoom、FollowCamera、轮子动画实例、输入，**只填车型特有的值**：

| 位置 | 设置 |
|---|---|
| CarMesh → Skeletal Mesh Asset | 新骨骼网格体 |
| CarMesh → Physics Asset | 新物理资产（骨骼网格体本身关联了就留空） |
| VehicleMovement → Wheel Setups | 4 项只改 **Bone Name**：0 `Phys_Wheel_FL` / 1 `Phys_Wheel_FR` / 2 `Phys_Wheel_BL` / 3 `Phys_Wheel_BR`。**不要增删、不要改顺序，不用改 Wheel Class** |
| VehicleMovement → Mass | 按车重（货车 4000，轿车用默认即可） |
| VehicleMovement → Engine Setup → Max Torque | 基类默认 500（按轿车调）；重车往上加，货车 1800 |
| Class Defaults → Wheels → **Wheel Radius** | 轮子半径，取脚本输出的半径（前后不同取平均）；0 = 沿用默认 35 |
| Class Defaults → Mass → **Center Of Mass Offset** | 重心偏移（车身局部）；高车 Z 取负下移防侧翻，公交 `(0,0,-60)`；全 0 = 不动 |
| Class Defaults → Line → **Line Controller Class** | 这种车跑线路时用的控制器，每种载具选自己的；公交选 `BusController`。留空 = 线路上的这种车不切物理、也不能"按线路运行"（轿车、货车留空） |
| 组件 Lamps / SpotLight + 事件 SetLightBrightness | 车灯：见下面"车灯"；规则见 `Source/Forever/Element/VehicleElement.md`"车灯" |
| CameraBoom | Z 偏移按车高调（轿车 100、货车 130）、Target Arm Length（货车 800） |

`Wheel Radius` 和 `Center Of Mass Offset` 在基类 `BeginPlay` 里应用（用 `SetWheelRadius` 按轮位覆盖，不用为每种车型建轮子蓝图子类）。基类里没有任何车型特判。

父类要**直接**选 `VehicleElement`，不要从别的载具蓝图派生：子蓝图会继承父蓝图上填的所有值（轮骨名、`Line Controller Class` 等），以后在父蓝图上调任何值都会连带影响它。

### 车灯

主程序只在亮度变化时调载具蓝图的 `SetLightBrightness(Brightness, Kinematic)` 事件(夜里且车在用 = 1，否则 0；远处的线路车 Kinematic = true)，灯怎么亮全在蓝图里，和路灯一样。现有载具蓝图里的灯是这样搭的：

- 组件 `Lamps`：灯罩静态网格，挂 `CarMesh`，无碰撞、不投影。网格按用途分槽，材质 `/Game/Asset/Basic/Vehicle/Material/MI_VehicleLamp_<Head|Tail|Red|Green>`，自发光 = 颜色 × 强度 × 自定义图元数据第 0 位。
- 组件 `SpotLight`(前大灯/着陆灯/探照灯)：挂 `CarMesh`，默认隐藏、不投影。
- 事件图：`SetLightBrightness` → `Lamps.SetCustomPrimitiveDataFloat(0, Brightness)` → 每个 SpotLight `SetVisibility(Brightness > 0 且 不是 Kinematic)`。没有刹车灯。
- 只给网格的线路车(火车，mod 没给蓝图，主程序拼车，不调事件)：灯罩面直接做在那个网格里，用常亮的 `MI_VehicleLamp_<槽>Always`，白天环境亮看不出来，晚上显出来。

车灯材质(全项目一份，改了才重跑)：`make_lamp_material.py`(建 `M_VehicleLamp` 和它的材质实例，运行方法见脚本开头)。灯罩网格和蓝图配置由 `Tools/Internal/Props` 负责：自建模型直接出 `SM_*_Lamps`，`make_vehicle_actors.py` 换蓝图里的灯罩网格和前灯位置，`Props/set_vehicle_lights.py` 调光源半径。
