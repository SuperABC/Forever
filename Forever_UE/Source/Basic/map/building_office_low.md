# building_office_low.h / building_office_low.cpp

## 职责

`OfficeLowBuilding`(`building_office_low`)：办公楼(低密度)：只在办公楼低密度分区(AREA_OFFICE_LOW)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

- `outer`：回字形外圈的外墙，连同屋顶露台朝外的栏板。
- `court`：朝中庭的内圈外墙，连同屋顶露台朝中庭的栏板(北边中间那一段仍是`outer`)。
- `gate`：1楼北边东西两个门厅。
- `stair`：中庭北头的两部楼梯和2楼夹在中间的那间房，连同屋顶的楼梯小屋。

| `outer` 外圈 | `court` 内圈 | `gate` 门厅 | `stair` 楼梯 |
|---|---|---|---|
| ConcreteFair | WoodSlat | StoneLight | RenderGrey |
| BrickRed | RenderWhite | ConcreteBoard | RenderDark |
| LongBrickDark | RenderCream | StoneBeige | RenderClay |
| RenderWhite | WoodSlatDark | Slate | RenderGrey |

- **铺地**：中庭、入口的`pavement`和楼体空隙都是`PaverGrey`；屋顶露台`terrace`是石板`Flagstone`。
- **室内**：办公类默认(`Interior::Office`)，屋面、压顶、楼梯间、车库也由它登记。
- **室外布置**：办公庭院(`yard::Style::Office`)，中庭也摆，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册，依赖表声明所需的component/room/script)。
