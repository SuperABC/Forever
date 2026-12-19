# building_commerce_low.h / building_commerce_low.cpp

## 职责

`CommerceLowBuilding`(`building_commerce_low`)：商店(低密度)：只在商店低密度分区(AREA_COMMERCE_LOW)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。启用Sample mod时，低密度商业区里还有它的`building_church`(教堂，权重0.15)。

## 两种布局(2026-12-07)

用户先看示意图再定的(超市改过一版：入口门厅居中、超市往后退0.1、去掉核心筒改成后排两条竖走廊+楼梯)。模板北=临街面，楼体占满地块、四周各留0.2(2m)空隙，偏好**长边**正对的路(原来是短边，改了)。
面积`RandomAcreage()=3000+3000*rand`(用户改，原来`4000*(1+rand)^2`)，min 3000、max 6000。材质见下面"外观"。

| 布局 | 模板 | 内容 |
|---|---|---|
| 大型单层超市 | `preset_commerce_market_pg+`(地下一层)、`preset_commerce_market_fg-`(1楼) | 1楼：两侧是停车场坡道口(8m宽、0.4H长，楼下坡道露天)，临街面正中是凸出来的入口门厅(12m宽，北墙中间开8m的门、两边留墙)，两侧退进去0.1H是门前铺地；**超市是一个大房间**(single 0，`room_market`，2026-12-09从room_shop换成专门的超市房间)，占满两条坡道之间、从0.1H一直到后场通道，北墙对着门厅开8m的门、南墙开两个6m的门进后场通道；后场通道(4m)后面是仓库排(row 0，`room_warehouse`，按300㎡切，每间一扇3m宽的门朝后场通道、外墙一扇3m宽1.5m高的高窗)，仓库排两头各一条4m宽的竖走廊，尽头是固定长度的折返楼梯(4m×6m，口朝北)。地下一层：照`preset_common_single_pg+`——整层一个停车大厅(single 0，`room_parking`)、两条坡道(西进东出)、中间一条车道、南北各一整排车位(对称，横向都是除去两部楼梯以后的宽度：离两头墙12m以内不放；2026-12-07用户让把南边两段合成一段、再让南北都改成这个宽度)，两部楼梯在南边两个角、正好在1楼竖走廊正下方(1楼那里楼板开洞)。层高：地下0.4、1楼0.6。整栋一个`component_market`(id 0，2026-12-11从`component_shop`独立出来，`organization_market`认领)，`AssignParking`按0.5切、`truck`和`car`都能停(同common_single)。没有电梯 |
| 单层路边摊 | `preset_commerce_stalls_<n>`(n=2~12，每个n一个模板) | 单层(层高0.4)，楼体中间一个摊位块：前后两排各n间，每排8m深，前排门朝北、后排门朝南，**只留背靠背那面墙**——其余三面墙都是整面墙大小的门洞(`[0,0,0,0,1,0,1,0]`，没有门楣门槛，渲染层就不生成墙)。每间摊位朝外那条边的两个角上各一根0.6m见方的柱子(corridor，四面墙，标签`outside_pillar`)，相邻摊位共用，柱子之间是没墙的檐下(corridor)；屋顶盖住摊位+柱子带。摊位块两头各留4m过道，前后是铺地广场(`pavement`)，行人从街上进前广场，绕两头到后广场。摊位都是single(固定间数)，所以柱子能对准分界：间数=round((开间-8m)/11m)，夹在2~12(2026-12-07用户让摊位面积翻倍，宽度从5.5m改成11m，进深不变)。每间摊位按`stall` tag抽房间(退化成`room_stall`)，不给component，各用抽到的房间自己的(`room_stall`自带`component_stall`)，2026-12-09 |

- **选布局**：超市要楼体开间≥50m、进深≥40m；路边摊要开间≥30m、进深≥22m；都能用时随机，都不能用退回路边摊。`small.roadnet`两个种子各13栋，超市3~5栋。
- **保证至少一个超市**(2026-12-13)：只靠上面的随机，全城可能一个超市都没有(超市是唯一卖汉堡的店，教学的商店一章也要用)。静态`Assign`在第一块放得下超市的低密度商业地块(`AREA_COMMERCE_LOW`)上`FindAdaptivePlacement`(开间≥5.4、进深≥4.4，含四周空隙)，只占空地一个角上开间≤8.4、进深≤6.4的一块(剩下的照常随机填)，显式占位；紧接着落地的这一栋`Layout`看到文件内的`forceMarket`标记就强制排超市(尺寸放不下超市时留给下一栋放得下的)。所有低密度商业地块都放不下就抛`DataException`。机场也在低密度商业区显式占地(`building_airport`的id排在前面先处理)，这里看到的是它占完以后的空地。
- **生成/检查**：一次性脚本，备份在`Saved/CommerceLowLayoutGen/`：`gen_cl.py`生成几何(标签由`Tools/Internal/Building/tag_layouts.py`打)、`check_cl.py`在多种楼体尺寸下核对几何/楼板/门/行人连通(含上下楼)/导航线穿墙/**车行导航(入口→每段车位→出口)**。用户手改模板后以手改为准。
- **验证**：游戏配置里启用了`building_commerce_low`(2026-12-07加的)；CoreTest route套件0孤立房间/0孤立车位。原来的`preset_lobby_linear_*`/`preset_circle_double_*`模板现在没人用了(没删)。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

**超市**(`kMarketSchemes`)：

- `hall`：卖场主厅和它后面的后场通道(y 0~0.75，除门厅)。
- `gate`：临街凸出的入口门厅。
- `store`：后排仓库和两头的竖走廊、楼梯井。

| `hall` 卖场 | `gate` 门厅 | `store` 仓库排 |
|---|---|---|
| AluWhite | AluRed | SteelWhite |
| SteelWhite | AluGreen | SteelGrey |
| BrickYellow | AluRed | SteelGrey |

**路边摊**(`kStallSchemes`)：

- `stall`：前后两排背靠背的那面墙，摊位里看到的也是它。
- `pillar`：摊位之间的柱子。
- `canopy`：棚顶四周的檐口；棚顶`roof`用同一种钢板。

| `stall` 背墙 | `pillar` 柱子 | `canopy` 檐口、棚顶 |
|---|---|---|
| BrickWhite | WoodSlat | SteelBlue |
| RenderCream | WoodSlatDark | SteelGrey |
| BrickRed | RenderWhite | SteelWhite |

- **铺地**：门前和广场的`pavement`、楼体空隙都是`PaverGrey`；摊位地面`floor_stall`水磨石`TerrazzoGrey`，棚底`soffit`白钢板`SteelWhite`。
- **室内**：商业类默认(`Interior::Commerce`)：卖场是白墙、浅色水磨石、铝条板顶(`market`空间)，仓库是清水混凝土墙、固化混凝土地(`warehouse`空间)，超市屋面、停车场也由它登记。
- **室外布置**：商业广场(`yard::Style::Plaza`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
