# plant_style：自制植物的公共清单

`plant_style.h` 只有常量：树、农场作物、牧场草的网格名和种植参数。网格在 `/Game/Asset/Vegetation/Mesh`，树由 `Tools/Internal/Props/fam_tree.py` 生成(2026-12-19 重做)，作物和草由 `fam_plant.py` 生成。全部走种树接口（`AddTreeSingle/Line/Area`），由植被系统合批、随风摆：树用材质 `M_Tree`(三层风摆，见 `Tools/Internal/Props/README.md`“树”)，作物和草用 `M_Foliage`；风参数都在 `/Game/Asset/Core/Vegetation/Material/MPC_Wind`。

| 常量 | 内容 | 谁在用 |
|---|---|---|
| `kStreetTree` | `SM_Tree_Poplar_L`（杨树大树，高 10.5 米、冠幅 4 米，按原尺寸种） | `roadnet_jing/checkboard/file`，教学 mod 的 `roadnet_small` |
| `kSmallTrees` | 杨、樱、松、梧桐(悬铃木)、槐的小树（4 米左右，`SM_Tree_<种>_S`） | `building_yard`（院子里的树池，每栋楼随机一种；离楼近，所以用小树）、`green_park` |
| `kLargeTrees` | 樱、松、梧桐、槐的大树（10 米左右，`SM_Tree_<种>_L`；杨树大树留给行道树） | `zone_residence`（围墙内侧一圈，每个园区随机一种）、`green_park`（和小树混种） |
| `kCrops` | 小麦、玉米、卷心菜、番茄架、向日葵、水稻；每种带水平半径和放大倍数 | `building_farm`（每块田随机一种） |
| `kGrasses` | 短草、长草、苜蓿、带野花的草丛；带混种比例，统一放大 `kGrassScale` | `building_ranch` |

- `Mesh(name)` 把网格名换成软路径。
- 高度不到 3 米的网格植被系统按灌木处理（没有树干碰撞）。

## 已知限制

- 玉米、水稻、小麦、长草的第一版模型是横向压窄到目标占地的，叶片偏窄。
