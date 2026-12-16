# building_office_high.h / building_office_high.cpp

## 职责

`OfficeHighBuilding`(`building_office_high`)：办公楼(高密度)：只在办公楼高密度分区(AREA_OFFICE_HIGH)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
## 两种布局(2026-12-08，用户review过草图)

模板都由`Forever_UE/Saved/OfficeHighLayoutGen/gen_oh.py`生成(北=临街面)，`check_oh.py`在一组楼体尺寸 x 地下2~4层下核对重叠、楼板、门、楼梯对接、行人连通和导航穿墙。只画了行人导航；标签由`Tools/Internal/Building/tag_layouts.py`打，材质见下面"外观"。

- **层数**：地下2~4层(层高4m)，地上办公8~22层(1楼L型5m、塔楼6m，其余4m)。地下第k层：奇数层(B1/B3)用`po`、偶数层(B2/B4)用`pe`，最底层用`+`版本(楼梯不往下、楼板不开洞)。
- **车库坡道(两种布局同一套规则)**：坡道/车道宽8m(2026-12-08用户从5m改)。奇数层的坡道贴着两条边，偶数层往里退一条车道、方向反过来，贴边那条就是车道；车从一段坡道下来在尽头掉头进下一段。坡道正上方那一层的楼板开洞(最底层没有)。坡道所在层的天花板不盖坡道、地板垫在坡道下面。
- **选布局**：楼体开间、进深都大于6.0(地图单位，用户定；最早是7.5，地块短边多在53~77m，L型几乎出不来)且有路的朝向里，L型和塔楼各一半概率；L型优先选模板西边也有路的朝向(转角地块，两翼对着两条路，`TemplateWest`)。放不下L型就用塔楼(塔楼优先短边朝路，2026-12-08用户改)。
- **L型`preset_common_lshape_*`**(通用模板，不限办公楼，2026-12-08用户改名)：两翼固定宽24m(2026-12-08用户：按比例的话长边会被拉得很宽)，中间4m走廊、两侧各10m、两侧联排办公室(300m²一间(2026-12-11从200改)，联排只在门对面的外墙开窗、两头侧墙不开，每间一家公司；1楼北翼北排整排一家公司，地下停车库也归它)。北/西外墙离模板边3m，转角正方形外面一圈"方框"(四根角柱+每层顶上0.6m的梁，只保留楼外的部分，不进室内)。转角正方形(24x24)1楼是门厅(两组楼梯电梯之间留下的西北那块(10x16)上，北、西墙各一个3m大门)、楼上是走廊，两组楼梯电梯(楼梯4x10+两台电梯4x5，拼成8x10)对齐它的东北角、西南角。北翼东头让出两排车道16m、西翼南头让出10m，1楼两翼走廊尽头的端墙各开一个3m的门(楼上是窗)；院子东侧入口坡道在离南边24~48m、南侧出口坡道在离东边24~48m(固定距离，东南角留给车掉头、进本层停车位；楼体小时东侧坡道口会伸到北翼旁边的车道里)，1楼坡道口带顶棚，顶棚两侧和不通车那头有墙。顶层办公层上面多一层`fr`：只有方框和方框范围的矩形屋顶。行数：0北翼北排、1北翼南排、2西翼西排、3西翼东排；地下single 0=停车大厅；地下室西、北两边贴着地上楼的外墙(楼梯电梯)，方框那3m不往下挖。电梯井道0/1东北组、2/3西南组。
- **底座塔楼`preset_office_t_*`**：核心12x12在正中(两部楼梯背靠背，北梯门朝北、南梯门朝南；东西各4台电梯门朝外，井道0~3西列、4~7东列)。横竖都按0.15/0.15/0.4/0.15/0.15分：3楼以上塔楼0.15~0.85，南北两条大公共办公区(single 0北、1南)，中间一排西/东小办公室(row 0/1，300m²一间)和走廊环；2楼核心北侧0~0.3整条挑空(和1楼大厅连成两层高)，小办公室在最外侧0.15(row 0/1)，中间走廊0.15~0.85，南侧0.7~1大公共办公区(single 0)；1楼整层大厅，北边左右两侧各隔出一条8m车道(西进东出)，坡道在0.15~0.4，北边留0.15给车拐弯。地下核心在正中，停车大厅按核心东西边线分成西(single 0)、东(single 1)两半，靠核心那面墙整面打开。
- **车行导航(2026-12-08)**：地下室的车位和车行导航是用户在编辑器里画的，1楼是`Saved/OfficeHighLayoutGen/vehicle_nav.py`补的(L型南侧坡道进、东侧坡道出，入口走东侧车道靠西那条、出口贴东边；塔楼西进东出)。引擎按"最近的先配"配上下层的upstair/downstair，L型两条坡道端头都挤在东南角会配错，所以上下楼节点都放在坡道正中间：下层标upstair(height +0.5)、上层标downstair(height -0.5，1楼是-0.2/层高)，两个点在空间里重合。车位按4m切，车由Traffic按所有权分配(测车行导航时开局预置的sedan已去掉)。**`gen_oh.py`会覆盖这些手画的导航，别再整套重新生成地下室/1楼。**
- 面积/`GetPower`不变(8000~16000，只在`AREA_OFFICE_HIGH`)。

- **办公室按office tag分配(2026-12-09)**：所有办公室用`AssignRoomTag`/`ArrangeRowTag`按`office` tag逐间抽房间(退化成`room_office`)，**每层一个`component_office`**(componentId=层号)，一层的各种办公房间归同一家公司；组织按`roomTag`认它们(见`organization_video_company.md`)。地下停车场归最低一层有办公室的那家(L型1楼id 0、T型和中密度2楼id 1)。
- **屋顶房间**(2026-12-16)：最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_common_lshape_fr、preset_office_t_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。
  L型的`fr`保留原来的方框，加了三间：方框底下的转角(有顶，不算露天)、北翼、西翼；底座塔楼核心筒在正中，分南北两间。顶层由`fu-`换成`fu+-`。塔楼2楼外圈的低屋顶没做。楼梯小屋贴着女儿墙(塔楼是贴着两间之间的矮墙)的那一段，矮墙断开，免得两面墙重叠。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

**L型**(`kLSchemes`)：

- `corner`：西北角24x24m的转角块，连同它上面的矮墙和两个楼梯小屋。
- `north`/`west`：北翼、西翼，从转角块往东、往南伸，连同各自的女儿墙。
- `frame`：转角块外面一圈方框(角柱、每层的梁、屋面层那一圈)。
- `canopy`：1楼院子里两个车库坡道口的顶棚。

| `corner` 转角块 | `north` 北翼 | `west` 西翼 | `frame` 方框 | `canopy` 坡道顶棚 |
|---|---|---|---|---|
| GlassNavy | StoneLight | StoneLight | ConcreteFair | AluSilver |
| GlassGreen | PorcelainDark | PorcelainDark | ConcreteFair | AluDark |
| StoneDark | LongBrickBeige | LongBrickBeige | AluWhite | AluWhite |
| AluChampagne | PorcelainBeige | StoneBeige | ConcreteBoard | AluChampagne |

**底座塔楼**(`kTowerSchemes`)：

- `podium`：1、2楼的底座，占满楼体，包括1楼两条车道的隔墙。
- `tower`：3楼起的塔身(两个方向都是0.15~0.85)，连同女儿墙。
- `core`：屋顶正中核心筒的楼梯小屋。

| `podium` 底座 | `tower` 塔身 | `core` 楼梯小屋 |
|---|---|---|
| StoneDark | GlassNavy | AluDark |
| StoneLight | AluSilver | RenderGrey |
| MarbleBlack | GlassGreen | AluDark |
| PorcelainBeige | AluChampagne | RenderWhite |

- **铺地**：`pavement`和楼体空隙同一种，每栋在`PaverGrey`/`OutdoorConcrete`里随机。
- **室内**：办公类默认(`Interior::Office`)，屋面、压顶、楼梯间、车库也由它登记。
- **室外布置**：办公庭院(`yard::Style::Office`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；`room_office`/`room_parking`/`component_office`(`basic.cpp`依赖表里声明)；模板`Resource/Layouts/preset_common_lshape_*.layout`、`preset_office_t_*.layout`。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
