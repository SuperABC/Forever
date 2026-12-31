# vegetation.h / vegetation.cpp

## 职责

`Vegetation`是全图植被的统一存储：把四个宿主(路网/园区/建筑/绿化区)提交的`TreeRequests`(单棵/一排/一片，定义在
`Source/Dependence/map/feature.h`)按宿主参考系换算后展开成一棵棵`TreeInstance`（位置、绕Z轴旋转、最终缩放、
资产下标）。由`Map`持有（`Map::GetVegetation()`），UE层`UForeverVegetationFrameworkComponent`一次性
读出来按资产分组实例化渲染。

## 关键设计

- **随机规则只有这一份**——每棵树`yaw`在[0,2π)均匀随机；`scale = request.scale ×
  clamp(GetRandomNormal(1, 0.1), 0.8, 1.2)`(0.8~1.2正好是±2σ)。mod只描述"在哪里种几棵"，
  以后调整规则不用动任何mod。
- **展开规则**：`ExpandLine`沿线段均匀取`num`个点(含两端，`num==1`取中点)；`ExpandArea`在quad
  局部范围(中心原点、沿quad自己的轴向)均匀随机采样，再绕quad中心旋转`rotation`——和
  `Building::LocalToWorld`同一套cos/sin写法。
- **过滤交给Map**——`PlaceFilter`由调用方提供，默认是`Map::CanPlaceTree`：越界、格子有水面、
  格子有hatch(隧道口挖洞)都不种，过滤掉的点直接跳过(不补种)。路网mod设`filterRoadPlants=false`时
  路网的路树/路灯只丢掉出图的点(`CheckXY`)，不按水面/挖洞过滤；绿化区在`CanPlaceTree`之外
  还套一层`PointInPolygon`，多边形外不种。
- **植被在建筑、园区和绿化区都生成完之后统一展开(`Map::InitVegetation`)**——必须在`InitBuildings`之后，这时路网上
  Zone/Building/小路加的开口(`Road::GetOpenings`)、园区、建筑、房间都已经齐全。依次对路网
  (`roadnet->LayoutTrees()`，内部调`RoadnetMod::LayoutTrees(Core持有的roads)`再拷贝`mod->trees`)、每栋
  建筑、每个园区、每块绿化区调各自的`LayoutTrees`，再用`ExpandRequests(trees, frame, filter)`展开。四个宿主的区别只在
  `TreeFrame`：`toLocal`把宿主参考系里的PointParams换成宿主局部坐标，`localToWorld`换世界坐标，
  `rotation`是宿主旋转——路网是整张地图(ratio相对地图宽高、不旋转)，建筑是`QuadNorthPointToLocal`/`QuadLocalToWorld`，
  园区是`NorthPointToLocal`/`LocalToWorld`，绿化区是`GetBounds`包围盒的ratio+offset(不旋转)。单棵/一排两端直接换世界坐标；一片的两个对角先换局部坐标
  取矩形中心和尺寸，中心换世界坐标后按`rotation`在矩形内采样。只读遍历mod的容器，跨DLL安全。
- **资产去重**：`RegisterAsset(assetPath, animPath)`返回下标，`TreeInstance::assetIndex`指向`GetTreeAssets()`——UE层
  先把所有资产一次性加载好，静态网格合并成ISM批量添加实例，骨骼网格和Actor逐个按距离生成。Core不判断类型。
- **不存高度**——Z由UE层按`Map::SampleHeight`(含细化高度)现场取，不在Core里重复存一份。
- `id`从0递增，目前只供诊断/UE层映射使用；运行时的增删在UE层组件里做，Core这份是初始列表。

## 桥下(2026-12-21)

`Map::ClearPlantsUnderRoads(routes, plantHeight)`：交通建好之后(铁路线这时才铺好)UE调一次，只新开局，读档的植被来自存档、已经清过。
- 植物高度Core不知道(模型是UE资产)：`plantHeight(assetPath, animPath)`由UE按模型包围盒顶量好给(地图单位、未缩放，原点在根部)，每种资产只问一次；乘这株的最终缩放得到它的高度。
- 只查高度超过0.05(50cm)的植物：根=`SampleHeight`，顶=根+高度。头顶上的路面比根高0.05以上、又比顶低，就删掉这株。比的是路面高度，不扣桥板厚度。
- "头顶上的路面"：路网的每条路(半宽=路总宽/2)，加实例化、不借路网的线路轨道(半宽=轨道占地/2)，和桥墩的障碍同一套。每条每0.2切一小段，按格子索引；植物根所在的点落在某段的半宽内，就取那一点的路面高度比较。只看根的位置，不看树冠宽度。
- 隧道(路面比根低)、贴地的路(路面和根差不到50cm)都不会删。CoreTest/ModHost没有UE，不调，植被不受影响。

## 依赖关系

- 依赖：`map/feature.h`(Dependence)、`common/utility.h`(`GetRandom`/`GetRandomNormal`)。
- 被谁依赖：`map.h`(`Map::vegetation`)、`Source/Forever/Framework/ForeverVegetationFrameworkComponent`。

## 补充说明
- `RemoveIf(pred)`：拆除楼体/园区(`Map::DemolishAlongStrips`)时清掉范围内的树，返回删掉的棵数；树id不复用。
