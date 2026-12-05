# building_residence_high.h / building_residence_high.cpp

## 职责

`ResidenceHighBuilding`(`building_residence_high`)：住宅(高密度)：只在住宅高密度分区(AREA_RESIDENCE_HIGH)上有权重。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂/Mohar的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，偏好边随机抽到的一侧没路时会换同一对的另一侧(`ResolvePreferredDirection`)，**只有两侧都没有非空条目时才保留兜底方向**。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场/Mohar的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- **住宅/商店/工厂/办公楼各拆成高/中/低三个注册的mod**，共12个，类名`ResidenceHighBuilding`等：`building_{residence,shop,factory,office}_{high,middle,low}`。**每个类完全独立实现，没有共用基类**：各自有自己的`Layout()`、`Assign`、`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`、`GetPower`和命名计数器；目前同一类型的三档以及办公楼与住宅，逻辑都是同一份的拷贝，以后各自改，互不影响。
- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。
- 下面`ResidenceBuilding`/`CommerceBuilding`/`IndustryBuilding`几节描述的是对应类型**当前（三档共同）的逻辑**，指的是三个档次各自那份拷贝。

## ResidenceBuilding

- `GetPower`：由三档子类各自决定(见上)。`RandomAcreage()=2000*(1+rand*2)^2`，`GetAcreageMin()=2000`，`GetAcreageMax()=18000`。`Assign()`空实现。
- 住宅高密度的**`Assign`**：在井字中心lot(`AREA_TEST`)上依次试4个方向，用`FindAdaptivePlacement`找12x8(沿路x纵深)的自由子块，贴边起点角占位(余量全给`marginEnd`)，保证开局有住宅和可控市民；与火车站/机场共存(它们先占的空间自动避开)。
- 住宅高密度(`ResidenceHighBuilding`)的面积：`RandomAcreage()=4000+12000*r²`(r 为 0~1 均匀随机，4000~16000 按平方随机、偏向小面积)，`GetAcreageMin()=4000`，`GetAcreageMax()=16000`。
- `ResidenceHighBuilding::Layout()`(2026-12-05改)：**只有 wing/twin 两种布局，等概率选**(side/nshape 挪到了`building_residence_middle`)；`Layout()` 先做两种共用的部分(entity_event、direction 兜底、偏好方向=长边正对的路(仅对应边界路存在时采用)、`gapMaterial`=Damaged_Asphalt_vb1jcedg，和 wing/twin 的 `pavement` 一致)，再调私有的 `LayoutWing/Twin`。标签材质(2026-12-05)在两个函数里各自登记，都是`/Game/3rdParty/Megascans/Building/<文件夹>/<文件夹>`(和文件夹同名的材质实例，1K贴图)(`MegascansMaterial(文件夹)`拼路径)，`inside_*`不登记(退回默认材质)：wing＝`outside_center`→Stucco_pgcffjp0、`outside_gate`→Building_Wall_Brick_Yellow_thklcbdk、`outside_wing`→Rough_Painted_Surface_sbzkzsp0、`pavement`→Damaged_Asphalt_vb1jcedg、`roof`→Roughcast_Wall_ulmkcf3g；twin＝`outside_base`→Rough_Concrete_Floor_vknhaf3、`outside_stick`→Granite_Tiles_Facade_ukfkbbvfw、`outside_corridor`→Dirty_Concrete_Floor_tjencicew、`pavement`→Damaged_Asphalt_vb1jcedg、`corridor`(fe+-中间走廊那块地面)→Rough_Concrete_Floor_vknhaf3。**wing**＝地下1层 `pg+`(停车库)、地上12~17层(顶上一层只有屋面 `fr`，次顶 `fr-`)，进深≤4，2 台电梯到 `fr-`；**twin**＝地下1层 `pg+`、地上12~17层(1楼 `fg+-`、2楼 `fl+-`、3楼起奇数楼 `fo+-`/偶数楼 `fe+-`)，进深≤4，row 面积200(1、2楼的 row 面积400；1楼 row 是 `room_restaurant`，用 `ArrangeRowEach`，每个餐厅房间独立一个 `component_restaurant`；2楼 row 仍是住宅；1、2楼各2个 single 是 `room_meeting`/`component_meeting` 党派会议室，不再是住宅)，2 台电梯。两者的 `footprint` 都是朝向轴进深封顶(地块没这么深就占满)、居中，开间两侧各留 0.2。b=地下正常布局，p=地下停车场。
- 挂示例脚本`entity_event`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_residence_low/middle.cpp`不引用它(高密度园区`zone_residence_high`的内部建筑2026-12-05改用`building_residence_middle`，因为园区没有车行道)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
