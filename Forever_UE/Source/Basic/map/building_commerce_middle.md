# building_commerce_middle.h / building_commerce_middle.cpp

## 职责

`CommerceMiddleBuilding`(`building_commerce_middle`)：商店(中密度)：只在商店中密度分区(AREA_COMMERCE_MIDDLE)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
- **商店(中密度 `CommerceMiddleBuilding`)**(2026-12-07重做，原来用的`preset_common_tshape_*`已删，高密度的兜底小楼也改用这里的双内街)：见下面"三种布局"。面积：`RandomAcreage()=8000+8000*rand`(2026-12-07用户改，原来`4000*(1+rand)^2`)，min 8000、max 16000。

## 三种布局(2026-12-07)

用户从示意图里挑的：不带中庭(高密度商场才有中庭)，只有商店和餐厅、没有仓库。模板北=临街面，朝向偏好长边正对的路。
**楼体**(2026-12-07用户定，原来是占满地块、四周各留2m)：进深方向前后各留地块进深的10%空地(`kMargin`)；地块开间/进深>2(`kMaxAspect`)时楼体开间裁成楼体进深的2倍、居中，否则开间也左右各留10%。两种情况在2:1处正好接上(0.8×开间=2×0.8×进深)。空地铺`gapMaterial`。
走廊(5m)、核心筒(10m宽：电梯3m+折返楼梯4m+电梯3m，井道进深6m，前面是电梯厅)、入口大厅(12m)、横廊(8m)是**固定尺寸**(模板里的偏移)，店铺进深按楼体**比例**走，所以楼体多大都能用。
没有地下室，层高0.4，**顶层整层是餐厅**(`restaurant` tag，退化成`room_restaurant`)，其余楼层是商店(`shop` tag，退化成`room_shop`)；房间全是联排，`ArrangeRowTag`按300㎡切、逐间抽房间，不给component，每间用抽到的房间自己的component(同商场，2026-12-09)。
每个模板都是两个核心筒、4台电梯(井道0~3，所有层位置一样)，`AssignElevator`从1楼通到顶层。

| 布局 | 模板 | 层数 | 结构 |
|---|---|---|---|
| 双内街 twinlane | `preset_commerce_twinlane_{fg+,fu+-,fu-}` | 3~5 | 南北各一排店(进深0.2H)，中间两条内街夹着一排背靠背的岛铺，岛铺正中一条横廊把两条街连起来；1楼北排中间是入口大厅。两个核心筒占岛铺两头的整段进深：西头的电梯厅接北街、井道在南端，东头的反过来接南街 |
| 退台 terrace | `preset_commerce_terrace_{fg+,fu+-,fu-}` | 固定3 | 1楼和双内街一样(但核心筒在背街两个角，电梯厅接南街、井道贴南墙)；2楼从岛铺中线(y=0.5H)往后，前半是1楼屋顶露台；3楼只剩南街+南排(餐厅)，南街朝北整面敞开，前面是2楼屋顶露台，能从南街直接走上去 |
| 错位叠盒 stack | `preset_commerce_stack_{fg+,east_fu+-,west_fu+-,east_fu-,west_fu-}` | 3~5 | 每层一个0.75W宽的盒子，1、3、5楼靠西，2、4楼靠东；盒子里北排店+走廊+南排店。两个核心筒在南排、放在所有层都重叠的中间半段(x=0.25~0.75W)的两头，井道贴南墙。上一层没盖住的下层屋顶是露台(栏板)，走廊尽头开门出去；1楼东边是2楼悬挑下面的人行地面(`pavement`) |

- **选布局**(楼体开间=垂直于朝向的边，进深=沿朝向的边)：进深≥5(50m，2026-12-07用户定，原来55m)时双内街、退台可选；进深≤10(100m，2026-12-07用户让放宽，原来70m；进深100m时南北两排店深约47m)且开间≥4.8(48m)时错位叠盒可选；在可选的里等概率随机。都不行时(又浅又窄)：进深≥3.5(35m)退回双内街，再浅退回错位叠盒。
  阈值是生成脚本的检查脚本里各尺寸跑出来的：错位叠盒开间4.8(48m)时中间只剩一间4m宽的店，再窄两个核心筒就把中间半段占满了；双内街进深不到约31m时电梯厅会被挤没。
  面积函数用户同日改成`RandomAcreage()=8000+8000*rand`(8000~16000线性随机，min 8000、max 16000)，见下面的验证数字。
- **模板里每层row的个数**写死在`building_commerce_middle.cpp`的`FloorTemplate`常量里(双内街7/6/6，退台7/2/1，错位叠盒1楼4、其余3)，改模板要同步。
- **露台**：退台2楼的露台、错位叠盒的露台是corridor元素，临空的边是栏板(整面墙只留下面1.1m)；退台3楼和错位叠盒的露台有行人导航点，能走上去；退台2楼的露台只挨着店的外墙，走不上去。
- **生成**：14个模板由一次性脚本生成(不在仓库里，备份在`Saved/CommerceMiddleLayoutGen/`：`gen_cm.py`生成、`check_cm.py`在多种楼体尺寸×层数下核对几何/楼板/门/行人连通/导航线穿墙、`sheet.py`出图)；外墙窗、走廊临外的墙、楼板都按几何自动推。标签由`Tools/Internal/Building/tag_layouts.py`打。用户之后在编辑器里手改的话以手改为准，别整套重新生成。
- **验证**：游戏配置里启用了`building_commerce_middle`(2026-12-07加的)，`small.roadnet`两个种子各7栋，三种布局都出现，route套件0孤立房间。
- **屋顶房间**(2026-12-16)：三种布局都有，最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_commerce_{twinlane,terrace,stack_east,stack_west}_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。退台、叠盒的楼梯小屋贴着屋面南边，女儿墙在小屋那一段断开。
- **露台**(2026-12-16，用户要求做成带桌椅、可晒太阳的)：退台2、3楼和错位叠盒2楼起，伸出来的那块由corridor改成single 0，放`room_terrace`(`terrace` tag，`component_empty`)。退台2楼的露台原来走不到，现在联排西端让出4m宽的通道接过去。退台顶层模板由`fu-`换成`fu+`(能上屋顶)。叠盒里被上面盒子盖住的露台不算露天。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

**双内街**(`kLaneSchemes`)：

- `main`：整个主盒，连同两头的核心筒、女儿墙和楼梯小屋。
- `gate`：1楼北排中间的入口大厅。

| `main` 主盒 | `gate` 入口大厅 |
|---|---|
| BrickRed | AluDark |
| StoneBeige | GlassNavy |
| TileWhite | TileTeal |
| ConcreteBoard | WoodSlat |

**退台**(`kTerraceSchemes`)：三级盒子一级一种，露台栏板跟它下面那一级走。

- `first`：1楼，连同2楼露台的栏板。
- `second`：2楼，连同3楼露台的栏板。
- `third`：3楼，连同女儿墙和楼梯小屋。
- `gate`：1楼的入口大厅。

| `first` 1楼 | `second` 2楼 | `third` 3楼 | `gate` 入口大厅 |
|---|---|---|---|
| BrickGrey | BrickYellow | RenderWhite | AluDark |
| Slate | PorcelainBeige | WoodSlat | AluDark |
| StoneDark | StoneLight | RenderWhite | GlassNavy |

**错位叠盒**(`kStackSchemes`)：东西两种盒子各一种，露台栏板跟它下面那个盒子走，女儿墙和楼梯小屋跟最上面那个盒子走。

- `west`：靠西的盒子(1、3、5楼)。
- `east`：靠东的盒子(2、4楼)。
- `gate`：1楼的入口大厅。

| `east` 东盒 | `west` 西盒 | `gate` 入口大厅 |
|---|---|---|
| WoodSlat | PorcelainLight | StoneDark |
| BrickBrown | RenderWhite | AluDark |
| AluChampagne | ConcreteFair | GlassGreen |

- **铺地**：`pavement`(叠盒1楼悬挑下面)和楼体四周空地同一种，每栋在`PaverGrey`/`PaverRed`里随机；露台`terrace`是石板`Flagstone`。
- **室内**：商业类默认(`Interior::Commerce`)，屋面、压顶、楼梯间也由它登记；各种店自己的墙地面由房间mod改。
- **室外布置**：商业广场(`yard::Style::Plaza`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
