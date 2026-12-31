# building_burger_factory.h / building_burger_factory.cpp

## 职责

`BurgerFactoryBuilding`(`building_burger_factory`)：汉堡厂。只在工厂高密度分区(`AREA_INDUSTRY_HIGH`)上有权重，面积4000~16000平方随机。地下一层车库，地上一层(层高20m)一整间汉堡车间(`room_burger_factory`，每间一条汉堡产线`manufacture_burger`)。整栋一个`component_burger_factory`，由汉堡厂公司(`organization_burger_factory`)经营，员工是汉堡工人(`job_burger_worker`，只有他们有"制作汉堡"选项)。

## 关键设计

- **布局**：用通用单体模板`preset_common_single_*`：楼体是一个大单间，地上两侧各留0.8宽的车道通地下坡道，南边正中一部楼梯。B1 `pg+`(两侧坡道、3块停车位、车行导航)、1F `fg-`(车辆入口/出口和下行坡道，没有往上的楼梯，地上只有这一层)。
- **地下车库**：整层一间`room_parking`，3块停车位都`AssignParking(-1, 0, i, 0.5, {"car", "truck"})`，5m一个、小车货车都能停。车库层高0.4(4m，货车能上下坡道)，车间层高2.0(20m)。
- **楼体**：地块四周各让`kSideGap=0.2`；楼体两边都不到`kMinBodySize=4`(放不下坡道+车道+车位)时留空地。
- **朝向**：有路的边里随机挑一条兜底(排序后随机)；偏好长边临街，偏好边有路才采用。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。材质名见同目录的`materials.py`，共用部分见`building_style.md`。

整个车间是一个结构`main`，外墙在`SteelWhite`/`SteelGrey`/`BrickRed`/`AluWhite`里随机一种(`kSchemes`)。

- **屋面**：固定浅灰防水卷材`RoofLight`。
- **铺地**：两侧车道`pavement`和楼体空隙都是沥青`Asphalt`。
- **室内**：工业类默认(`Interior::Industry`)：车间是白色彩钢板墙、绿色环氧地坪、铝条板顶；车库也由它登记。
- **室外布置**：工业杂物(`yard::Style::Industry`，密度0.7)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`、`common/utility.h`；用字符串引用`room_burger_factory`/`room_parking`/`component_burger_factory`。
- 被谁依赖：`basic.cpp`注册(存在依赖`component_burger_factory`、`room_burger_factory`、`room_parking`)。
