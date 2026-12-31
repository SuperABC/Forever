# building_commerce_high.h / building_commerce_high.cpp

## 职责

`CommerceHighBuilding`(`building_commerce_high`)：商店(高密度)：只在商店高密度分区(AREA_COMMERCE_HIGH)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。

## 外观

外墙标签是`outside_<结构>`，由`Tools/Internal/Building/tag_layouts.py`按`structures.py`里的矩形打(规则见`Tools/Internal/Building/README.md`)。每栋从成套配色里随机选一套，材质名见同目录的`materials.py`，共用部分见`building_style.md`。

**商场**(`kMallSchemes`)：

- `shop`：主盒外墙(外圈商铺、1楼车道两侧)，连同女儿墙。
- `gate`：1楼正中的主入口大厅，在临街两个核心筒之间。
- `tower`：三个核心筒(临街两个、对侧一个)露在外立面上的楼梯和电梯，从1楼一直到屋顶的楼梯小屋。

| `shop` 主盒 | `gate` 主入口 | `tower` 核心筒 |
|---|---|---|
| StoneBeige | GlassNavy | AluDark |
| PorcelainLight | GlassGreen | StoneDark |
| AluWhite | PorcelainDark | AluChampagne |

**双内街小楼**(`kLaneSchemes`，和`building_commerce_middle`的双内街同一套表，各存一份)：

- `main`：整个主盒，连同两头的核心筒、女儿墙和楼梯小屋。
- `gate`：1楼北排中间的入口大厅。

| `main` 主盒 | `gate` 入口大厅 |
|---|---|
| BrickRed | AluDark |
| StoneBeige | GlassNavy |
| TileWhite | TileTeal |
| ConcreteBoard | WoodSlat |

- **铺地**：`pavement`(车道、核心筒凹进去的空地)和楼体空隙都是`PaverGrey`。
- **室内**：商业类默认(`Interior::Commerce`)，屋面、压顶、楼梯间、车库也由它登记；各种店自己的墙地面由房间mod改。
- **室外布置**：商业广场(`yard::Style::Plaza`)，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册，依赖表声明所需的component/room/script)。
