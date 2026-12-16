# building_office_low.h / building_office_low.cpp

## 职责

`OfficeLowBuilding`(`building_office_low`)：办公楼(低密度)：只在办公楼低密度分区(AREA_OFFICE_LOW)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
- **办公楼(低密度 `OfficeLowBuilding`)**：2026-12-07 从 `building_office_high` 原样搬来(原先是住宅布局的拷贝；高密度随后被清空)，只在 `AREA_OFFICE_LOW` 上有权重。
  - 面积 `RandomAcreage()=6000+6000*rand`(6000~12000线性随机，2026-12-09用户改，原4000~8000)，min 6000、max 12000。
  - 朝向：`direction<0` 时先在有路的边里随机挑一个；偏好方向是**长边**正对路(门口对着长边)，只有那侧真有路才采用(`ResolvePreferredDirection`)。footprint 占地块80%居中。
  - 楼层：只用 `preset_office_circle_*`：地下1层 `pg+`(1个 `room_parking`，2段车位只停 `car`)、地上固定2层(1楼 `fg+-`：4 single + 6 row，2楼 `fu+-`：5 single + 7 row，每层 single 1、2 是 `room_empty`，其余 single 和所有 row 都是 `room_office`，row 面积300(2026-12-11从120改))，层高都是0.4，整栋一个 `component_office`，没有电梯。
  - 行人导航(用户要求优化，2026-12-07 直接改了模板；脚本备份 `Saved/OfficeLowLayoutGen/gen_ol.py`)：一楼是闭合的环形走廊，北边一条横线 y=0.1H+0.2 穿过两个门厅的侧门和中间入口铺地，楼外入口、楼梯、门厅都垂直投到线上。原来这条线是一整条直线，要求进深 H≤8(80m)；2026-12-09 面积改成6000~12000后方正地块进深可到约88m，就拆成三段：西段 y=0.1H+0.2 穿西门厅西墙门洞，中段 y=0.05H+0.2(门厅东/西侧门洞中心)穿两个门厅和入口铺地，东段 y=0.1H+0.2 穿东门厅东墙门洞，段与段在门厅里用竖线相连，入口/楼梯/门厅改投到中段。不再限制进深，`Saved/OfficeLowLayoutGen/check_ol.py`按面积6000~12000、长宽比1~3.5的20种楼体尺寸查导航穿墙和可达性；地下室是停车房间北墙内0.2的一条横线连两个楼梯口，停车房间垂直投上去；二楼没动。
  - 材质：见下面"外观"。1、2楼的楼梯间朝房间的一侧有墙(房间外墙伸进楼梯间，不补的话从里面会看到外墙材质)。
- **屋顶露台**(2026-12-16，用户要求：只有两层，屋顶用来喝茶晒太阳)：地上第3层`preset_office_circle_fr`是屋面一圈，4间`room_terrace`(`terrace` tag，`component_empty`)，楼梯走得上去。
- **1楼房间**(2026-12-16用户定)：single 0、1是西、东两个门厅，空着(`room_empty`)；2、3是西北、东北角房，和2楼全部房间一样是`room_office`。以前把1、2号设成空房，是把门厅的编号弄错了一位。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

- `outer`：回字形外圈的外墙，连同屋顶露台朝外的栏板。
- `court`：朝中庭的内圈外墙，连同屋顶露台朝中庭的栏板(北边中间那一段仍是`outer`)。
- `gate`：1楼北边东西两个门厅。
- `stair`：中庭北头的两部楼梯和2楼夹在中间的那间房，连同屋顶的楼梯小屋。

| `outer` 外圈 | `court` 内圈 | `gate` 门厅 | `stair` 楼梯 |
|---|---|---|---|
| ConcreteFair | WoodSlat | StoneLight | RenderGrey |
| BrickRed | RenderWhite | ConcreteBoard | RenderDark |
| LongBrickDark | RenderCream | StoneBeige | RenderClay |
| RenderWhite | WoodSlatDark | Slate | RenderGrey |

- **铺地**：中庭、入口的`pavement`和楼体空隙都是`PaverGrey`；屋顶露台`terrace`是石板`Flagstone`。
- **室内**：办公类默认(`Interior::Office`)，屋面、压顶、楼梯间、车库也由它登记。
- **室外布置**：办公庭院(`yard::Style::Office`)，中庭也摆，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
