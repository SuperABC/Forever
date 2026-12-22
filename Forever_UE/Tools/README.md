# Tools

本目录只放长期使用的主要工具；`Internal/` 里是项目内部用的生成脚本、资产处理流程和测试小程序(改了对应内容时重跑，或者以后同类工作照着用)。
一次性、已经用完的工具(DoorRig 门蒙皮权重修正、TrafficLight 红绿灯模型拆分)2026-12-09 删了，要看去 git 历史。

开发辅助工具索引。除特别说明外都**不在** `Source/Framework.sln` 里，不随 `build.bat` 编译，需要时单独构建。

链接了 Dependence/Core/Basic 的几个程序(JunctionTest、ModHost、ModWeb、RoadnetViz)在 Dependence 的头文件改过之后必须重编，否则里面的 mod 对象布局、虚函数表和新的 dll 对不上。最近一次四个一起重编是 2026-11-26(之后 Dependence 头文件再改过就又要重编)。ModWeb 的 `build_web.bat` 不要从 Git Bash 里启动：环境里带着 `MSYSTEM` 时 emsdk 会把 PATH 写成 `/c/...` 的形式，接着就报找不到 `em++`；从 cmd 或 PowerShell 启动。

## 主要工具(`Tools/`)

| 目录 | 用途 | 构建/运行 |
|---|---|---|
| MapEditor | 地形 + 路网 + 地块手工编辑器（地形字符串笔刷、高度/水、直线/曲线路、隧道/桥/爬升、T口/十字自动路口、城外连接点、地块），导出 `.terrain`/`.roadnet`，由 Basic 的 `terrain_file`/`roadnet_file` mod 读取；单个 HTML + three.js | 用 Chromium 系浏览器直接打开 `map_editor.html`；纯逻辑测试 `node tests/test_*.js`，详见其 README |
| LayoutEditor | `.layout`（`Resource/Layouts/`）可视化编辑器，平面 + three.js 3D 视图，单个 HTML | 用 Chromium 系浏览器直接打开 `layout_editor.html`（需要 File System Access API 才能原地保存） |
| MapEmbed | 把 `.terrain`/`.roadnet` 编码进 TerrainMod/RoadnetMod 的 C++ 源码(以 Basic 的 `terrain_file`/`roadnet_file` 为模板，数据内嵌，不读文件)，生成的 mod 和 `--path` 读文件的效果相同 | `python Tools/MapEmbed/embed_map.py terrain|roadnet <文件> --id <id> --class <类名> --name <显示名> --out <目录>`，详见其 README |
| TerrainMaterial | 生成统一地形材质`M_Terrain`(单个Custom HLSL节点)：`UnrealEditor-Cmd Forever.uproject -run=pythonscript -script=<绝对路径>\build_terrain_material.py -unattended -AllowCommandletRendering`，要先关编辑器；改`terrain_material.hlsl`或节点连接后重跑 | 见 `Tools/TerrainMaterial/README.md` |
| ModHost | 原生宿主：加载 mod DLL 单独运行 puzzle / 手机 app，可开窗口、可脚本化截图 | 见其 README（`ModHost.exe --list / --puzzle <id> --window / --phone ...`） |
| ModWeb | 把 puzzle/app 逻辑 + 手机外壳用 Emscripten 编成单个离线 html，拷到手机直接开 | 需先装 `.emsdk`（已被忽略），`build_web.bat` 产出 `dist\forever_mods.html` |
| ModSDK | 给拿不到主程序源码的 mod 作者用的蓝图 SDK：一个 UE 工程模板 + 主程序 `Forever` 模块预编译好的编辑器 dll，mod 作者用它做父类在主程序里的蓝图并打成 pak。`README.md` 是随 SDK 发出去的说明；设计和验证记录见 `Forever_Mod/README.md`"mod蓝图SDK" | 发布主程序时(或蓝图接口版本变了之后)：`powershell -ExecutionPolicy Bypass -File Tools\ModSDK\export_sdk.ps1`，输出到 `Saved\ModSDK`(约 10MB，不进 git) |

## 内部工具(`Tools/Internal/`)

命令里的路径都相对 `Forever_UE`。

| 目录 | 用途 | 构建/运行 |
|---|---|---|
| AvatarGen | 生成市民头像 PNG（按年龄段/性别），输出 `Resource/Avatars`（被 git 忽略，新机器需重新生成） | Node.js：`npm install` 后 `node generate.mjs`，详见其 README |
| DialogVoice | 给 `.script` 里的对话台词批量合成语音（Azure 神经音色，另有离线 dummy 后端），文件名带内容哈希、不变不重合成，回写每句的 `voice` 字段（保留注释和格式）；带变量的台词跳过并列出 | `python Tools/Internal/DialogVoice/dialog_voice.py <script或目录> --voices <voices.json> [--backend azure\|dummy] [--dry-run] [--prune]`，azure 读环境变量 `AZURE_SPEECH_KEY`/`AZURE_SPEECH_REGION`，详见其 README |
| SoundGen | `soundgen.py` 合成武器/投掷物等占位音效和雨/风/雪的环境音循环 WAV（numpy），再用 `import_sounds.py` 导入成 `/Game/Asset/Sound/*`；`voicegen.py` 合成占位对话语音（像说话的音高起伏，不是真人声），`--ogg` 用 ffmpeg 另存 OGG，生成的文件放进任一 `resource_paths` 目录即可给对话 `voice` 字段按文件名用（不用导入，见 `ForeverVoiceSubsystem.md`） | `python Tools/Internal/SoundGen/soundgen.py [输出目录]`；`python Tools/Internal/SoundGen/voicegen.py <输出目录> [--ogg]`（需要 ffmpeg 在 PATH 上） |
| Perf | 性能基线的运行和分析脚本：一键跑带画面的五个性能场景(干净基线/细分采集/堆栈采样)，汇总指标、解析 GPU 分段和慢帧统计树、分析游戏线程调用栈，另有无界面的资产审计 | `powershell Tools/Internal/Perf/run_all.ps1`，见 `Internal/Perf/README.md` 和仓库根目录 `OPTIMIZATION.md` |
| Building | 自制建筑材质的生成/导入，按结构给`.layout`打六面标签，从一楼模板生成室外布置用的占地和通路表 | `python Tools/Internal/Building/tag_layouts.py [--write]`等，见`Internal/Building/README.md` |
| Furniture | 全部家具、设备和室外摆件(278件)：bpy程序建模+程序生成贴图+导入脚本，见`Internal/Furniture/README.md` |
| Villa | 别墅(`building_residence_low`)的户型表：`make_villa_rooms.py`从`Resource/Layouts/preset_villa_<key>_f<n>.layout`读出每个single槽位的矩形和门窗洞，配上脚本里`KINDS`写的房间用途(顺序=模板里singles的顺序)，生成`Source/Basic/map/building_residence_low_rooms.h`，别墅建筑按它在各个房间里摆家具。**手改了别墅模板(挪墙、挪门窗、加减single)之后要重新跑一遍，再重编Basic**；加减single或想换房间用途就改`KINDS` | `python Tools/Internal/Villa/make_villa_rooms.py`(在`Forever_UE`目录下) |
| WaterMaterial | 生成水面材质/后处理/MPC（波浪公式内联自 WaterWave.inc） | 关编辑器后跑 `UnrealEditor-Cmd.exe <uproject绝对路径> -run=pythonscript -script=<绝对路径>/Tools/Internal/WaterMaterial/build_water_assets.py ...`，详见其 README |
| Weather | 雨雪效果：numpy 生成贴图(地面起伏场、涟漪、雪面细节、雨丝、水花序列帧、雪花)，无界面 UE 导入并生成参数集 `MPC_Weather`、地面贴花(变湿/水坑/涟漪/积雪)和雨丝/水花/雪花三个粒子材质(用法见 `ForeverWeatherFrameworkComponent.md`) | `python Tools/Internal/Weather/make_weather_textures.py <输出目录>`，再关编辑器跑 `build_weather_assets.py`，见 `Internal/Weather/README.md` |
| NightSky | 夜空：numpy生成星图(含银河)和月面贴图，无界面UE导入并生成天穹材质`/Game/Asset/Sky/Material/M_NightSky`(星空、月相、大气都在里面画，见`ForeverSkyFrameworkComponent.md`) | `python Tools/Internal/NightSky/make_night_sky.py <输出目录>`，再关编辑器跑`build_night_sky.py`，详见其 README |
| StreamFade | 生成车和市民渐显渐隐用的模板材质 `/Game/Asset/Common/Material/Fade/*`(用法见 `Source/Forever/Element/StreamFadeMaterials.md`) | 关编辑器后跑 `UnrealEditor-Cmd.exe <uproject绝对路径> -ExecutePythonScript="<绝对路径>\Tools\Internal\StreamFade\build_fade_materials.py" -unattended -stdout -FullStdOutLogOutput -nosplash`，日志最后是 `done ok` 才算成功 |
| VehicleRig | 新载具绑骨：FBX → 带轮子权重的 GLB（靠材质自动识别轮子/车头） | `python Tools/Internal/VehicleRig/make_vehicle_glb.py <fbx> <glb> --mesh ... --hub-mat ... --tire-mat ... --front-mats ...`，详见其 README |
| Human | 用 bpy 生成人物素体(一男一女，绑在 Mannequin 骨架上，带变形目标和按部位分的材质段)并无界面导入；替换了原来的 Mannequin 小白人 | `..\bpy_env\Scripts\python.exe make_human.py` 再跑 `import_human.py`，见其 README |
| MixamoRetarget | Mixamo 人形动画重定向到 Manny 的编辑器手工流程(含已建好的 `IK_XBot`/`IK_Mannequin`/`RTG_NewRetargeter` 资产清单，游泳动画就是这么做的) | 只有文档，见其 README |
| JunctionTest | `Core/traffic/junction.h` 单测控制台程序，返回值=失败数 | `MSBuild Tools\Internal\JunctionTest\JunctionTest.vcxproj /p:Configuration=Release /p:Platform=x64`，运行 `x64\Release\JunctionTest.exe` |
| RoadnetViz | 地形/路网/lot 渲染成 PNG 的可视化工具 | 自带 `Tools\Internal\RoadnetViz\RoadnetViz.sln`（含 Dependence/Core/Basic）：`MSBuild Tools\Internal\RoadnetViz\RoadnetViz.sln /p:Configuration=Release /p:Platform=x64` |
| Props | 道具网格：住宅园区围栏、红绿灯、楼梯/坡道/电梯轿厢(复用 Furniture 的 bpy 建模库和贴图)，导入到 `Zone`、`Roadnet/Traffic`、`Building` | 见 `Tools\Internal\Props\README.md` |
| RoadUnit | 道路单元网格(192 种车道组合 × 平地/隧道/桥梁)和道路材质 `M_RoadUnit`，导入到 `Roadnet/Unit` | 见 `Tools\Internal\RoadUnit\README.md` |
| MiscMaterials | 只在一处用到的小材质：头像 `M_Avatar`、平原 `M_Plain` | 见 `Tools\Internal\MiscMaterials\README.md` |
| MapArrow | M 地图上的玩家箭头贴图 `T_PlayerArrow` | 见 `Tools\Internal\MapArrow\README.md` |
| make_weapon_huds.py | 生成 Basic 五把武器的 HUD 界面蓝图 `/Game/Blueprint/UI/Weapon/WBP_<武器>Hud`(父类 `UWeaponHudWidget`：准星、右上角弹药、换弹进度条；狙击镜/霰弹圆环贴图用纯 Python 写 PNG 再导入)。Sample 工程的 `make_rpg_hud.py` import 它复用。火箭筒相关的 split_rpg7/import_rpg7 2026-12-11 搬进了 Sample 工程的 Scripts | `UnrealEditor-Cmd.exe <uproject绝对路径> -ExecutePythonScript="<绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，编辑器须关闭；日志搜 `WEAPONHUD`，最后一行 `done ok` |
| make_effect_blueprints.py | 创建爆炸等特效蓝图 | 同上调用方式 |
| make_boat_wake.py | 生成船尾水花的两个 Niagara 系统 `/Game/Asset/Effects/Vehicle/NS_BoatFoam`、`NS_BoatSpray`(从引擎模板 FountainLightweight 复制再改参数，`ABoatElement` 用，见 `BoatElement.md`"船尾水花")和它们的粒子材质 `M_BoatWake`(水面以下透明，水下看不到插在水里的贴片) | `UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<make_boat_wake.py绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，编辑器须关闭；日志最后一行 `BOATWAKE done ok` |
| make_settings_assets.py | 设置界面相关资产：声音分类/混音(`/Game/Asset/Sound/Class`的`SC_World`/`SC_Track`/`SM_Volume`)、`IMC_Default`去掉键盘移动映射、设置界面三个WBP(`/Game/Blueprint/UI/Settings`，UE默认样式，见`Source/Forever/UI/Settings/SettingsWidget.md`) | 关编辑器后`UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<make_settings_assets.py绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，`SETTINGS_PART=sound,input,ui`只做其中几步；日志最后一行 `SETTINGS done ok`。重跑会覆盖WBP的手工改动 |
| set_foot_ik_lod.py | 市民动画蓝图`ABP_Unarmed`里脚部IK(Control Rig)节点只在网格LOD0运行(`LODThreshold=0`)，配合运行时按距离强制市民LOD(20米内LOD0)，远处的人不做脚部IK | UE命令行`-ExecutePythonScript`跑(关掉编辑器)，日志前缀`FOOTIK`，见脚本开头 |
| replace_blueprint_text.py | 把蓝图节点里写成文本的内容(引脚默认值)中的一段替换掉再编译保存，挂载路径改名后修文本里的资产路径用(2026-12-19 修了 Sample mod 火箭弹/坦克炮弹爆炸的 `/Test/` 路径) | UE命令行`-ExecutePythonScript`跑(关掉编辑器)，环境变量`BP_PATHS`/`BP_FROM`/`BP_TO`/`MOUNT_SAMPLE`，日志前缀`BPTEXT`，见脚本开头 |

## 相关

- 自动化测试管线在 `Source/Test`（`Source/Test/README.md`），不属于 Tools。
- 新机器环境搭建见仓库根目录 `ENVIRONMENT.md`。

## MapEditor 2026-12-21 重写

`Tools/MapEditor` 整体重写(source version 3，结构/操作见它的 README)：新增选择模式、车道开关、路口红绿灯开关、地块边跨多段路、绿化填充和相邻地块、线路/站点命名、线路环计划车辆数、警告点击定位、按高度遮挡，2D 性能大幅提升。测试：`node tests/test_*.js`(9 组)；`node tests/reexport.js <x.roadnet>` 不开界面重新导出一份地图。同日第二轮：地块的角点可以落在路的中间(一条边只占一条路的一部分)、四条边临不临街自动检测、Alt 拖把手调整矩形；绿化填充重写(合缝、路口补角、障碍物绕向统一)；非选择模式按住 Alt 有悬停高亮；文字标注挪到覆盖层。
