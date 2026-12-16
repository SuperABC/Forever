# building_storage_solid.h / building_storage_solid.cpp

## 职责

`StorageSolidBuilding`(`building_storage_solid`)：固体仓库(2026-12-08)。只在工厂中密度分区(`AREA_INDUSTRY_MIDDLE`)上有权重，面积4000~16000平方随机。临街装卸场 + 一整排8m高的库房，库房(`room_storage_solid`)各生成一个固体仓库(`storage_solid`)，整栋一个`component_storage`，由仓储公司(`organization_storage`)经营。

## 关键设计

- **布局**(用户没给意见，我定的)：楼体=地块四周各让`kSideGap=0.2`；朝北看，北边(临街)`kYardDepth=2`(20m)是装卸场(只铺地面、不盖顶，tag `yard`)，其余是一整排库房(模板里一个row，门朝北，每间一扇6m宽大门)。`ArrangeRow`按面积切，每间开间约`kBayWidth=1.8`(18m)×库房进深。单层，层高0.8(8m)，不开窗。
- **模板**`preset_storage_solid_fg`：几何由`Saved/StorageSolidLayoutGen/gen_storage.py`生成(复用OfficeHighLayoutGen的`Level`)，标签由`Tools/Internal/Building/tag_layouts.py`打。行人导航：临街两侧(x比例0.1/0.9，中间被停车位占了)各一个节点连outside，装卸场里离库房门口0.3一条线，库房row和停车单间都连这条线。
  **停车位和车行导航是用户在编辑器里画的**(2026-12-08)：装卸场临街一条停车位矩形(x 0.2~0.8，进深0.8，开口朝南对着车道，direction 3；用户原画的是2，2026-12-08改)，车行线在y=1.2从西往东单向，西侧节点=车辆入口(`entrance`)、东侧节点=车辆出口(`exit`)(这两个标记是我补的，漏了会接不上路网)。停车位矩形上盖一个没墙的单间(single 0，四面整面开门)，`AssignRoom`成`room_empty`持有车位，`AssignParking(0,0,0,0.5,{"truck"})`只停货车、5m一个。生成脚本不生成停车位/车行导航，重新生成会覆盖，改模板直接改layout文件。
- **朝向**：有路的边里随机挑一条兜底(排序后随机)；偏好长边临街(装卸场沿长边，库房间数多)，偏好边有路才采用。
- **放不下就留空地**：库房进深<`kMinHallDepth=2`或沿街宽放不下`kMinBays=2`间时`layers=0`。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。材质名见同目录的`materials.py`，共用部分见`building_style.md`。

一整排库房是一个结构`storage`，外墙在`SteelBlue`/`SteelWhite`/`SteelGrey`/`BrickRed`里随机一种(`kSchemes`)。

- **屋面**：固定深灰防水卷材`RoofGrey`。
- **铺地**：装卸场`yard`和楼体空隙都是室外混凝土板`OutdoorConcrete`。
- **室内**：工业类默认(`Interior::Industry`)，库房按`warehouse`空间：清水混凝土墙、固化混凝土地、铝条板顶。
- **室外布置**：工业杂物(`yard::Style::Industry`，密度0.7)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`、`common/utility.h`；用字符串引用`room_storage_solid`/`component_storage`。
- 被谁依赖：`basic.cpp`注册(存在依赖`component_storage`、`room_storage_solid`、`room_empty`)。
