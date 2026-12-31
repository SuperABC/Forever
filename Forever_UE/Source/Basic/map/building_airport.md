# building_airport.h / building_airport.cpp

## 职责

`AirportBuilding`(`building_airport`)：机场，可有多座，承载StationMod"station_air"。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
## TrainStationBuilding / AirportBuilding

- 机场和火车站都可以有多座(见各自`Assign`，火车站见`building_train_station.md`)；`GetPower`恒0不参与权重CDF，`RandomAcreage`/`Min`/`Max`固定2000，靠`Assign`显式占位。分别承载`StationMod`的`station_train`/`station_air`(`stationMod`字段)。

- **`AirportBuilding::Assign`**(多座，单位均为地图单位=10m)：
  1. `AREA_TEST`中心lot固定放一座(兼容井字路网)：用`FindAdaptivePlacement`，优先沿路`12`x纵深`8`，放不下退回`7`x`4`，余量全挪到`marginStart`贴另一端的角，这样两者同在一条边上也占两个对角。
  2. 遍历`AREA_COMMERCE_LOW`顶层lot(即一个低密度商业区)：取最长边L为沿路方向(sizeX>=sizeY则临北/南侧，否则临西/东侧，取有边界道路的一侧，没有则跳过)，另一边为进深D。L<20跳过；D<10跳过；与已放机场(含`AREA_TEST`那座)中心距离<=800则跳过；D<=20占满D，D>20只占15；L<40沿路占满，L>=40取起始角沿路30(`marginStart=0`、`marginEnd=L-30`)。边界取舍(L=40走取角、D=20占满)是实现时定的。
  3. `request.lot`直接是该商业区，不用`adaptiveParent`；`RequestPlacement`失败Core直接跳过。
- **`TrainStationBuilding::Layout`**：见`building_train_station.md`。
- **`AirportBuilding::Layout`**：无地下室、2层，层高各0.6；**航站楼只占贴路一侧的前60%进深**，剩下后40%由`gapMaterial`铺成沥青停机坪(`Asphalt`)。`footprint.centerRatio`按`direction`贴路：WEST/NORTH取0.3，EAST/SOUTH取0.7，宽/开间仍占满。`preset_station_plane_fg+.layout`的`grounds`补的是**室外沥青地面**(`tag:"pavement"`，和gap同材质)：一块填中央大厅后侧到进深50%的漏铺缺口，另一块从进深50%铺到100%填充航站楼体。`floor_lobby`保持原范围，没延伸到室外。`AirStation::Layout`的跑道坐标一直按**整块quad**算，不受footprint缩小影响，所以两条跑道(`depthRatio` 0.7/0.9)正好在停机坪区域。
- **跑道边线**：每条跑道两侧各一条白线，共4条。位置复用`station_common.h`的`kAirRunwayDepth`(0.7/0.9)，两条边线相对跑道中心线在进深方向偏±0.075(总宽22.5m@D=150m)，线宽0.08地图单位=0.8m；**长度取整块quad的frontage**(从机场一侧到另一侧，不再只画0.3~0.7那段)。用自制`/Game/Asset/Basic/Building/Mesh/SM_Airport_RunwayEdge`(2m×0.12m, 材质`MI_Part_GlossWhite`，无碰撞)沿frontage方向拉长，`outdoor=true`常驻。`outdoor`装饰的`z`是在楼地板上表面之上再加的，填0就是白线底面(z=0)正贴沥青顶面，2.5cm厚是白线自身的厚度，不再悬空。用`DecorationPointForQuad`把quad局部坐标换算回`DecorationSpec`的朝北模板坐标，和Core的`InversePoint`互逆，因此四个朝向都对齐。
- **`AirportBuilding::Layout` 的房间**：1楼`preset_station_plane_fg+`(10个single槽位、2个停机坪`parkings`、2台电梯井)，2楼`preset_station_plane_fu-`(2个single槽位、2台电梯井)。两台电梯各`AssignElevator(shaft, 0, 1)`；零件由`building_style::ApplyParts`按宽花岗岩直跑楼梯(`Stair::Residence`/`LineStair::Public`)、加大不锈钢轿厢(`Cabin::Public`)统一填。2个停机坪用`AssignParking(0, i, spec)`(`spec`：`parkingIndex=i`、`spacing=-1`、`categories={"plane"}`、`stocked=true`、`offRoad=true`=机位不接公路，车位节点不在车行图里)归入同矩形的第i个single槽位，**`spacing=-1`=整个矩形就是一个机位**(机场占地随地块变，固定间距凑不出"每个停机坪恰好一架")，所以`Traffic::InitStockedVehicles`每座机场恰好停2架飞机。
- **补墙**：1、2楼东侧的电梯楼梯厅朝房间的一侧由`Tools/Internal/Building/tag_layouts.py`补了墙，门洞照搬，免得从里面看到外墙材质。
- **房间**：1楼 0、1停机库空着；2、3西北、东北角=员工办公室`room_airport_office`；临街5=出站口`room_arrival`、7=自助值机`room_checkin`、9=安检`room_security`；后排4=行李提取`room_baggage`，6、8空着(8是安检之后上楼的地方)。2楼两间=候机厅`room_airport`。所有房间挂`component_airport`。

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

- **铺地**：航站楼室内原有地面保持原样；后身`pavement`(layout新增的室外地面)和航站楼后40%的gap都用`Asphalt`，4条白线资产由`fam_airport.py`生成(见`Tools/Internal/Props/README.md`)。
- **室内**：车站类默认(`Interior::Station`)：大厅是石材墙、花岗岩地(`lobby`空间)，停机库是清水混凝土墙、灰环氧地坪(`hangar`空间)。
- **室外布置**：不摆。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册，依赖表声明所需的component/room/script)；`traffic/station_air`(机场楼的`stationMod`字段指向它，站点依赖楼)。
