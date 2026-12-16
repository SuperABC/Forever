# building_office_middle.h / building_office_middle.cpp

## 职责

`OfficeMiddleBuilding`(`building_office_middle`)：办公楼(中密度)：只在办公楼中密度分区(AREA_OFFICE_MIDDLE)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。

## 通用T型楼(2026-12-08)

照2026-12-07删掉的旧`preset_common_tshape_*`重做成通用模板(不限办公楼)，由`Forever_UE/Saved/OfficeMiddleLayoutGen/gen_tshape.py`生成，`Saved/OfficeHighLayoutGen/check_oh.py`(`ONLY=TSA,TSB`)在一组楼体尺寸下核对重叠、楼板、门、楼梯对接、行人连通、导航穿墙、敞向楼外的边。北=临街面，横杠沿北边(长边朝路，用户定)，竖杠往南伸。

- **几何(照旧tshape)**：横杠 = 北排房间 + 4m走廊 + 南排房间，两排进深改成`0.05H+4m`(旧的是0.1H，小地块只剩两三米)；竖杠宽`0.2W+4m`，正中4m走廊(从横杠走廊南边开始)两侧联排；两部8m宽楼梯在横杠南排、竖杠两边，两台电梯夹在楼梯和竖杠走廊之间，都朝北开门。1楼横杠北排正中是门厅(北墙开4m大门)，楼上那里是一间大办公室(single 0)。材质见下面"外观"。
- **两种1楼**：放得下(楼体开间>=5.5、进深>=4.9)就带地下一层停车场(A：`pg+`+`fg+-`)，放不下做没有地下室的T型(B：`fg+`，开间>=4、进深>=2.5，用户定)，再小留空地。楼上`fu+-`/`fu-`两种共用。
- **地下停车场(A)**：横杠两头各一条8m坡道，北头对着街(1楼那段在楼底下，往南伸出横杠4m到院子里)，西头进、东头出，都是南低北高。地下的车位、车道、行人导航是用户在编辑器里改过的(2026-12-08)：2排车位(0北排贴着楼梯电梯、1贴南墙)，按4m切成小汽车位；`gen_tshape.py`重新生成会覆盖`pg+`，别直接跑到Resource/Layouts(楼板/挖洞改过坡道后要单独同步)。上下楼的车行节点放在坡道正中、上下两层重合(height ±0.5)，配对一定对。
- **房间**：地上4~7层，每层6排联排办公室(row 0横杠北排西、1北排东、2南排西、3南排东、4竖杠西、5竖杠东，300m²一间(2026-12-11从200改)、各自一家公司)，2楼以上single 0是大办公室(2楼那间连带地下停车场)；两台电梯(井道0西、1东)通到最底层。
- **办公室按office tag分配(2026-12-09)**：所有办公室用`AssignRoomTag`/`ArrangeRowTag`按`office` tag逐间抽房间(退化成`room_office`)，**每层一个`component_office`**(componentId=层号)，一层的各种办公房间归同一家公司；组织按`roomTag`认它们(见`organization_video_company.md`)。地下停车场归最低一层有办公室的那家(L型1楼id 0、T型和中密度2楼id 1)。
- **屋顶房间**(2026-12-16)：最高的一层换成带上行楼梯的模板，上面再加一层屋面(`preset_common_tshape_fr`，层高0.4)：四面整面开洞、留约1.1m女儿墙的single(`roof` tag，退化成`room_roof`，component用占位的`component_empty`——用`component_office`会被视频公司当空壳公司认领)，楼梯出口是corridor三面墙加顶的小屋，导航`downstair→小屋门口→房间`接上。`layers`含这一层，电梯只到它下面那层。模板由一次性脚本从标准层推出来，之后以手改的为准。
  两间：横杠、竖杠。顶层由`fu-`换成`fu+-`。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

- `front`：横杠(占满开间，进深0.1H+12m)，连同女儿墙和两个楼梯小屋。
- `end`：往南伸的竖杠，连同女儿墙。
- `ramp`：1楼横杠两头的坡道口，伸出横杠到院子里的那一段(只有带地下停车场的A型有)。

| `front` 横杠 | `end` 竖杠 | `ramp` 坡道口 |
|---|---|---|
| PorcelainLight | LongBrickDark | ConcreteFair |
| PorcelainDark | LongBrickBeige | ConcreteFair |
| BrickRed | ConcreteFair | ConcreteFair |
| AluSilver | StoneDark | StoneDark |

- **铺地**：院子`pavement`和楼体空隙同一种，每栋在`PaverGrey`/`OutdoorConcrete`里随机。
- **室内**：办公类默认(`Interior::Office`)，屋面、压顶、楼梯间、车库也由它登记。
- **室外布置**：办公庭院(`yard::Style::Office`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；`room_office`/`room_parking`/`component_office`(`basic.cpp`依赖表)；模板`Resource/Layouts/preset_common_tshape_*.layout`。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
