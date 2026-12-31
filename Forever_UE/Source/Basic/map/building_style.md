# building_style：建筑配色共用库

各建筑 mod 的 `Layout()` 用它登记材质，不再各写各的路径。

- `Material(name)`：`Content/Asset/Building/Material` 下的材质实例名换成软路径。清单见 `Tools/Internal/Building/materials.py`。
- `ApplyScheme(building, schemes)`：从几套**成套配色**里随机选一套。一套里写明每个结构用什么材质（`{"wing","RenderWhite"}` 登记到标签 `outside_wing`）。
  整栋楼一次定下来，不每个部位各自随机，避免撞色。配色表写在各建筑自己的 cpp 里，结构怎么划分见各建筑 md 的“外观”一节。
- `ApplyInterior(building, interior)`：室内默认材质 `inside_/floor_/ceiling_<空间>`，以及屋面、压顶、挑檐、露台、楼梯间、车库这些通用标签。
  五类：住宅、办公、商业、车站、工业。调用后再用 `Set` 改个别标签。
- `SetPavement(building, material)`：地块空隙和 `pavement` 同一种铺地。
- `Set(building, "标签 标签", material)`：几个标签登记同一种。
- `ApplyParts(building, parts)`：楼梯、坡道、电梯轿厢网格（`Content/Asset/Building/Mesh`，`Tools/Internal/Props/fam_parts.py` 生成）。在 `Layout()` 最后调用（楼层模板、`floorHeights`、`AssignElevator` 都设好以后），填每层的 `stairMeshPath`/`rampMeshPath` 和每台电梯的 `cabinMeshPath`。
  - 楼梯按这一层的层高选级数档：≤4.5m 用 22 级，4.5~6.5m 用 34 级，再高用 52 级（级高都在 14~19cm）。地上层用 `stair`（或 `line` 不是 None 时的直跑楼梯），地下层用 `basement`（默认工业楼梯）。
  - 各建筑的选择：住宅（高/中 nshape）水磨石折返 + 拉丝不锈钢轿厢；中密度 side 直跑；别墅木楼梯；办公花岗岩玻璃栏板 + 木饰面轿厢 + 环氧坡道；商业米色石材 + 观光玻璃轿厢 + 环氧坡道；机场/火车站宽花岗岩直跑 + 加大不锈钢轿厢；汉堡厂工业楼梯 + 混凝土坡道。
  - 只改这几个路径字段，Core/UE 不认种类；外部 mod 不调就用组件默认的住宅款。

| 类 | 房间 | 走廊 | 门厅 |
|---|---|---|---|
| 住宅 | 白墙、橡木或胡桃木地板 | 米白墙、灰地砖 | 米色大理石 |
| 办公 | 白墙、灰或蓝方块地毯、矿棉板顶 | 浅灰墙、米色地砖 | 大理石墙、花岗岩地 |
| 商业 | 白墙、白地砖、矿棉板顶 | 米白墙、米色水磨石、铝条板顶 | 米色大理石 |
| 车站 | 白墙、灰地砖 | 浅灰墙、花岗岩地 | 石材墙、花岗岩地 |
| 工业 | 白色彩钢板、绿环氧地坪 | 浅灰墙、固化混凝土 | 同走廊 |

房间 mod 还可以用 `RoomMod::SetSurfaceMaterial` 改自己那一间，见 `room_mod.md`。
