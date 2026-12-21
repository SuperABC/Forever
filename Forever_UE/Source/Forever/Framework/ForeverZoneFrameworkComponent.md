# ForeverZoneFrameworkComponent.h / .cpp

## 职责

`GenerateZones(Map* inMap)`遍历`map->GetZones()`（`unordered_map<string,Zone*>`，寻址用，见
`Source/Core/map/map.md`"寻址"一节，遍历用结构化绑定`for (auto& [name, zone] : ...)`），对
每个`Zone`的`GetWalls()`（`vector<ZoneWallSpec>`，字段语义见
`Source/Dependence/map/zone_mod.md`）逐条调用`BuildWallSegment`铺围墙ISM实例。**这个组件
不画园区内部建筑**——`map->GetBuildings()`里的所有building（天然包含园区内部建筑）统一由
`ForeverBuildingFrameworkComponent`渲染，不按`GetParentZone()`是否为空分流成两个组件各画
一份。除围墙外还负责：进出检测碰撞盒（`BuildCollisionBox`）、园区自定义模型（`BuildDecorations`）、
（园区大门不在这里：改由`ForeverDoorFrameworkComponent`和其它门一起按距离流式加载。）

## 关键设计

- **`GetOrCreateWallISM`/围墙分段铺设算法照抄`ForeverRoadnetFrameworkComponent.cpp`的
  `GetOrCreateRoadISM`/`BuildRoadInstances`里的`tileRange`**(ISM同样不产生重叠事件)：同一个mesh路径复用同一个
  `UInstancedStaticMeshComponent`（`wallMeshInstances`，`TMap<FString,...>`缓存，逻辑完全
  照抄）；分段数量算法同样是"scaled unit落在`[0.75,1.5]*unit`区间内，取最接近`rangeLen/unit`
  的合法整数`n`"，每个实例沿长度轴缩放`actualSegLen/unit`倍。和Road的区别是围墙是直线段（不是
  Bezier曲线），不需要`Connection::GetPoint`/`GetTangent`的弧长参数化，直接线性插值端点即可；
  `n<=0`（这段长度连一节unit都铺不出来）直接跳过，不做退化兜底渲染（代码里标了TODO）。
- **`BuildWallSegment`自己重新实现了一遍"zone局部坐标(原点在矩形中心)转世界坐标"的旋转公式**
  （和`Map::ZoneLocalToWorld`同一套cos/sin写法），而不是调用`Map`的方法——`ZoneLocalToWorld`
  是`Map`的私有成员，Forever层拿不到，只能照抄公式（两边各自维护一份，改动时要注意同步）。
  `ZoneWallSpec`的局部坐标语义（参考边+margin+depth，进深`depthInward`控制往内/往外量）见
  `zone_mod.md`；"内"的具体朝向（WEST边的内是+X等）是本组件定的一个约定，围墙资产朝向
  对不上时，翻转`ZoneWallSpec::depthInward`就行，不需要改这里的代码。
  **围墙进深的中心线偏移必须用完整的`wall.depth`，不是`depth*0.5f`**——沿边方向的
  `marginStart`/`marginEnd`收缩量用的是完整的`depth`（贴墙角的一端缩进`WALL_DEPTH`，四个
  方向统一，不区分方向），如果进深方向的偏移只用一半，两个轴描述的"整体往里缩进depth"就对不
  齐，相邻两条墙的中心线端点会停在两个不同的点上，墙角会露出缺口（只有两个轴都用完整的`depth`才能让两条墙的
  中心线端点精确重合，缩进不够会交叉成"井"字，各缩一半会露出缺口）。
- **`GenerateZones`必须在`Map::InitZones()`跑完之后调用**，和其余Framework组件的
  `GenerateXxx(Map*)`模式一致，`AForeverFrameworkActor::BuildGenerationStages()`登记阶段的顺序负责保证。
- **进入/离开检测碰撞盒**：`GenerateZones`遍历完`GetWalls()`之后额外调一次
  `BuildCollisionBox(zone)`——真正的`UBoxComponent`+`OnComponentBeginOverlap`/
  `OnComponentEndOverlap`（不是手动Tick轮询），碰撞Profile用UE自带的
  `"Trigger"`预设。水平=Zone自己的Quad（不做尺寸调整，只有Room碰撞盒缩小0.01/Building
  碰撞盒放大0.01，Zone维持原样）；垂直=zone内部所有building的Z范围并集——遍历
  `zone->GetInternalBuildings()`，每个building按和`ForeverBuildingFrameworkComponent.cpp`
  的`ComputeFullZRange`同一个公式（不同翻译单元不能共用匿名namespace函数，这里用本文件
  专属的`ComputeBuildingFullZRange`重算一遍）算出Z范围，取全局min/max。**没有内部building
  的zone跳过、不创建碰撞盒**——没有意义的"内部"体验。Overlap回调只使用生成时预先烘焙好的
  园区名(`zoneBoxNames`，`zone->GetName()`)，绝不解引用`Zone*`/`Building*`/`Map*`（和
  `ForeverBuildingFrameworkComponent`的`EndPlay`野指针教训同一套安全原则），只发进出园区事件
  (`enter_zone`/`leave_zone`，经`UForeverStoryFrameworkComponent::BroadcastPlayerLocation`发给全局和该园区自己的`Script`)。`FindZoneNameOfBox`供`DescribeLocation`按碰撞盒反查园区名。

- **园区地面**——`BuildGround(zone)`：`GetGapMaterialPath()`非空时，在园区局部系里用园区quad减去所有内部建筑quad（旋转矩形；道路不扣，路面自己盖在上面），剩下的空隙做水平扫描：断点取所有障碍角点y和障碍边两两交点y，每个水平带里按左边界排序障碍区间，相邻障碍之间切出梯形，三角化成一块`UProceduralMeshComponent`（高`ZONE_GROUND_TOP`=20cm，和`BuildingElement`的gap条带顶面同高，`CreateMeshSection`开碰撞+`BlockAll`（平面三角网格，复杂碰撞当简单碰撞，角色踩在上面），正反绕序都加；**不投影**：贴地薄片的影子看不见，程序网格不是 Nanite，投影会走虚拟阴影的非 Nanite 路径）。注意不能整块铺：会盖住建筑1楼下地下室的楼梯口。
- **园区自定义模型常驻**——`BuildDecorations(zone)`对`Zone::GetDecorations()`静态网格用`ModProp::Place`
  各建一个Static组件常驻，骨骼网格和Actor交给`ForeverPropFrameworkComponent`按相机距离生成/销毁，摆法和`ABuildingElement::BuildDecorations`
  一致(缩放=资产原尺寸倍数，Z贴`ZONE_HEIGHT_EPSILON`地坪)。园区没有LOD，和围墙/大门一样常驻。
  园区的树不在这里画，走全图统一的`UForeverVegetationFrameworkComponent`。

## 依赖关系

- 依赖：`map/map.h`（`Map::GetZones()`）、`map/zone.h`（`Zone`，`GetWalls()`/
  `GetInternalBuildings()`/`GetAddress()`）、`map/building.h`（`Building`，算碰撞盒Z范围
  用）、`map/door.h`+`Element/DoorElement.h`（大门）、`ForeverStoryFrameworkComponent`（进出事件）、`map/geometry.h`（`FACE_DIRECTION`）、`Components/InstancedStaticMeshComponent.h`、
  `Components/BoxComponent.h`、`Kismet/GameplayStatics.h`、`Engine/Engine.h`。
- 被谁依赖：`Source/Forever/Framework/ForeverFrameworkActor.h/.cpp`
  （`GenerateZoneMesh()`阶段排在`GenerateRoadnetMesh()`之后，调用一次`GenerateZones`）。

## 内部道路路面(2026-12-18)

`BuildInternalRoad`：`ZoneMod::internalRoads`里每条带`mesh`的路，沿两端点之间按`meshUnit`分块(每块长度夹在0.75~1.5倍之间，同围墙)，横向按`width/meshWidth`缩放，高度贴园区地坪，和围墙共用ISM缓存。`mesh`为空的路只有导航、不画。
