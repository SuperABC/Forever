# building_style：建筑配色共用库

各建筑 mod 的 `Layout()` 用它登记材质，不再各写各的路径。

- `Material(name)`：`Content/Asset/Building/Material` 下的材质实例名换成软路径。清单见 `Tools/Internal/Building/materials.py`。
- `ApplyScheme(building, schemes)`：从几套**成套配色**里随机选一套。一套里写明每个结构用什么材质（`{"wing","RenderWhite"}` 登记到标签 `outside_wing`）。
  整栋楼一次定下来，不每个部位各自随机，避免撞色。配色表写在各建筑自己的 cpp 里，结构怎么划分见各建筑 md 的“外观”一节。
- `ApplyInterior(building, interior)`：室内默认材质 `inside_/floor_/ceiling_<空间>`，以及屋面、压顶、挑檐、露台、楼梯间、车库这些通用标签。
  五类：住宅、办公、商业、车站、工业。调用后再用 `Set` 改个别标签。
- `SetPavement(building, material)`：地块空隙和 `pavement` 同一种铺地。
- `Set(building, "标签 标签", material)`：几个标签登记同一种。

| 类 | 房间 | 走廊 | 门厅 |
|---|---|---|---|
| 住宅 | 白墙、橡木或胡桃木地板 | 米白墙、灰地砖 | 米色大理石 |
| 办公 | 白墙、灰或蓝方块地毯、矿棉板顶 | 浅灰墙、米色地砖 | 大理石墙、花岗岩地 |
| 商业 | 白墙、白地砖、矿棉板顶 | 米白墙、米色水磨石、铝条板顶 | 米色大理石 |
| 车站 | 白墙、灰地砖 | 浅灰墙、花岗岩地 | 石材墙、花岗岩地 |
| 工业 | 白色彩钢板、绿环氧地坪 | 浅灰墙、固化混凝土 | 同走廊 |

房间 mod 还可以用 `RoomMod::SetSurfaceMaterial` 改自己那一间，见 `room_mod.md`。
