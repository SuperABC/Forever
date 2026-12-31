# ForeverRoadnetFrameworkComponent

## 职责

`UForeverRoadnetFrameworkComponent`负责路网的UE表现：沿每条`Road`按其mesh/unit用ISM重复摆放路面单元、处理开口、绘制路口、小路和公路桥墩，以及可开关的导航图调试可视化。世界数据在Core的`Map`/`Geometry`里，本组件只读并在最后一步把地图单位换算成UE世界单位。`GenerateRoadnet(Map*)`在`Map::InitRoadnet()`之后调用一次。

## 关键设计

### 生成顺序和材质

`GenerateRoadnet`的顺序是：运行时加载沥青基础材质、建四个程序网格组件、按路口approach算每条路的收缩、逐条路`BuildRoadInstances`、提交开口网格、`BuildJunctionMeshes`、`BuildPathRoadMeshes`、`BuildPiers`、`BuildNavigationDebugMesh`。

- 路口、开口用的沥青基础材质是`/Game/Asset/Core/Roadnet/Unit/Material/MI_Road_Asphalt`，在`GenerateRoadnet`里才`LoadObject`并分别建MID，**不在构造函数里加载**：运行时加载避免编辑器启动时把旧材质和父材质钉成常驻对象，导致重建材质的脚本清节点时断言。开口、路口贴图若不加载，网格仍会生成但没有材质。
- 导航调试用的`PureColor`材质和地面网格无关，是构造函数的`ConstructorHelpers`加载的固定基础材质。
- 开口/路口/贴地路口的程序网格都是`Mobility=Static`并在注册前设好，`SetCastShadow(false)`；它们没有逐实例数据，路面材质对它们取默认值。路面的ISM也`Static`并设`ShadowCacheInvalidationBehavior=Rigid`：路面的WPO只依赖逐实例数据、不随时间变，否则引擎默认每帧作废它覆盖的虚拟阴影页。

### 道路单元(`BuildRoadInstances`)

- **路面外观完全来自`Road::GetMesh()`的静态网格资产**(横断面已经带车道和人行道)。`vehicleLanes`/`parkingLanes`/`pedestrianLanes`等宽度只用于结构计算(导航锚点、路口路缘、开口cube宽度)，不驱动单独的程序条带。`unit`是这一节沿路向的目标长度。
- `Connection::GetPoint(f)`本身是弧长参数化的(见`Source/Dependence/map/geometry.cpp`的`ResolveArcLengthParam`)，按`t=rangeStart+(rangeEnd-rangeStart)*k/n`取点就是等弧长分段，不需要另建弧长采样表。
- 分段数量：把每段的可铺长度`rangeLen`除以`unit`取最接近的整数`n`，并夹在`[ceil(rangeLen/(ROAD_TILE_SCALE_MAX*unit)), floor(rangeLen/(ROAD_TILE_SCALE_MIN*unit))]`内；`ROAD_TILE_SCALE_MIN/MAX`是0.75/1.5。放不下至少一节(n<=0)的短区间退化成`AppendFlatRoadCube`的扁平矩形，不留空隙。这个规则必须和Core的`Map::LaneSplitKnots`一致。
- 沿路两端连着真实路口时，按`RoadJunctionApproach::setback`收缩`trimStart/trimEnd`(最多各占总长45%，收缩部分由路口mesh覆盖)；路口的开口边用收缩后的位置。
- 曲线上的刚性直段在接缝外侧会张开楔形缝。每个内部接缝处，每节沿自身轴向多伸`e = min(路总宽/2 × tan(delta/2), 节长/2)`，`delta`是该节两端切线的水平夹角；整条路没连路口(未收缩)的首尾也按本节曲率伸出。直路`delta=0`不变。内侧会重叠，材质按世界坐标采样。
- 每节还沿自身长度方向做`ROAD_TILE_TILT`(1e-5地图单位)的头高尾低倾斜，使内侧重叠处后一节压住前一节的尾面，避免共面z-fighting。它解决的是同一横向位置的重叠；弯+坡的扭转由下面的逐实例数据交给材质WPO。
- 每节坡度取首尾弦的竖向斜率(水平朝向仍取中点切线)，所以节点高度严格落在曲线上，竖向有曲率时相邻节也接得上。
- **逐实例自定义数据**：路面ISM的`NumCustomDataFloats=6`，主路面tiling的每节写：0/1=沿路水平单位向量`(cos,sin)`，2=`s*kappa`(坡度×带符号偏航曲率，1/cm)，3/4=这一节中心的世界XY(cm)，5=`kappa`(1/cm)。无人行道变体段只写0/1，其余通道用默认值；桥墩不写这些数据。材质用0/1做沿路UV，用3/4而不是`Object Position`做WPO原点(ISM的Object Position是组件原点，不是实例中心)。`M_RoadUnit`的WPO是`along*side*T / max(1-K*side, 0.5)`：`along/side`是相对0/1和中心3/4的cm坐标，`T`=数据2，`K`=数据5。数据2~5只是主路面tiling会在每节写入(无人行道段默认0，WPO因此为0)。
- `GetOrCreateRoadISM`按mesh资产路径缓存并共享`UInstancedStaticMeshComponent`(挂在owner根下，`Static`、`SetGenerateOverlapEvents(false)`)。同一种资产的所有路、桥墩共用组件；不同资产(车道配置、隧道`_t`、桥`_b`、无人行道变体、桥墩)各自一个ISM。ISMs不产生重叠事件，否则载具/市民的触发盒扫过每个实例时每帧都在开始/结束重叠。路面碰撞沿用网格资产自带的设置。

### 开口(`RoadOpening`)

同一条路上的开口先按`tStart`排序，**重叠的**(`c.tStart < 上一簇.tEnd`)合并成一簇，同时记录是否落在side0、side1。车行和人行的两条同位置开口因此只处理一次。

每簇按以下规则画：

- 只在一侧(`side0 xor side1`)，这一侧有人行道(`pedWidth>0`)、`Road::GetSidewalkFreeMesh(side)`配了无人行道资产且能加载：这一侧换成一个拉伸到开口长度的无人行道资产实例(不重复铺)，另一侧人行道保留。无人行道资产的横断面中心相对整条路中心偏移了被去掉的`pedWidth/2`，所以实例要反向偏移回去：side0去掉时沿side0的右手垂线`(-dy,dx)`偏`-pedWidth/2`，side1去掉时偏`+pedWidth/2`。被删掉的人行道区域(宽=pedWidth，贴最外缘)再补一块`Road`材质的扁平矩形；它的横向中心沿side0方向是`±(总宽-pedWidth)/2`。开口的`[tStart,tEnd]`会先夹到该路保留的`[tLow,tHigh]`内，整段落在路口收缩区时跳过。
- 其余情况(两侧都开口、该侧本来没人行道、资产没配或加载失败)：整条路宽换成一块`Road`材质的扁平矩形(`AppendFlatRoadCube`)，作为缺口。
- 无人行道资产命名同普通路面资产，只是被去掉那一侧的人行数为0；由RoadnetMod在建路时用`Road::SetSidewalkFreeMesh`配置，不需要旋转。

缺口按每簇的精确`[tStart,tEnd]`从保留区间里做区间减法，剩下的区间各自独立铺单元；所以缺口宽度不受unit整数倍限制。整宽矩形以`road->GetPoint(t)`为中心、沿`Road::GetTotalWidth()`对称展开，依赖`Connection`连线是整条横断面的几何中心(车道居中约定，见`Source/Core/map/roadnet.md`)。短到铺不出一节单元的非开口区间也用同一种扁平矩形填满。

### 路口(`BuildJunctionMeshes`)

每个`RoadJunction`的approaches已经按角度排序。从路口中心`Intersection`的`GetNode()->GetZ()`出发，按`curbRight[i], curbLeft[i]`交替取边界点，扇形三角化到该路口这一帧的网格。只有中心比该处地形高出`JUNCTION_ELEVATED_HEIGHT`(0.05地图单位=50cm)的桥上路口进入`junctionElevatedMesh`并照常投影；贴地路口进入`junctionMesh`、不投影。程序网格不是Nanite，投影会走虚拟阴影的非Nanite路径，而且贴地薄片的影子看不见。

所有顶点的Z用各自真实高度乘1000再加`ROADNET_HEIGHT_EPSILON`(10世界单位=10cm)：中心用节点Z，curb用`ap.curbZ`。curbZ来自Core在`RoadJunction::Build()`按sampleT采样的真实路面高度，不是直线近似；所以隧道口的S形坡道不会漏掉高差。边界点的顺序约定同Core：起点端`curbLeft=side0`、`curbRight=side1`，终点端相反。

若贴着路口的这一节实际是拉伸的刚性单元，`BuildRoadInstances`会把朝路口那条端边的两个角点(地图单位XY，side0角、side1角)按`(road,是否起点端)`记进`junctionEdges`。`BuildJunctionMeshes`优先用它代替Core的curb点，因为Core的curb点沿缩进点的切线取垂线，而刚性单元端边垂直于本节中点的切线，曲线路上两者差半个节角，会使路口与路面之间张开楔形缝。没有记录(这一端是开口，或这一段退化成扁平矩形)时仍用Core的curb点；这只改路口可见多边形，导航锚点仍是Core的值。三角形绕序按从上方看为顺时针/正面朝上处理：approaches是标准数学逆时针序，扇形三角化反过来传。

### 小路(`BuildPathRoadMeshes`)和桥墩(`BuildPiers`)

- `BuildPathRoadMeshes`遍历`map->GetPathRoads()`(Zone/Building裁剪Lot自由空间时自动生成的小路)，每条按起止节点和`road->GetTotalWidth()`生成贴地的双面扁平条带，高度取两端节点Z×1000+`ROADNET_HEIGHT_EPSILON`(节点Z是所在地块平台高度，见`Lot::GetZ`)。不走按资产选mesh的ISM管线(小路车道宽度不是整车道宽)。材质优先用`map->GetPathRoadMaterial()`的路径在运行时`StaticLoadObject`加载(RoadnetMod的运行时数据，编译期不知道具体资产)，取不到材质或路径为空时退回`roadPlainBaseMaterial`。该路径加载不能用`ConstructorHelpers`。调用时机在`BuildJunctionMeshes`之后，且框架Actor的生成阶段必须先跑完`Map::InitZones()`/`InitBuildings()`，否则`GetPathRoads()`还是空的。
- `BuildPiers`遍历`map->GetRoadPiers()`(选位在Core，见`Core/map/pier.md`)，每根一个ISM实例，复用`GetOrCreateRoadISM`。`pier.mesh`为空时用`/Game/Asset/Core/Roadnet/Pier/Cylinder.Cylinder`。墩底用`PierPlacer::BaseZ`(墩周围最低地形再往下埋)，墩顶用`pier.topZ`；按网格包围盒把水平直径缩放到`2*radius`、竖直撑满墩高。墩实例不写路面用的逐实例数据，材质取默认值。

### 导航图调试可视化

`BuildNavigationDebugMesh()`是公开方法，分别对车行/行人导航图调用`BuildNavGraphDebugMesh()`。`bShowNavigationDebug`(默认false，`EditAnywhere`)为true时才生成几何；关闭时对两张网格各`ClearMeshSection(0)`而不是跳过，避免旧可视化残留。可以在PIE里从细节面板勾上；运行时往导航图新增锚点/边后也可再调公开方法刷新。

- 节点画成轴对齐小长方体，六个面都用`RoadnetAppendQuadDoubleSided`(两个方向都画，避免背面剔除让调试形状消失)。水平半边长`NAV_DEBUG_NODE_HALF_SIZE`=40，竖直范围是`[节点真实Z×1000+ROADNET_HEIGHT_EPSILON, 该值+NAV_DEBUG_HEIGHT]`，厚度`NAV_DEBUG_HEIGHT`=50cm。同一个节点id在多条边中出现时用`visitedNodes`只画一次。
- 边是连在两个节点box顶面之间的细双面ribbon，半宽`NAV_DEBUG_EDGE_HALF_WIDTH`=8。`conn->GetControls()`为空的边直接连两端；有控制点的曲线边沿`Connection::GetPoint(f)`取样成折线，`steps=clamp(ceil(CalcDistance()/0.5),2,64)`，逐段画ribbon。
- 车行/行人各一张`UProceduralMeshComponent`和一个MID，共用`pureBaseMaterial`(带`Color`参数，行人MID显式设黑，车行保持默认白)。网格不建碰撞、不参与游戏逻辑。

### 世界单位

和Terrain一样固定`ROAD_WORLD_SCALE=1000`(1地图单位=10m=1000cm)。`Node`/`Connection`/`Road`等Core几何类型的坐标都是地图单位，组件只在建mesh的最后一步乘这个系数转成世界坐标，中间计算保持地图单位，避免混用两种单位。

## 依赖关系

- 依赖：`Source/Core/map/map.h`(`Map::GetRoads`/`GetJunctions`/`GetLots`/`GetPathRoads`/`GetPathRoadMaterial`/`GetRoadPiers`/`GetVehicleNavGraph`/`GetPedestrianNavGraph`)、`Source/Core/map/geometry.h`(`Road`/`RoadJunction`/`RoadOpening`/`NavGraph`/`Connection`/`Node`)、`Mod/ModAssetSubsystem`(按软路径加载道路/桥墩网格)、`ProceduralMeshComponent`、`UInstancedStaticMeshComponent`、`UMaterialInstanceDynamic`。
- 被谁依赖：`AForeverFrameworkActor::GenerateRoadnetMesh()`(生成阶段“生成道路模型”，在`Map::InitRoadnet`之后、Zone/Building生成之前)；`ForeverFrameworkActor`调用`GenerateRoadnet(map)`。
