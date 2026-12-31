# building_train_station.h / building_train_station.cpp

## 职责

`TrainStationBuilding`(`building_train_station`)：火车站，承载StationMod"station_train"。公交站不走Building/Lot路径，见 station_*.h的BusStation::AssignRoads。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。

## TrainStationBuilding / AirportBuilding

- 机场/火车站都不再全图唯一(见各自`Assign`)，`GetPower`恒0不参与权重CDF，`RandomAcreage`/`Min`/`Max`固定2000，靠`Assign`显式占位。分别承载`StationMod`的`station_train`/`station_air`(`stationMod`字段)。
- **`Assign`(火车站：1座中央 + 东南西北各1座)**：一次扫完全图lot。**中央车站**：最靠近地图中心(Assign拿不到地图尺寸，用全部lot位置的外包围盒中心近似)的能放的`AREA_COMMERCE_HIGH`地块(**放不了就退化**：在随机一块能放的`AREA_COMMERCE_MIDDLE/LOW`地块放一座车站，朝向不限，不再放外围四座；中/低密度地块也没有则一座都不放)，朝向不限。**外围车站**：在`AREA_COMMERCE_MIDDLE/LOW`里为东、南、西、北各挑一块(随机)，要求：1) 地块中心到中央地块中心距离>=200，且到本次已放下的其他外围车站所在地块的距离也>=200(车站之间不近于200单位，按东、南、西、北顺序先到先占)；2) 方向判定是半个地图：连线(中央->地块)和该方向轴线夹角<=45度(x比中央大=东，y比中央大=南)；3) 选边：东/西站在这块地能放的边里取**沿路方向(世界坐标，按地块旋转换算)更贴近东西走向**的那条，南/北站取**更贴近南北走向**的(不再按和连线的夹角约束)；4) **连线和中央车站走向(中央车站沿路方向，世界坐标)的夹角<=45度**，走向是无向轴，取靠近这座站的那一端：中央走向西南-东北时，西站要落在它西南端前方、夹角<=45度，避免轨道从中央出来拐去外围站时出现钝角。某个方向没有满足的地块就不放。占位规则同机场的一半：沿路边长L<15或进深D<5拒绝；L<20沿路占满，否则取沿路末端一角、沿路15；D<=10占满，否则取7.5；沿路边长取的是车站朝向对应的那条边，不再按长边选。取角贴末端(机场贴起端)，放不下`RequestPlacement`自然失败被跳过。线路怎么连见`route_train.md`。
- **`--skip`**(`"building_train_station --skip"`，写在`building_mods`里)：Core的`BuildingFactory::Assign`对带`--skip`的建筑mod直接跳过`Assign`，也就是不自动放上面这1座中央+4座外围车站；路网预设(地图编辑器摆的车站)照常落地。用编辑器手动画火车线路(`route_train --skip`)时要一起加，否则中/低密度商业区里会多出自动放的车站。`station_mods`里的`station_train --skip`管不到车站楼放在哪(station_train不读这个参数)。
- **两套3楼模板**：沿路、进深都够(`TrainStationHasDepot`，`station_train.h`：沿路>=11、进深>=5，和`station_train`共用同一个判断)用四排轨道带存车线的`preset_station_train_depot_fu-`，否则用两排轨道、没有存车位的`preset_station_train_fu-`。
- **存车位**(只有`depot_fu-`)：`parkings` 0/1(中间两排存车线，沿路0.12~0.88)各挂到3楼的single 0/1，`{spacing=-1, categories={"train"}, stocked=true, offRoad=true}`，开局各停一列火车，Core吸附到`station_train`的存车线上(玩家能开，见`Core/traffic/rail.md`)。
- **`TrainStationBuilding::Layout`**：`footprint`占满整个Building区域，`basements=0`+`layers=3`，层高1楼0.75、2楼0.75、3楼1.0。1楼`preset_station_train_fg+`、2楼`preset_station_train_fl+-`、3楼按`TrainStationHasDepot`选`preset_station_train_depot_fu-`或`preset_station_train_fu-`。四台电梯(`elevator_cabin_basic`/`elevator_front_basic`)，楼梯、轿厢等零件由`building_style::ApplyParts`统一填(宽花岗岩直跑楼梯，层高高所以自动用52级那档；加大不锈钢轿厢)。`TrainStation::Layout`的轨道接口(线路轨道`depthRatio`：有存车线0.35/0.65，没有时0.45/0.55；存车线0.45/0.55；z=1.5)因此落在楼体范围内。1楼楼梯和两条走廊朝两翼的一侧由`Tools/Internal/Building/tag_layouts.py`补了墙，免得从里面看到外墙材质。材质见下面"外观"。
- **`AirportBuilding::Layout`**：见`building_airport.md`(2层、`preset_station_plane_fg+`/`preset_station_plane_fu-`、2个停机坪、楼体占满整个Building区域、跑道`depthRatio` 0.7/0.9)。
- **房间**：1楼东翼=超市`room_market`(single 0)+后仓`room_warehouse`(single 5)，共用一个`component_market`；西翼=售票厅`room_ticket_hall`；南北门厅=安检`room_security`；正中=大堂`room_station_lobby`(single 4，四面敞开)。3楼南北两个大厅=候车厅`room_train_station`(single 0/1，朝中间挑空的一面是整面墙大小的门洞，四个电梯口的行人导航节点各连到所在的候车厅)，教学导航到这里(地址后缀` 20000`)。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。下面的x、y是楼体开间、进深的比例，y=0是临街边。

- `west`/`east`：1楼的两翼(x 0~0.2、0.8~1)。
- `hall`：1楼中间的大厅，以及整个2楼(包括跨在两翼上面的廊道)。
- `north`/`south`：3楼南北两个候车厅，各是一块独立的体量。

| `west` 西翼 | `east` 东翼 | `hall` 大厅 | `north` 北候车厅 | `south` 南候车厅 |
|---|---|---|---|---|
| StoneLight | StoneLight | ConcreteFair | AluSilver | AluSilver |
| StoneBeige | StoneBeige | PorcelainLight | GlassNavy | GlassNavy |
| LongBrickDark | LongBrickDark | StoneLight | AluDark | AluDark |

- **铺地**：1楼大厅南北两侧的`pavement`是`PaverGrey`。
- **室内**：车站类默认(`Interior::Station`)：大厅、候车厅是石材墙、花岗岩地(`lobby`空间)，超市按`market`、后仓按`warehouse`。
- **室外布置**：商业广场(`yard::Style::Plaza`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册，依赖表声明所需的component/room/script)；`traffic/station_train`(车站楼的`stationMod`字段指向它，站点依赖楼)。
