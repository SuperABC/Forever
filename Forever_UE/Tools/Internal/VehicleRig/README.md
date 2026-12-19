# 载具制作流程（静态网格 → 可驾驶 Chaos 载具）

> 2026-12-18：工程里的第三方载具已全部换成自己建的模型(`Tools/Internal/Props` 的 `fam_auto.py`(私家车，2026-12-19 替换了 `fam_car.py`)、`fam_truck.py`、`fam_craft.py` + `import_rigs.py` + `make_vehicle_actors.py`)。这套工具是给下载来的模型补骨骼、拆灯罩用的，现在工程里没有它的输入了，留作以后再接第三方模型时参考；文中的 `/Game/3rdParty/...` 路径都已不存在。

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
| 组件 Lamps / SpotLight + 事件 SetLightBrightness | 车灯：不手搭，用下面的车灯流程生成；规则见 `Source/Forever/Element/VehicleElement.md`"车灯" |
| CameraBoom | Z 偏移按车高调（轿车 100、货车 130）、Target Arm Length（货车 800） |

`Wheel Radius` 和 `Center Of Mass Offset` 在基类 `BeginPlay` 里应用（用 `SetWheelRadius` 按轮位覆盖，不用为每种车型建轮子蓝图子类）。基类里没有任何车型特判。

父类要**直接**选 `VehicleElement`，不要从别的载具蓝图派生：子蓝图会继承父蓝图上填的所有值（轮骨名、`Line Controller Class` 等），以后在父蓝图上调任何值都会连带影响它。

### 车灯（不用开编辑器，2026-12-13）

主程序只在亮度变化时调载具蓝图的 `SetLightBrightness(Brightness, Kinematic)` 事件(夜里且车在用 = 1，否则 0；远处的线路车 Kinematic = true)，灯怎么亮全在蓝图里，和路灯一样。现有载具蓝图里的灯由下面的流程生成：

- 组件 `Lamps`：灯罩静态网格，挂 `CarMesh`，无碰撞、不投影。网格是**从原模型里拆出来的灯罩面**(复制一份沿法线外推 0.5cm)，按用途分槽，材质 `/Game/Asset/Vehicle/Material/MI_VehicleLamp_<Head|Tail|Red|Green>`，自发光 = 颜色 × 强度 × 自定义图元数据第 0 位。
- 组件 `SpotLight`(前大灯/着陆灯/探照灯)：挂 `CarMesh`，默认隐藏、不投影。
- 事件图：`SetLightBrightness` → `Lamps.SetCustomPrimitiveDataFloat(0, Brightness)` → 每个 SpotLight `SetVisibility(Brightness > 0 且 不是 Kinematic)`。没有刹车灯。
- 只给网格的线路车(火车，mod 没给蓝图，主程序拼车，不调事件)：灯罩面直接并进那个网格，用常亮的 `MI_VehicleLamp_<槽>Always`，白天环境亮看不出来，晚上显出来。

每种车挑哪些面、真实光源放哪写在 `vehicle_lamps.py` 的 `VEHICLES` 表里(规则说明在那里和 `make_lamp_mesh.py` 的 `select`)。流程(第 1、3、4 步在 UE 里无界面跑，先关掉编辑器；日志前缀和 "done ok" 见各脚本开头)：

1. **车灯材质**(全项目一份，改了才重跑)：`make_lamp_material.py`。
2. **导出网格**：`export_vehicle_meshes.py` 把各车在 UE 里的网格导出成 `Saved/VehicleLamps/<key>.fbx`(顶点就是车身本地坐标)，表里 `textures` 的贴图也导出(火车的自发光贴图)。
3. **挑灯罩面**(普通 Python，依赖 Pillow)：`python make_lamp_mesh.py --explore <key> [--box=xmin,xmax,ymin,ymax,zmin,zmax]` 列材质和盒子里的零件，找灯在哪；写好规则后 `python make_lamp_mesh.py [key ...]` 生成 `Saved/VehicleLamps/<key>_lamps.json`。
4. **建网格、配蓝图**：`set_vehicle_lights.py`。蓝图的事件图整张清空重建(原来只有蓝图自带的三个占位事件；有别的节点会停下不覆盖)，可重复跑。只给网格的车把灯罩并进网格：已经并过(网格里有 `Lamp` 开头的槽)会停下，要重做先 `git checkout --` 恢复那个网格资产。
5. **坦克**(Sample mod)：第 4 步只建灯罩网格 `/Sample/T-34-85/Models/SM_T34_Lamps`，组件和事件在 `Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py` 里(它整张生成坦克的事件图)，接着在主工程里跑它；打包版要再跑 Sample 迷你工程的 `pak.bat`。

```powershell
& "C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Workspace\UE5\Projects\Forever\Forever_UE\Forever.uproject" -ExecutePythonScript="C:/Workspace/UE5/Projects/Forever/Forever_UE/Tools/Internal/VehicleRig/set_vehicle_lights.py" -unattended -stdout -FullStdOutLogOutput -nosplash
```

环境变量 `VEHICLE_LIGHTS_ONLY=key1,key2` 只处理这几种车(第 2、4 步都认)。

2026-12-13 各车挑的面：轿车/Cicada/Generic 按原灯罩材质(前后同一个材质的按 x 正负分)；货车前灯按材质，**模型没有尾灯**，在货箱后板下角各加了一块 18x10cm 的双面矩形(2026-12-12 用户同意过"没有的就在合适位置加上面片")；公交前灯按材质、尾灯是车尾两侧的灯具零件；飞机左翼尖红、右翼尖绿、垂尾后缘白，两盏着陆灯；船桅杆左右的灯板红/绿、桅顶白，一盏探照灯；坦克前装甲两个大灯朝前的那面，两盏前大灯；火车两端车头下方左右两条灯条(约 35x8cm，按模型自发光贴图挑)+上方左右各上下两个小方灯的镜片面(约 8x10cm，按朝向+块大小挑；2026-12-13 之前只按贴图挑，只挑到小方灯上一两个三角形，几乎看不见)，+X 端白、-X 端红。尾灯材质不带绿、强度从 80 降下来(带一点绿、亮度高时被色调映射成橙色)，具体强度用户在调。

## 六、在 Basic 里注册车型（C++）

照 `Source/Basic/traffic/` 里 `SedanArcadeVehicle`(`vehicle_sedan_arcade.*`)/`BusVehicle`/`TruckVehicle` 的写法：

1. 在 `Source/Basic/traffic/` 新建 `vehicle_xxx.h/.cpp/.md`(每个 mod 一组以 id 命名的文件，照 `vehicle_sedan_arcade.*` 写，记得加进 `Basic.vcxproj` 和 `.filters`)，里面是 `XxxVehicle : VehicleMod`：
   - `GetId()`（如 `vehicle_xxx`；id 可以是任意字符串，`<concept>_<name>` 只是习惯写法）、`GetCategory()`（种类，停车位按种类挑车型）、`GetType()`、`GetName()`（static 计数器 + id）。
   - `SetProperty()` 里填：`blueprintPath`（`/Game/.../BP_XxxElement.BP_XxxElement_C`）、`sizeX/Y/Z`（包围盒）、`milestoneNames`(`scriptModName` 不用填)（可驾驶的车复用 `vehicle_basic`，即靠近弹出"上车"）、`exitOffsetX/Y/Z`（下车点，车身局部坐标，Z 默认 100，站不下人会拒绝下车）、`drivable=true`。
2. `basic.cpp` 三处：依赖表里加 `{ XxxVehicle::GetId(), { kScriptEmpty } }`；`GetModVehicles` 的列表；`RegisterModVehicles` 里 `factory->RegisterVehicle(...)`。
3. `Resource/Config/config.json` 的 `vehicle_mods` 里加 `"vehicle_xxx"`。
4. 想让它在停车位刷出来：车位接受哪些种类由建筑 mod 在 `Layout()` 里用 `AssignParking(..., { 种类... })` 声明(如 `Source/Basic/map/building_industry_high.cpp`)；要开局就停着车，改用 `AssignParking(level, slot, spec)` 并把 `spec.stocked` 设为 true(如 `Source/Basic/map/building_port.cpp`)。`stocked` 的车位开局各预置一辆(种类里随机挑、再从该种类已启用的车型里随机挑，没有已启用车型就空着)；普通车位的车由市民/组织脚本的 `grant_vehicle` change 按人分配(`Dependence/story/change.md`)，目前脚本里只分配 `car`(每个市民)和 `truck`(汉堡厂、仓储公司)两个种类，别的种类要自己在脚本里发。
5. `build.bat` 全量编译（Basic 是运行时 DLL）。重启编辑器。

## 七、测试

1. 重启编辑器，进游戏，到有停车位的建筑里找到这种车，试"上车"和下车位置。
2. 看：W/S 油门刹车、A/D 转向；前轮转向、四个轮子随车速滚动；轮胎陷不陷地、拖不拖底；转弯侧不侧翻；下车点站不站得下人。

## 改了脚本参数之后更新已有载具（不用开编辑器）

已经做好的载具要改网格（比如用 `--body-lift` 抬高底盘），重新生成 GLB 后用 `reimport_vehicle.py` 重新导入到原来的骨骼网格体上，骨架、材质槽、物理资产、蓝图引用都保留：

1. 重新生成 GLB，**覆盖原来导入用的那个文件**（骨骼网格体记着这个来源路径）。各车型当初的参数：
   - 轿车：`python make_vehicle_glb.py C:/Users/13630/car_export.fbx C:/Users/13630/car_skinned.glb --mesh Car --hub-mat Wheels --tire-mat Tyre --front-mats Grill,Light --drop-in-wheel Screens --body-lift 0.125`（不带 `--body-lift` 时和 2026-11-02 导入的原文件几何完全一致；2026-12-06 起抬高 0.125 倍轮径 = 9.1cm，免得坡道头尾拖底；试过 0.25 倍，太高）
   - Cicada(2026-12-12，源是原 Sketchfab 骨骼网格体导出的 FBX，那个骨骼网格体已删)：`python make_vehicle_glb.py C:/Users/13630/cicada_export.fbx C:/Users/13630/cicada_skinned.glb --mesh cicada_retro_cartoon_car --wheel-bones left_front_wheel,right_front_wheel,left_rear_wheel,right_rear_wheel --drop-mats CICADA_SHADOW --forward=-X --whole-parts --body-lift 0.1`（车头是 -X，车灯前后都有不能自动判断；抬高 0.1 倍轮径 = 5.8cm，车身离地和轿车差不多；轮子半径 28.9）
   - Generic(2026-12-12)：`python make_vehicle_glb.py C:/Users/13630/generic_sedan_export.fbx C:/Users/13630/generic_sedan_skinned.glb --mesh generic_sedan_car --hub-mat tire-low --tire-mat tire-low --forward=+Y --straighten-front --whole-parts`（前轮原来打了 26.5°；轮毂靠"落在轮子圆柱里"挂上，所以 `--hub-mat` 也填轮胎材质；`Headlight_Metal` 不在车头，自动判断会反，要手填 `--forward=+Y`；轮子半径 34.4）
   - `--forward` 的值以 `-` 开头时要写成 `--forward=-X`，否则 argparse 把它当成另一个选项。
2. 关掉编辑器，设环境变量后跑：
   - `VEHICLE_SKM`=骨骼网格体资产路径（轿车 `/Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/StaticMeshes/SKM_Car`，Cicada `/Game/3rdParty/Cicada_-_Retro_Cartoon_Car/cicada_retro_cartoon_car/SkeletalMeshes/SKM_Cicada`，Generic `/Game/3rdParty/Generic_Sedan_Car/generic_sedan_car/SkeletalMeshes/SKM_GenericSedan`）
   - `VEHICLE_GLB`=新 GLB 的路径（不设 = 不重新导入网格，只改 Box）
   - `VEHICLE_BOX_CENTER_Z`=物理资产 root 上 Box 的中心 Z（绝对值，厘米；可选）。抬高底盘时 = 原中心 Z + 脚本打印的抬高厘米数（轿车 80 → 89.1）
   - `VEHICLE_BOX_SIZE_Z`=这个 Box 的 Z 向总高度（绝对值，厘米；可选）。只把底面收高 d、顶面不动 = 高度减 d、中心加 d/2（轿车 2026-12-06 在抬高底盘之后又把底面收高 5cm：中心 91.6、高度 115，底面离地 34.1）
   - `UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<reimport_vehicle.py绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`
3. 日志里搜 `VEHICLEREIMPORT`：`before`/`final` 两行对比包围盒、骨架、材质槽，最后一行是 `done ok` 才算成功。

抬高底盘只动车身的顶点，轮子和轮骨不动，所以 `Wheel Radius`、悬挂都不用改；重心会跟着 Box 升高，侧倾变大的话调蓝图的 `Center Of Mass Offset`。

## 常见问题

| 现象 | 原因 / 处理 |
|---|---|
| 轮子不转或整车跟着动 | 导入时骨架没清空，沿用了旧骨架；清空后重新导入 |
| 轮子绕偏心转 | 骨骼位置不在轮心：检查脚本输出的骨骼位置 |
| 轮胎陷进地里 | `Wheel Radius` 没填或填小了；已填还陷多半是悬挂被车重压缩（重车）。只改半径，悬挂行程仍读轮子类默认值 |
| 车一出生就散架/弹飞 | 物理资产 Box 尺寸/位置不对，或轮骨上还留着刚体 |
| 蓝图里看不到 `Wheel Radius` 等新变量 | 改了 C++ 头文件后要重启编辑器 |
| 改了 Basic 但游戏里没变 | Basic 是 DLL，要 `build.bat` 编译后重启编辑器 |
| 某个误识别成轮子的竖片/内衬 | 用 `--drop-in-wheel <材质>` 删掉后重新生成 |
| 轮子的小件（灯罩、饰片）也跟着转了 | 它和轮毂同材质、离轮子太近；调整模型材质，或看脚本输出里该块的位置再决定 |
| 直接把蓝图拖进关卡测试 | 能开：半径和重心在 `BeginPlay` 应用；但没有 `vehicle` 实例，脚本选项（上车/驾驶）和下车点不生效 |

## 已知局限

- 轮子半径只有一个值（前后桥半径不同时取平均）。
- 前轮最大转向角、悬挂行程读轮子类（`UVehicleWheelFront/Rear`）默认值，没法按车型改；真需要时仿照 `wheelRadius` 加蓝图变量按轮位覆盖。
- 固定 4 个轮子；飞机是单独的 `APlaneElement`（3 个轮子），见 `Element/PlaneElement.md`。
