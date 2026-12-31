# Tools/Internal/RoadUnit：道路单元

游戏里的路面是一节节 5 米长的道路单元沿路铺出来的（`Source/Forever/Framework/ForeverRoadnetFrameworkComponent.cpp` 的 `BuildRoadInstances`）。这里生成全部单元网格和道路材质，放在 `/Game/Asset/Core/Roadnet/Unit/{Mesh,Material}`。

## 文件

| 文件 | 作用 |
|---|---|
| `make_road_units.py` | 纯 Python + numpy，写 `default_<6位>[_t|_b].glb` 和 `road_units.json`，不用 Blender |
| `import_road_units.py` | 导入 UE：主材质 `M_RoadUnit`、材质实例 `MI_Road_<槽名>`、网格 |

## 步骤

1. `python make_road_units.py <输出目录>`（576 个网格，几秒钟）。
2. 关掉编辑器，`set ROAD_UNIT_DIR=<输出目录>`、`set BUILDING_TEX=<Tools/Internal/Building/surfaces.py 的输出目录>`（读 `surfaces.json`），用 UE 命令行跑 `import_road_units.py`（命令在文件头），最后一行 `done ok` 才算成功。全部导入约 15 分钟；只导几种用 `ROAD_UNIT_ONLY=<名字前缀>`，只导某一版用 `ROAD_UNIT_SUFFIX=_t`，只重建材质用 `ROAD_UNIT_PART=materials`。

## 组合

名字 `default_<side0车行>_<side0停车>_<side0人行>_<side1车行>_<side1停车>_<side1人行>`，side0 是道路正向（起点→终点）那一侧，在 UE 的 +Y。每侧车行 0~3、停车 0/1、人行 0/1；有停车道的一侧必须有车行道，两侧至少一侧有车行道：共 192 种。每种三版：普通、`_t` 隧道、`_b` 桥梁。`Source/Basic/map/roadnet_file.cpp` 的 `SupportedLanes` 用同一规则。地图编辑器的车道下拉（`Tools/MapEditor/js/roadnet.js` 的 `LANE_PRESETS`）为了不太长，只列两侧都有人行道的 48 种；某侧没有人行道的版本给游戏里的开口用（`Road::SetSidewalkFreeMesh`）。

## 断面

- 沿 +X 长 5 米，原点在横断面中心；每条车行道、停车道、人行道都宽 5 米，从两侧分界线往外依次是车行道、停车道、人行道。
- 路面顶 10cm，人行道顶 20cm（路缘高 10cm），和旧资产一样。
- 标线高出路面 4mm、宽 15cm：对向车道之间黄色双实线（间隔 10cm）；同向车道之间白虚线（每节中间 3 米）；停车道和车行道之间一条白实线（不画车位格，5 米宽放不下标准车位）。
- 普通版人行道：路缘石 0.25 米 + 绿化带到 2 米（行道树、路灯、红绿灯在这一带）+ 铺装。
- `_t`：没有绿化带；人行道上离路缘 0.5 米一道钢护栏；两侧墙厚 0.3 米（在横断面以内，下面 3 米贴白瓷砖），顶板顶面 10 米（和 `roadnet_file` 的 `TUNNEL_ROOF_CLEARANCE` 一致）；顶棚下每个方向的车道正中每 5 米一盏 1.5 米长的灯具，灯面是自发光（`MI_Road_TunnelLight`，`Emissive`=400），常亮，不放真光源。
- `_b`：没有绿化带；路面下 1.2 米桥面板（桥墩墩顶在路面中线高度，埋在板里看不见）；有人行道的一侧外缘是矮护墙 + 钢栏杆，没有人行道的一侧是混凝土防撞墙。

## 材质

`M_RoadUnit` 的公式照建筑的 `M_Building`（`Tools/Internal/Building/import_building.py`）：贴图借 `/Game/Asset/Building/Texture/T_B_*`，按每实例数据 0/1（道路方向）转成沿路坐标铺，水平面沿路/横向，竖面水平/向下。顶点偏移按每实例数据 2（扭转=坡度×曲率）、3/4（节中心）、5（曲率）把路面在既转弯又有坡的地方扭成曲面（同旧的 `PureColorRoadnet`）：z += 沿路×横向×扭转 / max(1−曲率×横向, 0.5)，不能再除以 2，否则弯坡路相邻两节接不上。`Emissive` 参数乘在底色上做自发光（目前只有隧道灯用）。没有每实例数据的网格（路口、开口）取默认值 (1,0,0,0,0,0)，退化成世界坐标铺贴、不偏移。`WorldFlat`=1 的材质（目前只有沥青 `MI_Road_Asphalt`，表 `WORLD_FLAT`）水平面一律按世界坐标铺，不按每节路的方向，这样大路和路口、开口、Core 加的小路（都是程序网格、用同一个沥青材质）接缝处纹理连续（2026-12-18）。

网格一律开 Nanite，复杂碰撞当简单碰撞（回退网格保留全部三角形）。
