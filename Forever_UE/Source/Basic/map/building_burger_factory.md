# building_burger_factory.h / building_burger_factory.cpp

## 职责

`BurgerFactoryBuilding`(`building_burger_factory`)：汉堡厂(2026-12-08)。只在工厂高密度分区(`AREA_INDUSTRY_HIGH`)上有权重，面积4000~16000平方随机。地下一层车库，地上2~4层，每层一整间汉堡车间(`room_burger_factory`，每间一条汉堡产线`manufacture_burger`)。整栋一个`component_burger_factory`，由汉堡厂公司(`organization_burger_factory`)经营，员工是汉堡工人(`job_burger_worker`，只有他们有"制作汉堡"选项)。原来高/中密度工业的两个0层占位建筑(`building_industry_high/middle`)同时删掉。

## 关键设计

- **布局**(用户让我定)：用现成的通用单体模板`preset_common_single_*`(原低密度工业建筑用过、车行导航和路线测试都验过)：楼体是一个大单间，地上两侧各留0.8宽的车道通地下坡道，南边正中一部楼梯。B1 `pg+`(两侧坡道、3块停车位、车行导航)、1F `fg+-`(车辆入口/出口、下行坡道)、中间层`fu+-`、顶层`fu-`。`fu+-`原来漏了往上的楼梯(导航节点和楼板洞都在)，2026-12-08照`fg+-`补上了同位置的楼梯，否则只能盖2层。
- **地下车库**：整层一间`room_parking`，3块停车位都`AssignParking(-1, 0, i, 0.5, {"car", "truck"})`，5m一个、小车货车都能停。车库层高0.4(4m，货车能上下坡道)，车间层高0.6。
- **楼体**：地块四周各让`kSideGap=0.2`；楼体两边都不到`kMinBodySize=4`(放不下坡道+车道+车位)时留空地。
- **朝向**：有路的边里随机挑一条兜底(排序后随机)；偏好长边临街，偏好边有路才采用。
- **材质**：外墙(模板里墙没有tag，用`FloorAssetSpec::wallMaterial`，各层同一种)在`Red_Brick_Wall`/`Building_Wall_Brick_Yellow`/`Smooth_Concrete_Wall`/`Rough_Concrete`里随机一种；室外车道(`pavement`)和楼体空隙`Damaged_Asphalt`，屋顶(`roof`)`Rough_Concrete`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`、`common/utility.h`；用字符串引用`room_burger_factory`/`room_parking`/`component_burger_factory`。
- 被谁依赖：`basic.cpp`注册(存在依赖`component_burger_factory`、`room_burger_factory`、`room_parking`)。
