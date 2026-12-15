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
| SoundGen | `soundgen.py` 合成武器/投掷物等占位音效 WAV（numpy），再用 `import_sounds.py` 导入成 `/Game/Asset/Sound/*`；`voicegen.py` 合成占位对话语音（像说话的音高起伏，不是真人声），`--ogg` 用 ffmpeg 另存 OGG，生成的文件放进任一 `resource_paths` 目录即可给对话 `voice` 字段按文件名用（不用导入，见 `ForeverVoiceSubsystem.md`） | `python Tools/Internal/SoundGen/soundgen.py [输出目录]`；`python Tools/Internal/SoundGen/voicegen.py <输出目录> [--ogg]`（需要 ffmpeg 在 PATH 上） |
| Furniture | 住宅家具：`make_furniture.py` 纯python生成57个盒体低模glb(26类×款式变体，单张64x64调色板贴图，色块4x4像素且导入时设为不压缩——DXT压缩会把挨着的1像素色块糊成灰色；材质里贴图色再过一道超饱和`SATURATION_BOOST`，抵消本工程日间重曝光的冲淡；所有家具网格在生成时`recenter()`X/Y居中(布局按居中矩形放，不居中会穿墙)；水槽/洗手盆/浴缸的水面都不和相邻面共面(避免闪烁)；命令行建的材质必须显式勾`used_with_instanced_static_meshes`/`used_with_nanite`，否则独立运行的游戏里退回引擎默认灰材质(整片暗灰)，`import_furniture.py`已设；**碰撞盒**也在`make_furniture.py`里：拼外形的函数里用`Mesh.solid(...)`声明(床/沙发/椅子/电视柜/马桶/淋浴是分块的，没写的=整个包围盒，地毯没有)，进`furniture.json`的`collision`，`import_furniture.py`写成网格资产的简单碰撞(Box)并设"复杂碰撞用简单碰撞代替"；只改了碰撞、外形没变时设`FURNITURE_COLLISION_ONLY=1`再跑导入脚本，只改已有资产的碰撞，不重导贴图/材质/网格；`inspect_furniture.py`核对材质连接/贴图设置/网格朝向/每个资产里存的碰撞盒，`inspect_flags.py`对比材质使用标志)+`furniture.json`+C++尺寸表头；`import_furniture.py` 导入到 `/Game/Asset/Room/{Mesh,Material,Texture}`并建共用材质`M_Furniture`；`make_preview_data.py`+`preview.html` 把CoreTest导出的布局渲成俯视预览页 | `python Tools/Internal/Furniture/make_furniture.py <输出目录> --header Source/Basic/map/room_furniture_catalog.h`；导入：环境变量 `FURNITURE_DIR`=输出目录，`UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<import_furniture.py绝对路径>" -unattended -stdout -FullStdOutLogOutput`，编辑器须关闭；预览：`set FURNITURE_DUMP=<x>.json` 跑 `CoreTest.exe Resource\Config\config.json --suite mods`，再 `python Tools/Internal/Furniture/make_preview_data.py <x>.json <输出>.html` |
| Villa | 别墅(`building_residence_low`)的户型表：`make_villa_rooms.py`从`Resource/Layouts/preset_villa_<key>_f<n>.layout`读出每个single槽位的矩形和门窗洞，配上脚本里`KINDS`写的房间用途(顺序=模板里singles的顺序)，生成`Source/Basic/map/building_residence_low_rooms.h`，别墅建筑按它在各个房间里摆家具。**手改了别墅模板(挪墙、挪门窗、加减single)之后要重新跑一遍，再重编Basic**；加减single或想换房间用途就改`KINDS` | `python Tools/Internal/Villa/make_villa_rooms.py`(在`Forever_UE`目录下) |
| WaterMaterial | 生成水面材质/后处理/MPC（波浪公式内联自 WaterWave.inc） | 关编辑器后跑 `UnrealEditor-Cmd.exe <uproject绝对路径> -run=pythonscript -script=<绝对路径>/Tools/Internal/WaterMaterial/build_water_assets.py ...`，详见其 README |
| StreamFade | 生成车和市民渐显渐隐用的模板材质 `/Game/Asset/Common/Material/Fade/*`(用法见 `Source/Forever/Element/StreamFadeMaterials.md`) | 关编辑器后跑 `UnrealEditor-Cmd.exe <uproject绝对路径> -ExecutePythonScript="<绝对路径>\Tools\Internal\StreamFade\build_fade_materials.py" -unattended -stdout -FullStdOutLogOutput -nosplash`，日志最后是 `done ok` 才算成功 |
| VehicleRig | 新载具绑骨：FBX → 带轮子权重的 GLB（靠材质自动识别轮子/车头） | `python Tools/Internal/VehicleRig/make_vehicle_glb.py <fbx> <glb> --mesh ... --hub-mat ... --tire-mat ... --front-mats ...`，详见其 README |
| MixamoRetarget | Mixamo 人形动画重定向到 Manny 的编辑器手工流程(含已建好的 `IK_XBot`/`IK_Mannequin`/`RTG_NewRetargeter` 资产清单，游泳动画就是这么做的) | 只有文档，见其 README |
| JunctionTest | `Core/traffic/junction.h` 单测控制台程序，返回值=失败数 | `MSBuild Tools\Internal\JunctionTest\JunctionTest.vcxproj /p:Configuration=Release /p:Platform=x64`，运行 `x64\Release\JunctionTest.exe` |
| RoadnetViz | 地形/路网/lot 渲染成 PNG 的可视化工具 | 自带 `Tools\Internal\RoadnetViz\RoadnetViz.sln`（含 Dependence/Core/Basic）：`MSBuild Tools\Internal\RoadnetViz\RoadnetViz.sln /p:Configuration=Release /p:Platform=x64` |
| make_stairs.py | 重建楼梯网格 `/Game/Asset/Building/Mesh/{Stair_Return, Stair_Line}` 的几何(原地替换，资产路径/材质槽/Nanite 不变)。资产约定是边长 100 的单位立方体，开口在 y=-50。`Stair_Return`(折返)：两跑+中间平台，每跑级数 `RETURN_RISERS_PER_FLIGHT`(2026-12-06 从 5 改成 10，免得 5m 层高时一级 50cm 迈不上去)，简单碰撞=每块板一个 Box；`Stair_Line`(直跑)：20 级，碰撞沿用"复杂当简单"(2026-12-06 把最后一级伸到 y=55 的板子裁到 50，整体从 105 长修回 100)。注意引擎的 `UStaticMeshDescription::CreateCube` 在 Center≠0 时摆错位置，脚本里是原点建好再平移 | 环境变量 `STAIRS`=`Stair_Return,Stair_Line`(可只写一个，不设=都重建)；`UnrealEditor-Cmd.exe <uproject绝对路径> -ExecutePythonScript="<绝对路径>/Tools/Internal/make_stairs.py" -unattended -stdout -FullStdOutLogOutput`，编辑器须关闭；日志搜 `STAIRBUILD`，最后一行 `done ok` |
| make_weapon_huds.py | 生成 Basic 五把武器的 HUD 界面蓝图 `/Game/Asset/UI/Weapon/WBP_<武器>Hud`(父类 `UWeaponHudWidget`：准星、右上角弹药、换弹进度条；狙击镜/霰弹圆环贴图用纯 Python 写 PNG 再导入)。Test 工程的 `make_rpg_hud.py` import 它复用。火箭筒相关的 split_rpg7/import_rpg7 2026-12-11 搬进了 Test 工程的 Scripts | `UnrealEditor-Cmd.exe <uproject绝对路径> -ExecutePythonScript="<绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，编辑器须关闭；日志搜 `WEAPONHUD`，最后一行 `done ok` |
| make_effect_blueprints.py | 创建爆炸等特效蓝图 | 同上调用方式 |
| make_boat_wake.py | 生成船尾水花的两个 Niagara 系统 `/Game/Asset/Effects/NS_BoatFoam`、`NS_BoatSpray`(从引擎模板 FountainLightweight 复制再改参数，`ABoatElement` 用，见 `BoatElement.md`"船尾水花") | `UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<make_boat_wake.py绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，编辑器须关闭；日志最后一行 `BOATWAKE done ok` |

## 相关

- 自动化测试管线在 `Source/Test`（`Source/Test/README.md`），不属于 Tools。
- 新机器环境搭建见仓库根目录 `ENVIRONMENT.md`。
