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
- **`AirportBuilding::Layout`**(2026-11-22改)：无地下室、2层，层高各0.6；1楼`preset_station_plane_fg+`(10个single槽位、2个停机坪`parkings`、2台电梯井、楼梯`Stair_Line`)，2楼`preset_station_plane_fu-`(2个single槽位、2台电梯井)；**房间先全部`room_empty`**(业务房间以后再换，`room_airport`暂不用)，两台电梯各`AssignElevator(shaft, 0, 1)`。2个停机坪用`AssignParking(0, i, spec)`(`spec`：`parkingIndex=i`、`spacing=-1`、`categories={"plane"}`、`stocked=true`、`offRoad=true`=机位不接公路，车位节点不在车行图里)归入同矩形的第i个single槽位(原来4个停机坪太窄，2026-11-22并成2个)，**`spacing=-1`=整个矩形就是一个机位**(机场占地随地块变，固定间距凑不出"每个停机坪恰好一架")，所以`Traffic::InitStockedVehicles`每座机场恰好停2架飞机，取代原来机场两侧空地的2个机位。**`footprint`占满整个Building区域**(2026-11-22改，默认`BuildingFootprintSpec`，同火车站；原来用`NearRoadFootprint`把楼体压到靠路一侧、深处留给跑道)，所以`AirStation::Layout`的两条跑道(`depthRatio` 0.7/0.9)落在楼体范围之内，layout里的矩形(停机坪等)都按整个区域的比例算。
- **材质(2026-12-09)**：两层layout的tag由`Saved/StationLayoutTags/tag_stations.py`按几何自动打(规则见`building_train_station.md`)：1楼两间停机库(single 0/1)外墙`outside_hangar`、其余外墙`outside_terminal`、内墙`inside`、露天天花板`roof`。`Layout()`配成Megascans材质：航站楼外墙三选一、停机库外墙金属板/粗混凝土二选一、内墙抹灰、室内地面(`floorMaterial`)大理石、屋顶粗混凝土。
- **房间**(2026-12-16用户定，以前全是`room_empty`)：1楼 0、1停机库空着；2、3西北、东北角=员工办公室`room_airport_office`；临街5=出站口`room_arrival`、7=自助值机`room_checkin`、9=安检`room_security`；后排4=行李提取`room_baggage`，6、8空着(8是安检之后上楼的地方)。2楼两间=候机厅`room_airport`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
