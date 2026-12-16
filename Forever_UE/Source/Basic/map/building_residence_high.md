# building_residence_high.h / building_residence_high.cpp

## 职责

`ResidenceHighBuilding`(`building_residence_high`)：住宅(高密度)：只在住宅高密度分区(AREA_RESIDENCE_HIGH)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，偏好边随机抽到的一侧没路时会换同一对的另一侧(`ResolvePreferredDirection`)，**只有两侧都没有非空条目时才保留兜底方向**。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- **住宅/商店/工厂/办公楼各拆成高/中/低三个注册的mod**，共12个，类名`ResidenceHighBuilding`等：`building_{residence,shop,factory,office}_{high,middle,low}`。**每个类完全独立实现，没有共用基类**：各自有自己的`Layout()`、`Assign`、`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`、`GetPower`和命名计数器；目前同一类型的三档以及办公楼与住宅，逻辑都是同一份的拷贝，以后各自改，互不影响。
- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
- 下面`ResidenceBuilding`/`CommerceBuilding`/`IndustryBuilding`几节描述的是对应类型**当前（三档共同）的逻辑**，指的是三个档次各自那份拷贝。

## ResidenceBuilding

- `GetPower`：由三档子类各自决定(见上)。`RandomAcreage()=2000*(1+rand*2)^2`，`GetAcreageMin()=2000`，`GetAcreageMax()=18000`。`Assign()`空实现。
- 住宅高密度的**`Assign`**：在井字中心lot(`AREA_TEST`)上依次试4个方向，用`FindAdaptivePlacement`找12x8(沿路x纵深)的自由子块，贴边起点角占位(余量全给`marginEnd`)，保证开局有住宅和可控市民；与火车站/机场共存(它们先占的空间自动避开)。
- 住宅高密度(`ResidenceHighBuilding`)的面积：`RandomAcreage()=4000+12000*r²`(r 为 0~1 均匀随机，4000~16000 按平方随机、偏向小面积)，`GetAcreageMin()=4000`，`GetAcreageMax()=16000`。
- `ResidenceHighBuilding::Layout()`(2026-12-06改)：**wing/twin/array 三种布局，等概率选**(side/nshape 挪到了`building_residence_middle`)；`Layout()` 先做三种共用的部分(entity_event、direction 兜底、偏好方向=长边正对的路(仅对应边界路存在时采用)、室内、屋面、铺地的材质)，再调私有的 `LayoutWing/Twin/Array`，外墙配色在各自里面选，见下面"外观"。**wing**＝地下1层 `pg+`(停车库)、地上12~23层(顶上一层只有屋面 `fr`，次顶 `fr+-`)，进深≤4，2 台电梯到 `fr+-`；**twin**＝地下1层 `pg+`、地上15~26层(1楼 `fg+-`、2楼 `fl+-`、3楼起奇数楼 `fo+-`/偶数楼 `fe+-`)，进深≤4，row 面积200(1、2楼的 row 面积400；1楼 row 是 `room_restaurant`，用 `ArrangeRowEach`，每个餐厅房间独立一个 `component_restaurant`；2楼 row 仍是住宅；1、2楼各2个 single 是 `room_meeting`/`component_meeting` 党派会议室，不再是住宅)，2 台电梯；**array**(2026-12-06)＝地下2层 `pu+`、地下1层 `pg+-`(都是停车库，各 1 个 `room_parking` single，本层的停车位矩形都归入它：`pu+` 4 个、`pg+-` 2 个)、地上18~28层(1楼 `fg+-`、2楼起 `fu+-`，每层 8 个 single：0~3 号 `room_flat`，4~7 号 `room_balcony` 阳台(空房间))，没有 row，楼梯/坡道/轿厢由 `building_style::ApplyParts` 统一填(水磨石折返楼梯、地下工业楼梯、混凝土坡道、拉丝不锈钢轿厢)，2 台电梯贯穿地下2层到顶层。**array2**(2026-12-06)：算完 `footprint` 之后楼体的开间/进深比(`FrontageDepthRatio`，进深=沿朝向的边)大于 `kArrayDoubleRatio`(4) 时，四层模板改用 `preset_residence_array2_*`(array 横向压缩一半放左半边、右半边是它的镜像，免得房间被拉得太长)：车库每层 2 个 `room_parking` single，停车位矩形数量翻倍(`pu+` 8 个、`pg+-` 4 个；每份 n 个时第 k 份的 single 拿 k*n ~ k*n+n-1 号)，地上每层 16 个 single(序号对 8 取余，0~3 住宅、4~7 阳台)，4 台电梯；序号是原来的在前、镜像的在后。array2 的右半边为了保持折返楼梯的上下行同侧，上楼/下楼节点是对调过的；车库右半边的单行方向整体反向、出入口对调，两半都靠右行驶，各有自己的出入口，互不连通。三者的 `footprint` 都是朝向轴进深封顶 4(地块没这么深就占满)、居中，开间两侧各留 0.2。b=地下正常布局，p=地下停车场。
- 挂示例脚本`entity_event`。

- **住宅房间按flat tag分配(2026-12-09)**：原`room_residence`改名`room_flat`；住宅槽位都用`AssignRoomTag`/`ArrangeRowTag`按`flat` tag抽房间(退化成`room_flat`)，component不变，仍是整栋一个`component_residence`。一楼的餐厅也按`restaurant` tag抽(退化成`room_restaurant`)，不给component，每间用抽到的房间自己的。阳台、会议室、停车场仍按id分配。
- **屋顶房间**(2026-12-16)：三种布局都有，最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_residence_{wing,twin,array,array2}_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。
  wing的屋面层`fr`是一间屋顶房，范围和下面退台的那层对齐(x 0.1~0.9、y 0.2~0.9)；它下面那层由`fr-`换成`fr+-`(多了通屋顶的楼梯)。twin两个塔顶各一间；裙房顶没做。array的4~7号阳台`room_balcony`也有内饰了。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。下面的x、y是楼体开间、进深的比例，y=0是临街边。

**wing**(`kWingSchemes`)：

- `wing`：左右两翼，1楼到标准层。
- `center`：两翼之间退进去的中央核心(x 0.4~0.6、两边各多4m)，包括后面的电梯。
- `gate`：1、2楼临街凸出的门厅，和核心同宽，y 0~0.3。
- `top`：四周退进的最高住人层`fr+-`，连同屋面的女儿墙和楼梯小屋。

| `wing` 两翼 | `center` 核心 | `gate` 门厅 | `top` 退台顶层 |
|---|---|---|---|
| RenderWhite | PorcelainDark | StoneLight | WoodSlat |
| RenderCream | BrickBrown | StoneBeige | RenderWhite |
| PorcelainBeige | RenderClay | StoneDark | RenderWhite |
| RenderBlue | RenderWhite | StoneLight | AluSilver |

**twin**(`kTwinSchemes`)：

- `podium`：1、2楼的裙房，占满楼体。
- `west`/`east`：3楼起的两座塔(x以0.5分开)，连同各自的女儿墙和楼梯小屋。
- `bridge`：偶数楼`fe+-`中间那条空中连廊(x 0.4~0.6)的栏板；连廊地面是`terrace`。

| `podium` 裙房 | `west` 西塔 | `east` 东塔 | `bridge` 连廊 |
|---|---|---|---|
| StoneLight | TileBrick | TileBrick | AluDark |
| StoneDark | RenderWhite | RenderWhite | AluSilver |
| StoneBeige | RenderCream | RenderClay | AluDark |

**array/array2**(`kArraySchemes`)：

- `base`：1楼主体外墙。
- `main`：2楼起的主体，连同女儿墙。
- `balcony`：临街凸出的阳台(y 0~0.1)，从1楼到顶竖着成条。
- `tower`：后部的楼梯电梯塔(y 0.8~1，含旁边那段走廊)，连同屋顶的楼梯小屋。array是两座，array2是四座。

| `base` 首层 | `main` 主体 | `balcony` 阳台 | `tower` 楼电梯塔 |
|---|---|---|---|
| StoneLight | RenderCream | RenderWhite | BrickGrey |
| StoneDark | RenderWhite | AluDark | RenderGrey |
| StoneBeige | RenderSage | RenderWhite | PorcelainDark |
| RoughcastGrey | RenderClay | RenderWhite | BrickWhite |

- **铺地**：`pavement`和楼体空隙都是`PaverGrey`。
- **室内**：住宅类默认(`Interior::Residence`)，屋面、压顶、楼梯间、车库也由它登记。
- **室外布置**：住宅花园(`yard::Style::Garden`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_residence.cpp`不引用它(住宅园区的内部建筑用的是`building_residence_middle`，因为园区没有车行道)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
