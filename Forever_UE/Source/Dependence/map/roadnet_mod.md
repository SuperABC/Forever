# roadnet_mod.h / roadnet_mod.cpp

## 职责

`RoadnetMod`定义路网布局方案Mod必须实现的业务接口：产出`Node`/`Intersection`/`Road`/`Lot`，以及隧道口挖洞、路面贴地、行道树、路灯请求。车道级导航图、路口mesh、路中间加Node分裂车道的设计见`Source/Core/map/roadnet.md`。

## 关键设计

- **一次只有一个路网布局方案生效**，不是Terrain那种`GetPriority()`多mod叠加分发——单选由Core的`Config::GetUniqueConceptMod("Roadnets")`给出，见`roadnet_factory.md`。
- **`DistributeRoadnet`有`getTerrain`/`isConstruction`/`getWater`/`getHeight`四个只读回调(`isConstruction`2026-11-21加入：该element是否可建设(3x3范围内高度一致的平地，**不保证高度为0**，抬高的平台也算；只想在z=0上建的mod用`getHeight`自己判断)，见`Source/Core/map/map.md`"可建设标记"；`getTerrain`始终是原始地形名，不会再返回`"construction"`)，没有`setTerrain`/`setHeight`**：道路高度由mod自己决定。默认可固定Z=0(隧道段用固定`TUNNEL_HEIGHT`常量下探，见`JingRoadnet`)，也可用`getHeight(x,y)`(地图element单位的连续坐标，含细化高度)采样山表面高度作为路面Z，再用`AddTerrainFit`把地形贴到路面上。`JingRoadnet`靠`getTerrain`探测`mountain`/`ocean`判断隧道/抬升，`getWater`目前未被用到。
- **`nodeStaticCount`**：mod实现必须在`DistributeRoadnet`开头第一步调`Node::SetCount(nodeStaticCount)`(跨DLL的`Node` id计数器同步)，构造的所有`Node`/`Intersection`/`Road`都必须通过`externs`/`intersections`/`roads`/`lots`四个成员返回，不能留下"野"实例，否则宿主和mod的id计数器不同步，后续深拷贝会拿到重复id。
- **`greens`是`vector<GreenSite>`**：路网指定的绿化多边形，`GreenSite{xy(扁平顶点), links(vector<Link{edge, road}>，多边形边下标+连的路在`roads`里的下标), modId(指定的green mod id，空=Core按权重随机), lots(2026-12-21：和顶点等长，第i项=边i相邻的地块在`lots`里的下标，-1=没有；可以为空)}`；`Roadnet::DistributeRoadnet`拷贝时把`road`下标翻译成自己的`Road*`(越界的link丢弃)，`lots`翻译成`Lot*`(越界=nullptr，长度不对整组不要)。Core的`Map::InitGreens`读它，见`Source/Core/map/map.md`和`green.md`。
- **`presets`(2026-11-21)是`vector<PlacementPreset>`**：路网指定的园区/建筑预设，`{lotIndex(lots下标), modId, direction(0西1东2北3南，矩形贴靠的有路的边), x0,x1,y0,y1}`，矩形在**顶层lot本地坐标系**(原点=缩进后lot的西北角，x向东y向南，单位=地图element)。是园区还是建筑由Core查Factory决定：`ZoneFactory`已注册且启用这个`modId`就按园区，否则按建筑，不看id格式(`zone_`前缀没有特殊含义)。`Roadnet::DistributeRoadnet`把lotIndex解析成`Lot*`(越界丢弃)，`Map::PlacePresets`在`InitZones`开头先于所有Assign按顺序放，见`map.md`。
- **`lots`是`vector<Lot>`，边界`Road`映射记在每个`Lot`自己身上**(`Lot::SetBoundaryRoad`/`GetBoundaryRoads`，键是`FACE_DIRECTION`0-3，缺失=那一侧没有路；`Lot`构造函数的可选`boundary`参数等价于构造后逐个`SetBoundaryRoad`)。不存边界`Intersection`映射：车行/行人导航图直接挂在`Road`/`Intersection`上(`Source/Core/map/roadnet.h`的`RoadJunction`)，不经lot中转。
- **边界`Road*`必须指向`this->roads`里的同一个元素，不能是独立拷贝**：Zone/Building裁剪Lot空间时(`Lot::SplitWithPath`)会通过这个指针给"大路"加`RoadOpening`，独立拷贝会让开口加不到真正被渲染的那条路上(PIE里看不到开口)。实现方要保证指针有效：取地址前必须把所有往`roads`增长的调用做完，`vector`扩容会让之前取的地址失效，做法见`roadnet_jing.md`的`makeBoundaryRoad`。
- **车道/开口数据挂在`Road`自己身上**(`vehicleLanes`/`parkingLanes`/`pedestrianLanes`/`openings`，见`geometry.h`)，`RoadnetMod`只负责产出`Road`实例。
- **桥墩**：`AddPier(mesh, chains, defaultSpacing, minSpacing, radius)`镜像`RouteMod::AddPier`，把一个`PierRequest`追加进`piers`（链按值存，Core用`Roadnet::PlacePiers`深拷贝后选位，见`Core/map/pier.md`）。要求链是路面中轴线(`Connection`)，端点Node沿用对应`Road`的Node（保留id），Core据此把链自己的路段从障碍里排除。`mesh`空串用UE默认圆柱。
- **挖洞/贴地**：`AddHatch`/`AddTunnelHatch`/`AddTerrainFit`三个非虚工具方法只是转调`geometry.h`的`BuildHatch`/`BuildTerrainFit`(`RouteMod`火车铺轨共用同一份实现)。
  - `AddHatch(connection, t1, t2, width)`：取`connection`在`[t1,t2]`两端的点，中点定位、连线方向定朝向、弧长定长度、`width`定宽度，包成`TerrainHatch`追加进`hatches`。消费方`ForeverTerrainFrameworkComponent::BuildLevel`的`clipGridCell`对"这个格子有hatch"的格子挖洞，隧道口靠这条规则在山体上挖出缺口，否则隧道段被实心地形挡住，见`Source/Forever/Framework/ForeverTerrainFrameworkComponent.md`。
  - `AddTunnelHatch`：隧道口专用，`TerrainHatch`带`wall=true`、`floorStart/floorEnd`=`connection`在`t1/t2`处的路面高度，UE层据此在洞的两条长边生成竖直侧壁；其它挖洞一律用`AddHatch`。`connection`在平面上是弯的时，`BuildHatch`按约1单位切成直弦各出一个洞(洞沿曲线走，端墙只给首/尾那一段)；直的(含只有高度起伏的)整段一个洞(2026-12-04，路网隧道口和火车隧道口同一套)。
  - `AddTerrainFit(connection, t1, t2, width, falloff)`：沿`[t1,t2]`按弧长约0.5单位一个点采样成路面中轴折线(x,y,z，z=Node Z即路面高度)，连同`width`(路面整宽)和`falloff`(边缘向外渐变回原地形的距离)包成`TerrainFitRequest`追加进`terrainFits`。存折线而不是`Connection*`，因为mod的`roads`会扩容、指针失效。宿主`Map::InitRoadnet`把请求交给`Map::ApplyTerrainFits`，路面比地形高就填、低就切，见`Source/Core/map/map.md`"地形贴合"。
- **`pathRoadMaterial`**：Zone/Building裁剪`Lot`自由空间时每次真正的切分都会自动生成一条1单位宽的小路(`Lot::SplitWithPath`)。小路不走"按左右车道数选`default_x_x_x`资产"的管线(0.3车行/0.2人行这种非整车道宽度套不进去)，Forever层直接画贴材质的扁cube，材质就是这个字段；留空退化用`Road`(`JingRoadnet`不设置也是合法状态)。`Roadnet`在`DistributeRoadnet`时原样拷贝一份。
- **行道树**：`LayoutTrees(hostRoads)`(默认空)+非虚`AddTreeSingle/AddTreeLine/AddTreeArea`+`trees`。`Map::InitVegetation`在路网/园区/建筑/房间全部生成完之后调一次，`hostRoads`是Core持有的路网深拷贝(已带全部开口`Road::GetOpenings`，可避开出入口，不是mod自己`roads`那份旧拷贝)，只读，不要调会修改它的方法。参考系是整张地图(不旋转)，世界坐标写成`{0,x,0,y}`。宿主`Roadnet::LayoutTrees`按值拷贝走`trees`，再由Core的`Vegetation`展开，见`feature.md`。
- **路灯**：`LayoutLamps(hostRoads)`+`AddLampSingle/AddLampLine/AddLampArea`+`lamps`，完全同行道树；`Map::InitLamps`在`InitVegetation`之后调一次，宿主`Roadnet::LayoutLamps`拷贝走交给Core的`Lamps`展开。
- 带存档钩子(`SaveState`/`LoadState`/`GetStateVersion`/`GetInstanceCounter`/`SetInstanceCounter`)，默认不存任何东西，见`common/mod.md`。

## 依赖关系

- 依赖：`map/geometry.h`(`Node`/`Intersection`/`Road`/`Lot`/`TerrainHatch`/`TerrainFitRequest`)、`map/feature.h`、`common/mod.h`。
- 被谁依赖：`Source/Core/map/roadnet.h`(`Roadnet`包装类持有`RoadnetMod*`)、`Source/Basic/map/roadnet_jing.h`(`JingRoadnet`)、`Forever_Mod/Empty`的`EmptyRoadnet`、`Source/Core/map/zone.md`/`building.md`(读取lot的边界`Road`映射)。

## 端墙（2026-11-20）
`AddTunnelHatch(connection,t1,t2,width, startWallBottom=kNoEndWall, endWallBottom=kNoEndWall)`：给洞的t1端/t2端各自加端墙，墙底是传入的绝对高度(地图单位，1=10m)，默认不加。`TerrainHatch`新增`startWall/startWallBottom/endWall/endWallBottom`(随地图存档)。UE层`BuildTunnelWalls`在端头造一块矩形板：墙顶取该端头线段范围内地形最高处(可略突出地面、不留缺口)，墙底=传入高度，用来封住隧道资产房顶和地形之间的空洞。Basic各mod传"隧道端路面高度+宏`TUNNEL_ROOF_CLEARANCE`(1=10m，隧道资产房顶)"，即房顶以下留洞口，宏可调。

## 独立线路 `transit`（2026-11-23）

`RoadnetMod::transit`（`TransitData`，见 `transit.h`）：MapEditor"线路"工具设计的实体线路（节点/连线）和线路环，route mod 在 `--skip` 时使用。`roadnet_file` 填它，Core 在 `Roadnet::Init` 里拷一份，原样不解释。`PlacementPreset::outputIndex` = 预设在 `.roadnet output.presets` 里的原下标（解析时丢弃无效项也不会错位），线路环用它引用预设。

## 2026-12-21

- `Intersection::SetSignal(false)`(定义在 `geometry.h`)：关掉这个路口的红绿灯，默认开。随路网存档。
- `PlacementPreset::name`：预设的显示名(可空)。落成建筑后由 Core 记下(`Map::GetPresetNameOfBuilding`)，站点拿它当显示名。
- `Lot` 的每条边仍然只登记一条边界路；那条边跨几段共线的路时登记其中一段即可，Core 会按位置换到真正对着的那段(`Map::ResolveFrontageRoad`)。

## 路面材质的逐实例数据

`Road::GetMesh()`指定的平铺路面（含 `GetSidewalkFreeMesh` 换用的无人行道段）进 ISM 渲染，主程序给每个实例写 `PerInstanceCustomData`，内置路面材质 `M_RoadUnit`（`Tools/Internal/RoadUnit/import_road_units.py`）按这些索引铺贴图、做弯道/坡道扭转：

| 索引 | 值 |
|---|---|
| 0、1 | 沿路水平方向的单位向量 cos、sin |
| 2 | 扭转系数 `s*kappa`（1/cm；s=坡度，kappa=带符号偏航曲率） |
| 3、4 | 本段中心的世界 X、Y（cm） |
| 5 | 偏航曲率 kappa（1/cm） |

- `BuildRoadInstances` 的平铺段写满 0~5；开口处换的无人行道段只写 0、1（其余保持0，不做扭转）。`M_RoadUnit` 先用 0/1 把世界坐标转到沿路坐标系铺贴图和法线，再用 2~5 做 WorldPositionOffset 的扭转（公式见 `import_road_units.py` 的 `WPO_CODE`）。
- 路口/开口的程序化路面网格、`pathRoadMaterial` 画的小路、园区内部道路都不是这套 ISM：没有逐实例数据，材质节点取 `const default`（`M_RoadUnit` 的0位默认1、其余0，等价于不旋转不扭转）。
- mod 自己做的路面材质要同样的纹理顺路对齐/扭转效果，就按上表读同样的索引和单位；别的材质可以不读。
