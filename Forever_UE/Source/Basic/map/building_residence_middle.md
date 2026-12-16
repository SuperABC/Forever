# building_residence_middle.h / building_residence_middle.cpp

## 职责

`ResidenceMiddleBuilding`(`building_residence_middle`)：住宅(中密度)：只在住宅中密度分区(AREA_RESIDENCE_MIDDLE)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。

## ResidenceMiddleBuilding

- `GetPower`：只在`AREA_RESIDENCE_MIDDLE`返回1。`RandomAcreage()=2000*(1+rand*2)^2`，`GetAcreageMin()=2000`，`GetAcreageMax()=18000`。`Assign()`空实现。
- `Layout()`(2026-12-05改)：**只有 side/nshape 两种布局，等概率选**(原来在`building_residence_high`里，整段挪过来；以前中密度用的 `preset_straight_linear_*`/`preset_lobby_wing_*`/`preset_lshape_double_*`/`preset_nshape_double_*` 模板并不存在，已删)。共用部分：entity_event、direction 兜底、偏好方向=长边正对的路(仅对应边界路存在时采用)、室内和铺地的材质；再调私有的 `LayoutSide/Nshape`，外墙配色在各自里面选，见下面"外观"。
- **side**＝无地下室、地上5~9层(1楼 `fg+`、顶层 `fu-`、中间 `fu+-`)，进深≤3(`DepthLimitedFootprint`：朝向轴进深封顶、居中，开间两侧各留 0.2)，每层8个 single、4 台电梯，直跑楼梯(`building_style::ApplyParts`，LineStair::Residence；nshape 用水磨石折返楼梯)。**side2**(2026-12-06)：算完 `footprint` 之后楼体的开间/进深比(`FrontageDepthRatio`，进深=沿朝向的边)大于 `kSideDoubleRatio`(4) 时，三层模板改用 `preset_residence_side2_*`(side 横向压缩一半放左半边、右半边是它的镜像，免得房间被拉得太长)，每层 16 个 single、8 台电梯；序号是原来的在前、镜像的在后(第 i 个的镜像是 i+原数量)。中缝那面墙保留，没有窗；两半之间不连通。
- **nshape**＝地下1层 `bg+`、地上5~9层(1楼 `fg+-`、其余 `fu+-`)，row 面积300，2 台电梯，`footprint` 朝向那一边贴 quad 边占满、其余三边各留 0.2 空隙。**楼体进深(沿朝向那条边，已扣掉背面0.2的空隙)小于`kNshapeMinDepth`=4(40m)时不盖楼**(2026-12-07)：两翼的联排和后排房间会被挤没，这时`layers=0`、不指定任何楼层、清掉`gapMaterial`和脚本，渲染层对0层且没有自定义模型的建筑不生成Element，这块地就是空地(不会改用side)。
- 挂示例脚本`entity_event`。

- **住宅房间按flat tag分配(2026-12-09)**：原`room_residence`改名`room_flat`；住宅槽位都用`AssignRoomTag`/`ArrangeRowTag`按`flat` tag抽房间(退化成`room_flat`)，component不变，仍是整栋一个`component_residence`。
- **屋顶房间**(2026-12-16)：side/side2/nshape都有，最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_residence_{side,side2,nshape}_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。
  side的顶层由`fu-`换成`fu+-`。nshape三间：横条、两翼。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。下面的x、y是楼体开间、进深的比例，y=0是临街边。

**side/side2**(`kSideSchemes`)：

- `main`：主体(y 0~0.9)，连同整圈女儿墙和屋顶的楼梯小屋。
- `gate`：门厅和楼梯所在的竖条，从1楼到顶。side是两条(x 0.2~0.3、0.7~0.8)，side2是四条。
- `elevator`：后面凸出的电梯井(y 0.9~1)。

| `main` 主体 | `gate` 门厅竖条 | `elevator` 电梯井 |
|---|---|---|
| BrickRed | BrickWhite | RenderDark |
| RenderWhite | BrickBrown | RenderGrey |
| BrickYellow | RenderWhite | BrickGrey |
| RoughcastBeige | StoneDark | RenderClay |

**nshape**(`kNshapeSchemes`)：

- `front`：前排中段(x 0.2~0.8)的外墙。
- `wing`：两翼，连同各自的女儿墙。屋面分成五间屋顶房(前排中段一间、左右角各一间、两翼各一间，之间敞开相通)，前排中段的女儿墙跟 `front` 走。
- `stair`：后面凸进院子的楼梯电梯(x 0.4~0.6)，连同屋顶的楼梯小屋。
- `porch`：1楼伸到街边的门廊(x 0.4~0.6、y 0~0.1)。

| `front` 前排中段 | `wing` 两翼 | `stair` 楼电梯 | `porch` 门廊 |
|---|---|---|---|
| BrickBrown | RenderWhite | RenderBlue | StoneLight |
| BrickRed | RenderCream | RenderGrey | StoneBeige |
| RenderWhite | BrickGrey | RenderDark | WoodSlat |
| TileTeal | RenderWhite | RenderDark | StoneLight |

- **铺地**：`pavement`和楼体空隙都是`PaverRed`。
- **室内**：住宅类默认(`Interior::Residence`)，屋面、压顶、楼梯间也由它登记。
- **室外布置**：住宅花园(`yard::Style::Garden`)，见`building_yard.md`；不盖楼的地块不摆。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_residence.cpp`(住宅园区里的两栋内部建筑都是`building_residence_middle`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
