# building_airport.h / building_airport.cpp

## 职责

`AirportBuilding`(`building_airport`)：机场，可有多座，承载StationMod"station_air"。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。

## TrainStationBuilding / AirportBuilding

- 机场和火车站都可以有多座(见各自`Assign`，火车站见`building_train_station.md`)；`GetPower`恒0不参与权重CDF，`RandomAcreage`/`Min`/`Max`固定2000，靠`Assign`显式占位。分别承载`StationMod`的`station_train`/`station_air`(`stationMod`字段)。
- **`TrainStationBuilding::Assign`**：见`building_train_station.md`(1座中央+东南西北各1座)。
- **`AirportBuilding::Assign`**(多座，单位均为地图单位=10m)：
  1. `AREA_TEST`中心lot固定放一座(兼容井字路网)：用`FindAdaptivePlacement`，优先沿路`12`x纵深`8`，放不下退回`7`x`4`，余量全挪到`marginStart`贴另一端的角，这样两者同在一条边上也占两个对角。
  2. 遍历`AREA_COMMERCE_LOW`顶层lot(即一个低密度商业区)：取最长边L为沿路方向(sizeX>=sizeY则临北/南侧，否则临西/东侧，取有边界道路的一侧，没有则跳过)，另一边为进深D。L<20跳过；D<10跳过；与已放机场(含`AREA_TEST`那座)中心距离<=800则跳过；D<=20占满D，D>20只占15；L<40沿路占满，L>=40取起始角沿路30(`marginStart=0`、`marginEnd=L-30`)。边界取舍(L=40走取角、D=20占满)是实现时定的。
  3. `request.lot`直接是该商业区，不用`adaptiveParent`；`RequestPlacement`失败Core直接跳过。
  4. 机场数量取决于地图大小：地图边长不足800时只有`AREA_TEST`那一座(或第一个合格商业区)。
- **`TrainStationBuilding::Layout`**：见`building_train_station.md`(无地下室、3层，`preset_station_train_fg+`/`preset_station_train_fl+-`/`preset_station_train_fu-`)。
- **`AirportBuilding::Layout`**(2026-11-22改)：无地下室、2层，层高各0.6；1楼`preset_station_plane_fg+`(10个single槽位、2个停机坪`parkings`、2台电梯井、楼梯用宽花岗岩直跑楼梯、电梯用加大不锈钢轿厢(`building_style::ApplyParts`))，2楼`preset_station_plane_fu-`(2个single槽位、2台电梯井)；**房间先全部`room_empty`**(业务房间以后再换，`room_airport`暂不用)，两台电梯各`AssignElevator(shaft, 0, 1)`。2个停机坪用`AssignParking(0, i, spec)`(`spec`：`parkingIndex=i`、`spacing=-1`、`categories={"plane"}`、`stocked=true`、`offRoad=true`=机位不接公路，车位节点不在车行图里)归入同矩形的第i个single槽位(原来4个停机坪太窄，2026-11-22并成2个)，**`spacing=-1`=整个矩形就是一个机位**(机场占地随地块变，固定间距凑不出"每个停机坪恰好一架")，所以`Traffic::InitStockedVehicles`每座机场恰好停2架飞机，取代原来机场两侧空地的2个机位。**`footprint`占满整个Building区域**(2026-11-22改，默认`BuildingFootprintSpec`，同火车站；原来用`NearRoadFootprint`把楼体压到靠路一侧、深处留给跑道)，所以`AirStation::Layout`的两条跑道(`depthRatio` 0.7/0.9)落在楼体范围之内，layout里的矩形(停机坪等)都按整个区域的比例算。
- **补墙**：1、2楼东侧的电梯楼梯厅朝房间的一侧由`Tools/Internal/Building/tag_layouts.py`补了墙，门洞照搬，免得从里面看到外墙材质。
- **房间**(2026-12-16用户定，以前全是`room_empty`)：1楼 0、1停机库空着；2、3西北、东北角=员工办公室`room_airport_office`；临街5=出站口`room_arrival`、7=自助值机`room_checkin`、9=安检`room_security`；后排4=行李提取`room_baggage`，6、8空着(8是安检之后上楼的地方)。2楼两间=候机厅`room_airport`。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。下面的x、y是楼体开间、进深的比例，y=0是临街边。

- `main`：1楼中间的航站楼(x 0.2~0.8)，包括后面的楼梯电梯。
- `west`/`east`：1楼两头的翼(x 0~0.2、0.8~1)，停机库、员工办公室和它们之间的走廊都在翼里。
- `lounge`：整个2楼的候机厅，连同后面两个楼梯口的栏板。

| `main` 航站楼 | `lounge` 候机厅 | `west` 西翼 | `east` 东翼 |
|---|---|---|---|
| AluWhite | GlassNavy | PorcelainLight | PorcelainLight |
| PorcelainLight | GlassGreen | AluSilver | AluSilver |
| AluSilver | GlassNavy | PorcelainDark | PorcelainDark |

- **铺地**：`pavement`和空隙登记的是`OutdoorConcrete`；楼体占满整个区域、模板里也没有`pavement`，目前看不到。
- **室内**：车站类默认(`Interior::Station`)：大厅是石材墙、花岗岩地(`lobby`空间)，停机库是清水混凝土墙、灰环氧地坪(`hangar`空间)。
- **室外布置**：不摆。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
