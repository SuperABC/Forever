# building_commerce_high.h / building_commerce_high.cpp

## 职责

`CommerceHighBuilding`(`building_commerce_high`)：商店(高密度)：只在商店高密度分区(AREA_COMMERCE_HIGH)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
- **商店(高密度 `CommerceHighBuilding`)**：权重分区只有 `AREA_COMMERCE_HIGH`(已不在 `AREA_TEST`)。面积 `RandomAcreage()=8000+8000*rand`(8000~16000线性随机)，min 6000、max 16000。min 比随机面积的下限小(2026-12-22 用户定，原来 8000)：随机填充时一块空地本身只有 6000~8000 平方米(比如别的建筑显式占位后切剩的)也盖一栋，不整块空着；这么小的地开间多半不到 90 米，走下面的小楼 `LayoutCompact`(双内街模板在 60×60 米下检查过)。footprint 占满地块、四周各留固定 0.2 的空隙，朝向偏好长边正对的路。`Layout()` 算完朝向和 footprint 后按楼体尺寸二选一：
  - **商场 `LayoutMall`**(2026-12-06，正常情况)：模板 `preset_commerce_mall_*`，北=临街面。地下固定 3 层：B3 `pu+`、B2 `pg+-` 是停车场(整层一个 `room_parking` single)，B1 `bg+-` 铺满商铺；地上 5~8 层随机：1 楼 `fg+-`、顶层 `fu-`、中间 `fu+-`。层高 B3/B2 0.35、B1 0.4、地上 0.5。营业楼层每层 4 个角铺(single 0~3)+若干排 row：B1 全是餐厅(`restaurant` tag，退化成`room_restaurant`)，地上全是商店(`shop` tag，退化成`room_shop`)，2026-12-09 起按 tag 逐间抽房间；一间 300(2026-12-07 用户让联排面积全都改成 300，原来普通铺 250、让出车道的浅铺 120，现在浅铺也是 300：B1 是 row 5、6，1F 是 row 4、6)；row 数 B1 11(外圈 7+岛铺 4)、1F 8(北排中间、临街两个核心筒之间的整段是主入口大厅，北墙整面敞开，没有商铺)、2F 以上 7。**每间店各自一个 component**：`AssignRoomTag`/`ArrangeRowTag` 不给 component，每间用抽到的房间自己的 component；两层停车场不再挂在某家店上，归一个占位 `component_empty`(id 0，没有组织要求它)。12 台电梯(`elevator_cabin_basic`/`elevator_front_basic`)从 B3 通到顶层，井道序号=核心筒(临街西 0.3W、临街东 0.7W、对侧 0.5W)×(左前、左后、右前、右后)。模板几何：外圈商铺(南北排进深 0.2H、东西排 0.16W)+5m 环廊+挑空(中间 5m 连桥)；核心筒宽 12m、进深 0.2H(后半楼梯、前半空地+两侧各 2 台电梯，楼梯两侧在外立面上凹进去)；东西两侧各一条 8m 宽双向车道(左右对称，各有自己的临街入口)，坡道 R1(画在 B1 层)和 R3(B3 层)在 0.2H~0.5H、R2(B2 层)在 0.5H~0.8H，两头各 0.2H 平台，坡道上方那层楼板开洞；每层 `ramps` 里东侧在前、西侧在后。材质见下面"外观"。停车层：B3、B2 各 3 个停车位矩形(`parkings` 0~2，一个贴北墙两个贴南墙)，都归该层的停车大厅，`AssignParking` 按 0.4(4m)切成 `car` 车位；车行导航已画(1F 东西两个出入口→B1 隧道→B2→B3)。车位是普通车位(由脚本的 `grant_vehicle` 按所有权分配；2026-12-06 用预置轿车临时测过能开出去，已删)。
  - **小楼 `LayoutCompact`**(兜底)：楼体开间 < `kMallMinFrontage`(9，即90m) 或进深 < `kMallMinDepth`(5，即50m) 时用，因为商场模板里核心筒/主入口/车道/走廊是固定尺寸，楼体太窄北排商铺会被挤没。2026-12-07 起用中密度商业的**双内街**模板 `preset_commerce_twinlane_*`(用户要求不再用 tshape，tshape 两个模板已删)：无地下室、3~5 层、层高 0.4，顶层整层餐厅、其余商店，每间店各自一个 component，4 台电梯。双内街在进深约 30m 以下时核心筒前的电梯厅会被挤没，检查脚本在 40×40m~80×200m、270×30m 这些形状下都排得开。按 `small.roadnet` 跑出来的 6 块高密度商业地块全部走的商场。
  - 中密度商店是双内街/退台/错位叠盒三种布局(见 `building_commerce_middle.md`)，低密度商店仍是旧布局。
  - **联排面积**(2026-12-07 用户定)：三档商业建筑里所有 `ArrangeRow`/`ArrangeRowEach` 的目标面积统一成 300㎡——商场的普通铺和浅铺、小楼 `LayoutCompact` 和中密度的商店排/仓库排(原来 120)、低密度的仓库排(原来 200/100)。Core 按"这一排总面积÷300，小数满 0.5 多切一间，至少一间"等分，所以实际每间在 300 上下浮动。
- **屋顶房间**(2026-12-16)：商场和放不下商场时的小楼都有，最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_commerce_{mall,twinlane}_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。
  顶层由`fu-`换成`fu+-`。商场的三个楼梯小屋贴着屋面边，女儿墙在小屋那一段断开。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

**商场**(`kMallSchemes`)：

- `shop`：主盒外墙(外圈商铺、1楼车道两侧)，连同女儿墙。
- `gate`：1楼正中的主入口大厅，在临街两个核心筒之间。
- `tower`：三个核心筒(临街两个、对侧一个)露在外立面上的楼梯和电梯，从1楼一直到屋顶的楼梯小屋。

| `shop` 主盒 | `gate` 主入口 | `tower` 核心筒 |
|---|---|---|
| StoneBeige | GlassNavy | AluDark |
| PorcelainLight | GlassGreen | StoneDark |
| AluWhite | PorcelainDark | AluChampagne |

**双内街小楼**(`kLaneSchemes`，和`building_commerce_middle`的双内街同一套表，各存一份)：

- `main`：整个主盒，连同两头的核心筒、女儿墙和楼梯小屋。
- `gate`：1楼北排中间的入口大厅。

| `main` 主盒 | `gate` 入口大厅 |
|---|---|
| BrickRed | AluDark |
| StoneBeige | GlassNavy |
| TileWhite | TileTeal |
| ConcreteBoard | WoodSlat |

- **铺地**：`pavement`(车道、核心筒凹进去的空地)和楼体空隙都是`PaverGrey`。
- **室内**：商业类默认(`Interior::Commerce`)，屋面、压顶、楼梯间、车库也由它登记；各种店自己的墙地面由房间mod改。
- **室外布置**：商业广场(`yard::Style::Plaza`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
