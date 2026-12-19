# 坦克(T-34-85)资产流程

> **2026-12-18：坦克换成了自己建的模型**，下载的 T-34-85 已经从插件里删掉。现在的流程(都在主工程的编辑器里无界面跑，脚本自己把插件目录挂成 `/Sample`)：
> 1. 建模：`Forever_UE/Tools/Internal/Props/fam_tank.py`(`make_props.py <输出目录> --family fam_tank`)，输出 `SKM_Tank_Medium.glb`、`SM_Tank_Medium_Lamps.glb`、`props.json` 和 `rig.json`(骨骼位置、轮子、三个碰撞盒，格式同下文)。骨骼名和层级沿用下文的约定(`turret`/`gun`/`muzzle`、`wheel_l_0..6`/`wheel_r_0..6`、`track_l_00..71`/`track_r_00..71`、`exhaust_l/r`)，另加 4 根座位定位骨。
> 2. 导入：环境变量 `PROPS_PROJECT=sample`、`PROPS_DIR=<输出目录>`，先跑 `import_props.py`(材质、贴图、灯罩网格)，再跑 `import_rigs.py`(骨骼网格 `/Sample/Model/Mesh/SKM_Tank_Medium` 和三盒体物理资产)。
> 3. 蓝图：环境变量 `TANK_RIG=<输出目录>/rig.json`，跑本目录的 `make_tank_blueprints.py`(坦克、轮子、炮弹蓝图和特效，仍放在 `/Sample/T-34-85/Actor`、`Effects`)。
>
> 下面第 1~7 步和 7.5 以前的内容讲的是怎么把下载的静态网格拼成带骨骼的整车，对应的脚本(`export_tank_parts.py`、`inspect_tank.py`、`match_tank_parts.py`、`make_tank_glb.py`、`import_tank.py`、`downsample_tank_textures.py`、`make_tank_physics.py`、`tank_geom.py`、`tank_texture_io.py`)现在没有输入了，留作参考；第 8 步(蓝图)和后面的操控、车灯、音效说明仍然有效，只是网格路径换成了上面的。火箭筒同理：`split_rpg7.py`、`import_rpg7.py` 是处理下载模型用的，现在发射器和火箭弹是 `fam_weapon.py` 建的 `SM_Weapon_Rpg`、`SM_Weapon_RpgRocket`。

Fab 上下载的 T-34-85 是纯静态网格(一个整车网格 + 40 多个零件 + 一张把零件排开展示的演示地图)。这里的脚本把它做成一个带骨骼的整车 `/Sample/T-34-85/Models/SK_T34`，并把贴图缩小。原始静态网格和演示地图已经删掉，只有 `Saved/TankRig/` 里留着导出的 FBX(不进 git)；要从头重做得重新从 Fab 下载。

## 步骤(迷你工程的编辑器要关着)

| 顺序 | 脚本 | 怎么跑 | 做什么 |
|---|---|---|---|
| 1 | `export_tank_parts.py` | `UnrealEditor-Cmd.exe Sample.uproject -ExecutePythonScript=<绝对路径> -unattended -stdout -FullStdOutLogOutput -nosplash` | 所有静态网格导出成 FBX，零件信息写到 `Saved/TankRig/parts.json`。只在原静态网格还在时能跑。 |
| 2 | `inspect_tank.py` | `python -X utf8` | 只读检查：连通块统计、履带是不是一块块独立的、UV 怎么铺。 |
| 3 | `match_tank_parts.py` | `python -X utf8`(约 10 分钟) | 在整车网格里找出每个零件的所有实例(位置/朝向/是否镜像)，写 `assembly.json`。演示地图里没有装配位置，只能这样反推。所有候选一起比，每个位置取匹配最好的零件和朝向。 |
| 4 | `make_tank_glb.py` | `python -X utf8` | 用零件按实例位置重新拼出整车，写 `SK_T34.glb`、`rig.json`(骨骼位置等)和两张预览图。 |
| 5 | `import_tank.py` | 同 1 | 导入成骨骼网格(已存在就原地重新导入)，材质槽指回 `/Sample/T-34-85/Materials`。 |
| 6 | `downsample_tank_textures.py` | `python -X utf8` | 贴图降采样(内部会调 `tank_texture_io.py` 两次)。 |
| 7 | `make_tank_physics.py` | 同 1，但 uproject 换成**主工程**的 `Forever_UE/Forever.uproject` | 建三盒体物理资产 `PA_T34` 并设给 `SK_T34`。要用主工程的 `ForeverTools` 模块(Python 改不了物理资产的碰撞体列表)，脚本自己把插件内容目录挂成 `/Sample`。 |

| 7.5 | `make_tank_sounds.py` | `python -X utf8` | 合成开炮声和爆炸声的 WAV，写到 `Saved/TankSound/`(第 8 步导入成资产)。 |
| 8 | `make_tank_blueprints.py` | 同 7(主工程) | 生成坦克、轮子、炮弹三个蓝图和排气烟、爆炸特效(`/Sample/T-34-85/Actor`、`Effects`)，并把 7.5 的 WAV 导入成 `/Sample/T-34-85/Sound`。要用主工程的类和 `ForeverTools`，脚本自己把插件内容目录挂成 `/Sample`。操控怎么设计的见 `Forever_Mod/Sample/Cpp/Sample/vehicle_tank.md`。 |

做完 8 之后跑迷你工程根目录的 `pak.bat`，打包版的游戏才用得上。

迷你工程没有 C++ 源码：1、5 这类只用引擎自带接口的脚本在迷你工程里跑(它加载的是主工程编好的 `Forever` 模块，先跑过 `update_forever_binaries.ps1` 或 `pak.bat`)；7、8 要主工程的编辑器工具，在主工程里跑。

`tank_geom.py` 是 2~4 共用的几何工具(读 FBX、连通块、Kabsch、线框预览)，FBX 解析复用 `Forever_UE/Tools/Internal/VehicleRig/fbxparse.py`。

## 新模型和原整车的差别

- **去掉天线**(零件 `SM_T34_Ex_10`)。
- **炮塔顶开着的舱盖盖上**(零件 `SM_T34_Hatch_2`，车长指挥塔的半圆盖)：保持铰链不动，把盖板法线转到炮塔顶板法线(取同一块顶板上关着的 `SM_T34_Hatch_1` 的法线)。盖向哪一侧核对过：铰链另一侧在盖板高度上有固定顶板，这一侧没有任何几何，是舱口。其余 5 个舱盖本来就是关着的。
- **主炮放平**：零件自带约 12.7° 仰角，绕耳轴转到水平当静止姿势。
- 零件对不上的零碎三角形(螺栓、铭牌，约 2000 个)从整车网格原样带过来；轮子用完整零件替换(整车里的轮子转角和零件不同，不影响)。
- **重叠几何的坑(2026-12-10)**：第一版配准"第一个得分过 80% 的就认"，车尾两个横着的油桶(`SM_T34_EX_13`，和 `EX_16` 外形几乎一样、近似旋转对称)只对上 83%，没对上的原三角形(油桶侧面的大面片)被当成零碎几何留下，和放上去的零件重叠，游戏里 z-fighting。现在两道防线：配准取最佳匹配(油桶 690/694)；拼装时没完全对上的零件，它包围盒里贴在它表面上的原三角形一律当重复丢掉(顺带清掉了炮塔内饰里 261 个原模型自带的重复三角形)。以后再看到 z-fighting 先查 `match_tank_parts.py` 输出里 `claimed/part_tris` 不满的实例。
- 内饰保留：车体内饰跟 `root`，炮塔内饰跟 `turret`。

## 骨骼(164 根，UE 坐标：x 前、y 右、z 上，厘米；车头朝 +x，地面 z=0)

- `root`
- `turret`(-36.6, 5.1, 162.6)：炮塔座圈中心，绕 z 转。子骨骼 `gun`(85.0, 8.4, 211.9)：耳轴，绕 y 俯仰。再下面 `muzzle`(456.0, 8.8, 211.9)：炮口。
- `exhaust_l` / `exhaust_r`：车尾两根排气管口，(-428.5, ∓71/91, 165.7)。
- `wheel_l_0..6` / `wheel_r_0..6`：每侧从前到后是诱导轮(半径 26.6)、5 个负重轮(43.9)、主动轮(34.7)。左 = -y。轴是骨骼局部 y。
- `track_l_00..71` / `track_r_00..71`：每块履带板一根。序号沿"前进时履带板运动的方向"递增(上面一段向前、绕过前轮向下、底下向后)，00 在上面一段正中。

精确数值在 `Saved/TankRig/rig.json`，蓝图生成脚本读它。

## 碰撞(物理资产 `PA_T34`)

三个盒体，尺寸由 `make_tank_glb.py` 按几何算出来写在 `rig.json` 的 `collision` 里(模型坐标、轴对齐)：

| 骨骼 | 范围 | 中心 / 半长 | 类型 |
|---|---|---|---|
| `root` | 车体，含轮子和履带；底面抬到车底(z=29)，给悬挂留行程 | (-92.5, 4.5, 119.2) / (336.3, 168.9, 90.2) | 参与物理模拟 |
| `turret` | 炮塔骨骼上除主炮以外的几何 | (-78.2, 4.7, 232.8) / (175.8, 111.7, 77.3) | 跟随动画 |
| `gun` | 炮管：从炮塔前沿到炮口 | (276.8, 8.5, 219.0) / (179.2, 17.4, 17.0) | 跟随动画 |

"跟随动画"的两个盒体不参与物理模拟：蓝图用 `SetBoneTransform` 转炮塔、俯仰炮管时，盒体每帧跟着骨骼走。三个盒体之间互不碰撞。它们挡得住射线、弹射物、物理物体，也会把人推开，但不会被墙之类的静态场景挡住(炮管能穿进墙里，车体不能)。

## 履带动画

履带每侧 72 块板，两种板型交替，所以同型的板隔一块才重复。动画是"每块板向后数第 2 块的位置插值"：相位走到 1 时每块板正好到了下下块的位置，画面和相位 0 完全一样，可以无限循环。主程序接口是 `SetBoneChainPhase(前缀, 相位, 步长=2)`。

履带板骨骼带旋转：同型的板在各自骨骼的局部坐标里形状相同，插值骨骼变换就等于把板搬过去。拐弯处的板在原模型里被略微压弯过(不是严格的刚体复制)，骨骼朝向取的是最佳刚体拟合，循环接头处会有毫米级的跳动，行驶中看不出来。UV 滚动行不通：各板共用同一块贴图区域。

## 贴图

原贴图 29 张全是 4096×4096，uasset 里存无损原图，共 362MB。现在外观 4 套(Hull/Turret/Track/Detail)是 2048，内饰 3 套(名字带 `_In_`)是 1024，共 78MB。改 `downsample_tank_textures.py` 顶部的 `EXTERIOR_SIZE`/`INTERIOR_SIZE` 再跑可以继续缩小；只能越缩越小，原图不保留。

## 已知限制

- 舱盖盖上是按几何推算的，可能有几厘米缝隙或穿插，没有在编辑器里目检过。
- 炮塔和炮管的碰撞是运动学的：不会被静态场景挡住，也不计入整车质量。
- 骨骼网格资产约 40MB(19.7 万三角形，没有 LOD)。
