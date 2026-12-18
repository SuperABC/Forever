# plant_style：自制植物的公共清单

`plant_style.h` 只有常量：行道树、观赏树、农场作物、牧场草的网格名和种植参数。网格在 `/Game/Asset/Vegetation/Mesh`，由 `Tools/Internal/Props/fam_plant.py` 生成。全部走种树接口（`AddTreeSingle/Line/Area`），由植被系统合批、随风摆（材质 `M_Foliage` 用顶点色 B 通道当摆动权重，风参数在 `/Game/Asset/Vegetation/Material/MPC_Wind`）。

| 常量 | 内容 | 谁在用 |
|---|---|---|
| `kStreetTree` | `SM_Tree_Street`（伞形树冠，高 8 米、冠幅 5.5 米，按原尺寸种） | `roadnet_jing/checkboard/file`，教学 mod 的 `roadnet_small` |
| `kOrnamentalTrees` | 樱花、银杏、棕榈、造型松、圆冠树五种 | `green_park`（随机混种）、`zone_residence`、`building_yard`（院子里的树池，每栋楼随机一种） |
| `kCrops` | 小麦、玉米、卷心菜、番茄架、向日葵、水稻；每种带水平半径和放大倍数 | `building_farm`（每块田随机一种） |
| `kGrasses` | 短草、长草、苜蓿、带野花的草丛；带混种比例，统一放大 `kGrassScale` | `building_ranch` |

- `Mesh(name)` 把网格名换成软路径。
- 高度不到 3 米的网格植被系统按灌木处理（没有树干碰撞）。

## 已知限制

- 玉米、水稻、小麦、长草的第一版模型是横向压窄到目标占地的，叶片偏窄。
