# zone_residence.h / zone_residence.cpp

## 职责

`ResidenceZone`(`zone_residence`)：住宅园区，Basic 里唯一的一种园区(2026-12-06 把原来的 `zone_residence_high/middle/low` 三个合成这一个，沿用原来高密度那份的逻辑；中、低密度住宅区不再放园区)。只在高密度住宅区(AREA_RESIDENCE_HIGH)的lot里放，园区里放两栋住宅楼：用的是中密度住宅`building_residence_middle`(side/nshape)，因为园区只有人行内部道路、没有车行出入口，高密度的wing/twin带地下车库会连不上路网(2026-12-05改)。

## 关键设计

- **"一个本体独占一个mod实例"模型**：static的`Assign()`(决定占哪块lot、哪个方向、边距和进深)和非static的`Layout()`(围墙/大门/内部道路/内部建筑的实际布局)分开。
- **`Assign`**：只看高密度住宅区lot(`AREA_RESIDENCE_HIGH`)，**每块lot随机放0/1/2个**园区(`GetRandom(3)`)。目标面积固定`TARGET_ACREAGE`(20000)，换算成近似正方形边长；从WEST开始找第一个有边界路、临街长度够用的方向，第1个园区贴这条边的起点角(不居中)；第2个园区：这条边长度够2倍边长就贴另一端的角，否则换到正对的那条边的起点角，放不下时`RequestPlacement`失败、这个请求被跳过。不再看井字中心lot(`AREA_TEST`)，所以中心lot里没有园区了。请求给的沿路宽度和进深是**最小值**：`RequestPlacement`某一侧切完剩下的地不到3个单位(小路1+最小地块2)就不切，园区直接拉伸到那条边，所以实际占地可能比 `TARGET_ACREAGE` 开方的正方形更大。
- **`Layout`/`LayoutTrees` 按 quad 的实际尺寸排布**(不再假设正方形)：大门所在边长度、两个方向的半长、内部建筑沿路/垂直方向的尺寸、树线长度都从 `quad.GetSizeX/Y()` 取(大门朝西/东时北边长度取 Y)。
- **`Layout`**：大门放在`direction`这条边正中间(滑动双开门)，该边大门以外和其余3条边整段铺围墙(围墙网格`/Game/Asset/Basic/Zone/Mesh/SM_Fence_Residence`：每段2米、两端半根砖柱、矮砖墙上铁艺栏杆，`Tools/Internal/Props/fam_fence.py`生成；围墙进深`WALL_DEPTH`=0.2、大门开口宽固定`GATE_WIDTH`=0.8地图单位(8米，高度缩放`heightScale`=2.0，不再随园区边长变化)；大门用xjurfet双开门骨骼网格`SKM_Gate`+`ABP_Gate`(两扇拼成一个骨骼网格，需在UE里制作))；垂直于大门所在边的一条人行内部道路过大门贯穿到对面，把园区分成两半，每半一栋`building_residence_middle`。
- **`LayoutTrees`**：沿四面栅栏内侧每隔一段种一棵树，大门那一段让出来。坐标按"朝北"写，Core按大门方向旋转。西/东边从北角种到南角，南边各往里收一个间距避开已种的角，北边(大门边)分成大门两侧两段，开口两侧各再让出半个间距。
- **树的配置**用`#define`(`ZONE_TREE_*`网格路径/缩放/间距/内缩)，先给默认值，看过效果再调。
- 挂示例脚本`entity_event`(进出事件只发给这个实体自己的`Script`)，见`Resource/Story/entity_event.script`。
- **内部布局细节**：两栋内部建筑沿内部道路两侧各占一半，沿路方向长`0.6*side`、垂直方向深`0.6*(side/2)`，不贴围墙/内部道路；`roadIndices`记它贴着`internalRoads[0]`的哪一面，两半相反。

## 外观

- **铺地**：园区里建筑quad之外的地面(`gapMaterial`)是`PaverRed`，和中密度住宅的铺地一致。材质路径由`building_style::Material`拼，见`building_style.md`。
- **楼**：两栋内部建筑的外墙、室内由`building_residence_middle`自己配，见`building_residence_middle.md`。
- **室外布置**：住宅花园(`yard::Style::Garden`)，用`yard::Decorate`的园区重载。不能摆的范围：四周围墙和树、正中的人行路、两栋楼以及楼之间进出楼门的空地。见`building_yard.md`。

## 步道和装饰(2026-12-18)

- 中间的人行内部道路宽 4 米(`PATH_WIDTH`)，路面用自制步道`SM_Zone_Path`(`ZoneInternalRoadSpec::mesh/meshUnit/meshWidth`，主程序沿路铺)。
- 只铺园区 mod 声明的内部道路(中间的步道)，楼门口到步道不另铺路面(2026-12-18 用户定，原来两栋楼各有一条装饰支路)。
- 大门里面、开口东侧一间门卫亭`SM_Zone_GateHouse`，门朝步道；围墙内侧那圈树在这一侧往后让开。
- 步道两侧每 15 米交替一盏庭院灯`YardLamp`。
- 这些都加进院子摆件(`yard::Decorate`)的避让区。道闸`SM_Zone_Barrier`没有用上：住宅园区只有人行出入口。

## 依赖关系

- 依赖：`map/zone_mod.h`、`common/utility.h`(`GetRandom`)、`Lot`/`Quad`/`PlacementEmitFunc`(`geometry.h`)。
- 被谁依赖：`basic.cpp`注册(依赖表里声明依赖`ResidenceMiddleBuilding`)；`Core/map/zone.h`消费；各`config*.json`的`zone_mods`列出`zone_residence`。
