# map.h / map.cpp

## 职责

`Map`是Map域的聚合类：地图尺寸、`Element`格子存储、Terrain/Roadnet/Zone/Building各自Factory的引用、各域的`InitXxx`生成流程、导航图（车行/行人）与寻路、寻址、门/电梯/实体脚本、人口对接（房产归属与住处分配）、格子数据的读写accessor。

`Tick`/`ApplyChange`是Core各域统一要实现的两个方法：Map的`Tick`没有每帧逻辑，只推进行人路线缓存用的游戏时钟并定期清理过期条目（见"行人路线缓存"）；`ApplyChange`返回"是否认识该Change类型"，七个域都不认识时由`AForeverFrameworkActor::ApplyChange`统一打一条警告，域自己不打。

## 关键设计

### 存储与地形

- **用扁平`std::vector<Element>`（行主序，`y*width+x`）存格子，不分块**：默认1024x1024=1048576个`Element`，扁平数组足够。将来要分块（更大地图/流式卸载）只换内部存储，`GetTerrain`/`SetTerrain`等accessor签名不用变。
- **`InitTerrains()`**：按`GetPriority()`降序对所有已注册地形依次执行`DistributeTerrain`，再统一标一次"可建设"(construction)。地形外观表在第一次`GetTerrainAppearances()`时向已注册地形mod现收集(界面颜色+材质声明，`plain`硬编码在其中)并缓存，之后只读。mod的发现/注册不在这里，归`Registry`（`common/registry.md`）。Core不内置兜底地形，见`terrain.md`。建出来的`Terrain`用`unique_ptr`持有：地形mod抛异常时已经建好的也会析构、把mod实例还给工厂，否则`Registry::UnloadMods`会因为还有存活实例而不卸载该dll。传给mod DLL的回调里`std::string`一律按引用传（`GetTerrainRef`），各模块自己拷贝——按值返回会一边分配一边释放，超过SSO长度（15字符，如`terrain_mountain`）就在释放时崩溃。
- **可建设标记**：`Element::construction`是独立的bool，`terrain`始终是原始地形名（外观表里没有`"construction"`，建筑下面的渲染跟着原地形走）。标记规则：3x3邻域（含自身）内所有element高度（粗高度，有细化数组的话含细化高度）的**极差小于`kHeightEps`(=1e-5，map.cpp匿名namespace，只防float32/序列化舍入)**，**高度本身不要求为0**——抹平笔刷抹出来的半山腰/山顶平台也是可建设区域，自然/程序化地形几乎不可能满足；**不看地形类型**（沙滩等也能建），**不看水**（水为了填满岸边会伸到地面以下，对建筑没影响）；任一邻居越界（地图边缘）则不标。`Map::IsConstruction(x,y)`查询，存档里每个格子多写一个字节。`InitRoadnet`传给`DistributeRoadnet`的`isConstruction`回调就是`IsConstruction`：只表示"这格是平的"，不保证在z=0，高度由`getHeight`回调给；只想在z=0上建的路网mod自己判断高度。UE的地形材质不看construction(建筑下面的格子渲染同普通格)，也不假定高度为0。地块高度见`Lot::GetZ()`，建筑/园区的地坪高度见`Building::GetGroundZ()`/`Zone::GetGroundZ()`。注意：山/河/海mod里按`"plain"`判断的逻辑发生在标记之前，不受影响。
- **水面按格子独立设置**（`SetWater`）：同一次`DistributeTerrain`里不同格子可以有不同水位（倾斜水面），见`terrain_mod.md`"水面"。
- **细化高度**：`Element::fineHeights`默认为空，只有起伏大的格子（目前是河岸）才分配17x17数组（约定见`terrain_mod.md`），存成`unique_ptr<array>`让没有数组的格子只多8字节（1024x1024约8MB）。mod通过`setFineHeights`回调（`Map::SetFineHeights`）提交。`SampleHeight(x,y)`取`floor`落到的格子：有细化数组就在1/16网格上双线性（UE各级LOD顶点正好落在网格点上，等于直接查表），否则用4个格点粗高度——**按"自适应对角线"拆成两个三角形线性插值**（`UsesAntiDiagonal(ex,ey)`：取两端高度差较小的那条对角线，false=主对角线、true=副对角线；4个角相等仍是平的、不过冲、跨格子边连续）。斜着走的地形交界（锯齿状台阶）上格子多是"三高一低"，对角线落在两个高点之间，整条交界就是一道笔直的斜坡，而不是双线性的锯齿鞍面——以前这种交界在网格上"格子感"很重；UE侧`UForeverTerrainFrameworkComponent::SampleHeight`直接转发到这里。`SetHeight`会清掉共用格点`(x,y)`的4块细化数组，保证"数组角点=粗高度"，所以mod必须先`SetHeight`再`SetFineHeights`。`GetHeight`只返回粗高度。
- **运行时不改地图(2026-12-19)**：下面改地形的函数(`AddHatch`/`AddRouteHatch`/`RemoveHatch`/`ForwardBuildingHatches`/`RemoveBuildingHatches`/
  `ApplyTerrainFits`/`DemolishAlongStrips`/`CreateBuildingAt`/`SetHeight`/`SetFineHeights`/`SetWater`)现在只在开局生成阶段调用。UE 的地形显示网格在
  **后台线程**读`SampleHeight`/`GetFineHeights`/`GetHatches`/`UsesAntiDiagonal`(见`Forever/Framework/ForeverTerrainFrameworkComponent.md`"显示网格的重建")。
  以后要在运行中改地图，UE 侧必须先调`UForeverTerrainFrameworkComponent::WaitForPendingBuild()`，改完让受影响的级重建；碰撞分块也不会自己更新。
- **hatch（地形挖洞）**：类型是`TerrainHatch`（`quad`+`rotation`+`wall`+`floorStart`+`floorEnd`，见`geometry.h`）。`AddHatch(const TerrainHatch&)`是主入口，按`quad`的旋转AABB算出重叠的格子范围，逐个`Element::hatches.push_back`；`AddHatch(Quad,float)`（建筑地下室用）包成`wall=false`。`GetTunnelWallHatches()`返回路网里`wall=true`的hatch（隧道口），UE层据此生成侧壁。线路(火车隧道)的hatch由`Route::Build`走`AddRouteHatch`：在`AddHatch`之外把`wall=true`的也追加进`roadnet->hatches`(`Roadnet::AppendHatch`)，侧壁和存档才认得到。存档里每个hatch存`wall`(U8)+`floorStart/floorEnd`(F32)，Element和Roadnet两处共用`WriteHatches/ReadHatches`。
- **地形贴合`ApplyTerrainFits(fits)`**：路面高度由mod指定，地形去贴路面（`InitRoadnet`里hatch转发之后调用）。对每条请求的每段折线，枚举它外扩（半宽+falloff）范围内的细化格点（间距1/16 element，和UE地形L0顶点重合），取到折线的最近距离d：d<=半宽权重1、目标高度=最近点路面Z；半宽<d<半宽+falloff权重按smoothstep从1降到0；其余不动。同一格点被多段/多请求命中取权重最大的，权重相同（路面宽度内恒为1）取离折线最近那一段的路面Z——只比权重会让"最先遍历到的一段"占住整片路面，地形变成台阶。随后：①被碰到但没有`fineHeights`的element先用`SampleHeight`建出17x17（必须在写入任何高度之前全部建完，且先算进局部数组再挂上去，否则`SampleHeight`会读到半填的零数组）；②每个格点新高度=lerp(原高度, 路面Z, 权重)，写进所有共用该格点的element数组（整数边界上的格点属于相邻最多4个element）；③element左下角整数格点同时写粗高度。**不经`SetHeight`**（它会清掉邻格细化数组）。路面比地形高或低都一样。结果随`Element`存档（`height`/`fineHeights`），请求本身不存、读档不重算。
- **贴合形状：平头路面带 + 一圈渐变（2026-12-03）**：`ApplyTerrainFits`对每条请求算每个细化格点的"有效距离"d：投影落在某段内=到该段的垂直距离；折线拐点外侧的楔形=到拐点的距离(补缝)；折线首/尾端之外=半宽+到端头平头边(长=路宽，垂直于端点切线)的距离。d<=半宽权重1(拉到路面高度)，半宽..半宽+falloff(1.5)平滑渐变回原地形。所以路面两侧半宽以内贴合、外面1.5渐变，端点外只有1.5的渐变、没有圆帽，各处都连续渐变。取代了2026-11-25的`capStart/capEnd`圆帽开关(已删除，`AddTerrainFit`回到5个参数，roadnet_file不再收集elevatedNodes)。旧实现按每段"点到线段距离"取最小，段端点本身就是圆头，即使关掉末段圆帽，倒数第二段的端点圆头仍会让地形在端点外按路面高度多延伸"半宽-0.5"(桥头往下走时戳出桥面)。Dependence头改了，UBT和Forever_Mod外部插件都要重编。

### 植被与路灯

- **`InitVegetation()`在建筑/园区/绿化区都生成之后调用，必须在`InitBuildings()`之后**（行道树要避开`Road::GetOpenings`，此时Zone/Building/小路加的开口都已齐全；`InitLamps`紧随其后）：`roadnet->LayoutTrees()`展开行道树，再对每栋building调`BuildingMod::LayoutTrees`、对每个园区调`ZoneMod::LayoutTrees`、对每块绿化区调`GreenMod::LayoutTrees`；四者的树请求（单棵/一排/一片）按各自参考系（`TreeFrame`：路网=整张地图不旋转、ratio相对地图宽高；building/zone=各自局部坐标；绿化区=包围盒ratio+offset）由`Vegetation::ExpandRequests`展开。过滤规则`Map::CanPlaceTree`：越界、有水面、有hatch的格子不种；路网的`filterRoadPlants=false`时只丢出图的点，绿化区另加多边形内判断。UE层通过`GetVegetation()`一次性读取，见`vegetation.md`。
- **`ClearPlantsUnderRoads(routes, plantHeight)`**(2026-12-21)：交通建好之后UE调一次(只新开局)，路/轨道路面在植物正上方、比根高50cm以上又比植物顶低的就删掉，植物高度由UE按模型量好传进来，见`vegetation.md`"桥下"。
- **`InitLamps()`**紧跟其后：目前只有路网宿主，`roadnet->LayoutLamps()`用整图参考系由`Lamps::ExpandRequests`展开，过滤同`CanPlaceTree`。UE层通过`GetLamps()`读取，见`lamp.md`。

### 人行道让位（ClearRoadside，2026-12-20）

`ClearRoadside(road, t, side)`：树和灯都摆好之后，删掉`road`第`side`侧人行道上、沿路离`t`不到5米的行道树和路灯。5米写死在函数里，和门、站牌模型的大小无关；
横向只看人行道宽度以内，院子、园区里的树不动。两处调用：
- **行人出入口**：建筑(含园区里的)、园区大门、绿化区入口在接导航时(那时还没种树)把位置记进`pedestrianAccessSpots`，`InitLamps`最后统一清一遍。
- **公交站**：`Traffic::InitRoadsideStations`每摆好一个站调一次(交通本来就在种树、放灯之后)。
结果就是存档里的树和灯，读档不用再清。路网 mod 排树时不用管这两样，只避开车行开口和路口。

`GetSidewalkEdge(road, x, y, dirX, dirY, ...)`：行驶方向右侧那条人行道的内侧边缘(没有停车道时=车道和人行道的分界线)的位置、路面高度、朝向，站牌摆在这里。

### InitRoadnet与导航图

- **`InitRoadnet()`只能执行一次**：`roadnet`已存在（本次生成过，或读档由`MapSaveCodec`还原）时记日志直接返回，不重复构建，避免泄漏上一个`Roadnet`及重复灌导航图；`roadnet`由`~Map()`释放。
- **`InitRoadnet()`必须在`InitTerrains()`之后**：`RoadnetMod::DistributeRoadnet`要通过`getTerrain`/`getWater`/`getHeight`三个回调采样已生成的地形（`getHeight`就是`Map::SampleHeight`，含细化高度）。路面高度由mod自己决定，需要地形迁就路面时由mod提交`TerrainFitRequest`。流程：①路网是单选concept，用`Config::GetUniqueConceptMod("Roadnets")`取配置里启用的那一个；一个都没启用、或者启用的那个没有dll提供，直接抛`DataException`（没有路网就没有地块和建筑，和没有取名mod一样是致命配置错误；2026-11-25以前是"退化选第一个被注册的mod，都没有就打警告返回"）；②`new Roadnet`，`DistributeRoadnet`+`AllocateAddress`；③`roadnet->GetHatches()`逐个转发`AddHatch`（目前唯一来源是隧道口，见`Source/Basic/map/roadnet_jing.md`"隧道"），再`ApplyTerrainFits`；④按每个`Intersection`收集相连的`Road`，`RoadJunction::Build`建路口（车行/行人锚点+路缘角点）；⑤给每条`Road`建贯通线、给每个`RoadJunction`建内部连接，一起构成`vehicleNavGraph`/`pedestrianNavGraph`。设计理由见`roadnet.md`。
- **贯通线的锚点来源（`resolveAnchor`三级）**：该端有`RoadJunction`用其逐车道锚点；是地图边缘`extern`则直接用extern自己的`Node`（所有车道退化成一点，边缘不需要精确横向偏移）；都不是则**现算"直接经过"锚点**——`JingRoadnet`的隧道口把一条路拆成三段独立`Road`，中间分段点（`flatNode`/`splitNode`）只是几何过渡，不是`Intersection`。不能把它登记成`Intersection`走`RoadJunction::Build`（会按`setback`裁剪并摆强制水平的路口平面，分段点可能卡在S形下坡中间），也不能像extern那样把车道收成一点（两侧车道数/宽度一致，应按真实宽度摆开）。现算取该端切线的右手垂线，按`LaneCenterOffset`/车道宽度算横向偏移（`setback`=0）；`passthroughAnchorCache`按`(端点id, 车行/行人, side, laneIndex)`缓存，前一段终点和后一段起点用同一key，两条贯通线因此接到同一个`Node*`（两段在分段点切线一致，所以哪一段现算结果都一样，缓存只为保证返回同一个Node）。新`Node`推进`navAnchorNodes`。 **分段点两段Road朝向相反时翻转side（2026-11-16修复）**：隧道口按"地面->隧道"出路，出口侧那段与链方向相反（两段都以隧道节点为终点），若仍按`(端点id,side,laneIndex)`取锚点，两条都驶入该点的车道共用一个汇点、反向两条共用一个源点，整条隧道出口外侧单向不通（约15%的城市因此出现整片工业区车位不可达）。`passthroughFirstRoad`记每个分段点第一个经过的Road及其端别，后到的同端别Road(朝向相反)按物理车道翻转side(`1-side`)取锚点，laneIndex从中线往外数不变。
- **所有`Node`/`Connection`的所有权**：锚点`Node`都登记在`navAnchorNodes`，`~Map()`统一释放；`Connection`从两张导航图遍历并用set去重后释放（行人边双向插入，同一个`Connection*`会被两条邻接记录引用）。`outsideNode`之类已经在`result.nodes`里的节点不能再`push_back`一次，否则`~Map()`double free。
- **导航图只读访问**：`GetVehicleNavGraph()`/`GetPedestrianNavGraph()`/`GetNavAnchorNodes()`供Forever层可视化（`ForeverRoadnetFrameworkComponent`）和寻路使用。图里的id除了`GetNavAnchorNodes()`能查到，还可能是地图边缘的extern残端（在`GetExterns()`里），调用方要两个列表都查。
- **寻路**：`FindPath(graph, from, to)`是共享核心，边权=`Connection::CalcDistance()`（弧长，比端点欧氏距离准）；节点坐标由编译图(`SearchGraph`)自带，全部节点都有坐标时按A*（启发值=缩放后到终点的水平直线距离，不超过真实长度，保证最优），否则是Dijkstra。`FindPedestrianPath`用`nodeIndex`缓存（"id->Node*"，由`navAnchorNodes`+`GetExterns()`建，节点数变了重建；线程池里多个任务并发调用，检查/重建时持`nodeIndexMutex`，之后只读）。**不变量**：解锁后读`nodeIndex`没有锁保护，靠"`nodeIndex`只在地图生成阶段重建、那时还没有异步寻路"这一约定成立；任何会增删锚点/externs的改动都必须发生在异步寻路开始之前。不连通/id不存在返回空，调用方（`UForeverPopulaceFrameworkComponent::RequestWalk`）要处理这个兜底，见该文件的`.md`"市民走路"。`FindVehiclePath`返回`Connection*`序列（公交线路要拼接真实车道几何，见`traffic/route.md`）；起终点相同视为无路径。
- **`ProjectPointOntoRoad(road,x,y)`**：投影到中心线求弧长比例t（裁剪[0,1]）。没有中间控制点（直线，井字路网绝大多数路段）直接解析，O(1)；有控制点的曲线（如隧道引道S形）退化成粗采样32段+4轮局部细化。

### 导航图与贯通线（AddRoadAccessNode / ThroughLine / BreakThroughLine）

- **`ThroughLine`**（`throughLines[road][4]`，下标0=车行side0、1=车行side1、2=行人side0、3=行人side1）记录每条Road当前的贯通线。**每条物理车道都有自己独立的entry**，不止最内侧或单行道两端车道；`fromAnchor`/`toAnchor`按该方向实际通行方向排列（side0沿Start->End，side1沿End->Start），车行取该车道在`RoadJunctionApproach::vehicleInbound`/`vehicleOutbound`（逐车道`vector`，见`roadnet.md`"车道级导航锚点"）里的专属锚点——只加贯通线而不给独立锚点，几何上仍会因共用端点重叠成一条线。`laneIndex`是该side车道数组里的下标。**同一个laneIndex可以有多个entry，共同构成从t=0到t=1连续无缝的链**：`tLo`/`tHi`记录这一段在road弧长参数上的范围（side0的`fromAnchor`在tLo端、side1相反）。初始建图/`ConnectPathRoad`/`ConnectZoneInternalRoad`时整条车道只有一段（0~1）。
- **`BreakThroughLine(road,isVehicle,side,laneIndex,x,y,z)`**是`AddRoadAccessNode`和`ConnectPathRoad`共用的底层原语：把(x,y)投影成t，在`throughLines`里找laneIndex匹配且`[tLo,tHi]`跨过t的那一段，删掉旧edge（图上的边一起删），在(x,y,z)新建node，换成两段更短的entry，返回新node；断点几乎正好落在这一段某个既有端点上（约10cm）时直接复用那个端点。每次调用自包含（投影t定位->删段->拆两段），**与调用顺序无关**；若实现成"每车道只记一条剩余尾巴、断完回写fromAnchor"，则要求所有break严格按物理顺序发生，而真实调用方（building/zone出入口、小路接大路）的遍历顺序与物理位置无关，会出现node只连一端、旧edge没删干净的错乱。不要改回那种实现。
- **`AddRoadAccessNode(Road*, t, isVehicle, useForwardSide, openingWidth)`**是给Building/Zone用的公开API：在road的t处为车行/行人图新增访问点，车行访问点同时`road->AddOpening`记一个`RoadOpening`（`forwardSide`记真正落到的side，不是请求朝向；Forever层据此只在这一侧开口），**行人访问点不记开口**，只接导航图。参数是`Road*`不是路名——小路（`Lot::SplitWithPath`产物）全部共用名字`"path"`，且不在`roadnet->GetRoads()`里，按名字既找不到也区分不了。先由`ResolveAccessLane`选出目标车道，再把它自己的贯通线在t处切两段：双向路（对侧也有同类车道）固定选最外侧车道（"新访问点代表外侧车道"）；单行路（对侧没有同类车道）按`useForwardSide`选居中后有符号横向偏移最大（`true`=最靠右）/最小（`false`=最靠左）的车道，居中换算同`RoadJunction::Build`（`roadnet.md`"车道居中"）。`useForwardSide`的语义：请求的side本身有车道时`true`=side0（右手边）、`false`=side1；请求的side是单行道空侧时重新解释成"要右边/左边的车道"，从对侧取。`road`为空或两侧都没有对应类别车道返回`nullptr`。`ResolveAccessLane`是从中拆出的纯查询版本，`FlushPendingBuildingRoadAccess`排序前用它预判落点，必须与真正执行一致，所以共用一份实现。**约定**：`PendingRoadAccess.useForwardSide`是building侧原始请求的朝向，`FlushPendingBuildingRoadAccess`分组/排序用解析后的side，但调用`AddRoadAccessNode`时传的仍是原请求朝向，不能由解析后的`side==0`反推（单行道请求落在空侧、回退到对侧时两者相反，会让多车道单行道选到反方向的极值车道、`RoadOpening.forwardSide`取反，与分组预判的车道不一致）。
- **`ComputeLaneAnchorPosition(road,t,isVehicle,side,laneIndex)`**：road在t处某条车道/人行道的中心世界坐标（z调用方取`road->GetPoint(t)`）。人行道物理上在同侧车行道+停车道**外侧**，基准要先加`SumWidths(车行)+SumWidths(停车)`，和`RoadJunction::Build`里`pedestrianSide`锚点同一套算法，不要自己另写偏移公式；车道居中偏移`shift=(side0宽-side1宽)/2`与`roadnet.cpp`/`RoadJunction::Build`一致（`ComputeLaneAnchorPosition`和`ResolveAccessLane`各自按同一公式取`shift`，两处必须保持一致，见`roadnet.md`"车道居中"）；在大路/小路上断出新node必须用它，不能用`road->GetPoint(t)`的纯中轴线坐标，否则新node贴着中轴线，与车道自己的`fromAnchor`/`toAnchor`连起来会锯齿。
- **曲线路的车道贯通线跟着路弯(`LaneSplitKnots`/`MakeLaneConnection`)**：车道边不再是两个锚点之间的弦。路有控制点时，`InitRoadnet`建贯通线前先用`LaneSplitKnots(road,tLo端锚点t,tHi端锚点t)`在两锚点之间按和UE路面、园区围墙/内部道路、轨道共用的`MapGeometry::FitTileCount`规则(单节长度落在[0.75,1.5]*unit并尽量接近unit，t等分即等弧长)取路面单元接缝网格，再按累计转角(>0.15rad，约9°)/节数(>12)把相邻单元合并成一段，段间新建锚点`Node`(位置`ComputeLaneAnchorPosition`)，每段一条`ThroughLine`(t范围首段从0、末段到1)；每段`Connection`由`MakeLaneConnection`建：路有控制点就加一个控制点，使二次Bezier经过车道中心线在两端中间t处的点(控制点=2M-(P0+P2)/2，z同理)。`BreakThroughLine`拆出的两段同样走`MakeLaneConnection`，所以接入点之间也是弯的。直线路完全不变(一整条、无控制点)。开口(`AddOpening`)会把路面重新分节，静态建图时不知道，所以网格只是大致对齐路面单元。测试：`suite_world`的`CheckCurvedLaneEdges`(车道中心线到所属车道边的最近距离<0.08)。
- **右手边约定**：本项目世界坐标+Y=南，右手边（`perp0`）公式是`(-tdy, tdx)`，不是+Y=北时的`(tdy, -tdx)`（朝南(0,1)时右手边是西(-1,0)）。`map.cpp`/`roadnet.cpp`里所有用到`perp0`的地方必须一致，否则路口/zone出入口/小路旁路与车道锚点对不上。

### InitZones

- 必须在`InitRoadnet()`之后（要用`GetLots()`）。每个已注册zone类型：对按剩余空闲面积降序排序的lot列表调一次static `ZoneMod::Assign(lots, emit, context)`，一次扫完全图拿到该类型想要的全部`LotPlacementRequest`（不存在任何`ZoneMod`实例）；逐条`lot->RequestPlacement(...)`，**成功才`CreateZone(id)`创建唯一一次、被长期持有的实例**，交给新建的`Zone`。"要不要这块lot"完全不需要构造实例来回答。`EmitPlacementRequest`是`map.cpp`里的静态自由函数（`push_back`到`vector<LotPlacementRequest>`），编译在Core这一侧，mod通过`PlacementEmitFunc`裸函数指针回调它，`push_back`用Core自己的分配器，不会出现"mod分配、Core释放"的跨DLL问题（见`Dependence/map/zone_mod.md`）。
- 落地后：`SetPosition`、`SetParentLot`、从`RequestPlacement`的`outBoundaryRoads`逐个`SetBoundaryRoad`；`zone->Layout(request.direction)`（转发`mod->Layout`，填好`walls`/`gates`/`vehicleEntries`/`vehicleExits`/`pedestrianAccess`/`internalRoads`/`internalBuildings`；`Assign`只管"要不要、往哪摆"，`Layout`只管"摆下去后长什么样"，且只在真正保留的实例上跑一次）；`BuildDoors`；`BuildZoneScript`；出入口逐点`ConnectZoneAccessPoint`、内部道路逐条`ConnectZoneInternalRoad`并`zone->SetInternalRoads`；最后`AddZone`，重名返回false就`delete zone`（`~Zone()`里`DestroyZone(mod)`会释放mod实例）。围墙/大门无需搬运，`Zone::GetWalls()`/`GetGates()`直接转发zone持有的mod。**Zone阶段不对lot做权重/`FillRemainder`填充**。
- **园区内部建筑（`mod->internalBuildings`）不在`InitZones()`里实例化**，统一由`InitBuildings()`遍历`zone->GetMod()->internalBuildings`落地（`Layout`要用`InitBuildings()`开头才加载的`buildingLayoutLibrary`；zone独占持有mod，数据不会失效，Zone不需要另存副本）。`PlaceZoneInternalBuilding`因此只由`InitBuildings()`调用。

### InitBuildings

- 必须在`InitZones()`之后（用到裁剪完的剩余空闲面积）。开头`buildingLayoutLibrary.ReadTemplates(Config::GetLayouts())`——解析磁盘`.layout`模板，不是mod注册，每次生成都读一遍（`BuildingLayoutLibrary`见`building.md`）。
- 与`InitZones`同构，**没有mod实例的预构造**，顺序为：⓪**预设落地**：`pendingBuildingPresets`里的路网预设先按顺序`CreateBuildingAt`(见上面"PlacePresets")；①**显式占位**：每个building类型调`buildingFactory.Assign(id, GetLots(), ...)`拿全部占位请求，逐条`RequestPlacement`，成功才`CreateBuilding(id)`、`SetPosition`+`SetParentLot`+`SetBoundaryRoad`、`Layout(request.direction)`；②**权重登记**：对每个类型、每个lot调`buildingFactory.GetPower(id, lot->GetArea())`（static，`RoadnetMod`已给每个lot用`Lot::SetArea()`标好分区类型），非0权重登记`lot->AddCandidate(id, weight)`；③**园区内部建筑**：遍历`zones`，对每个spec单独`CreateBuilding(spec.type)`出独占实例，`PlaceZoneInternalBuilding`落位，`Layout(spec.direction)`（内部建筑没有`Assign`挑选的方向，由mod声明）；④**FillRemainder**：对每个lot，`randomAcreage`/`acreageMinMax`转发`buildingFactory.RandomAcreage(type)`/`GetAcreageMin/Max(type)`，每个结果`CreateBuilding(result.type)`、`Layout(-1)`（没有方向概念，mod可能兜底选方向），最后`lot->ClearCandidates()`。边界Road：显式占位从`RequestPlacement`的`outBoundaryRoads`拷贝，`FillRemainder`从`FillResult::boundaryRoads`拷贝。
- 每个落地路径之后依次：`MergeBuildingNavigation`、`ForwardBuildingHatches`、`BuildDoors`、`BuildElevators`、`BuildBuildingScripts`、`BuildRoomAssets`、`AddBuilding`。**重名在布局之前就查**：`CreateBuildingAt`创建出`Building`、拿到名字后立刻查建筑表，重名就`delete building`(`~Building()`里`DestroyBuilding(mod)`会释放mod实例)并返回——这时还没有往导航记录、开口请求、门和电梯的表里登记任何东西，不会留下悬空指针。所有落地循环全部结束后依次`FlushPendingPathRoadLinks()`、`FlushPendingBuildingRoadAccess()`（先小路后building access：后者依赖的`BreakThroughLine`同样读写`throughLines`，小路先接好）。
- **落地中途抛异常只要求安全丢局、不泄漏**：ModException/DataException 会让 `CoreGuard` 结束这一局并回菜单，整个 `Map` 随后析构，
  所以不逐张表反注册，也不把半成品恢复成可继续使用的状态。要保证的是对象在交给Map/建筑之前都由RAII守卫持有：
  `CreateBuildingAt`/`InitBuildings`三段路径用 `unique_ptr<Building>`（或 `unique_ptr<Zone>`），`Layout`里的房间/组件/
  导航节点和连接、`BuildDoors`的门、`BuildElevators`的轿厢/门、`Room::CreatePlacedAssets`的物品、`Door`/`ElevatorCabin`/
  `ElevatorFront`/`Asset`构造里已创建的Script和mod实例都在局部守卫里，成功交给最终主人后才release。这样异常展开时
  每个已构造对象都能析构并把mod实例还给Factory，`Registry::UnloadMods`就能卸掉对应DLL。进入Map表之后的对象不需要撤销登记：
  CoreGuard已禁止本局再Tick，回菜单时整张Map一起销毁，残留索引容器只析构指针值、不再解引用。
- **`Building`独占一个mod实例，和`Zone`一样**：`Building(BuildingFactory*, BuildingMod*)`构造，`~Building()`里`factory->DestroyBuilding(mod)`；`RandomAcreage`/`GetPower`等"按类型"查询都是不需要实例的static方法。
- **自适应占位**：`request.adaptiveParent`非空时，`request.lot`是`Lot::FindAdaptivePlacement`（在mod DLL内纯读）命中的嵌套子块`usedChild`。`RequestPlacement`成功后调`PromoteAdaptiveRemainder(parent, usedChild)`：把`usedChild`的残余`freeLots`搬回`parent->GetFreeLots()`，把`usedChild`自己从`parent->GetFreeLots()`摘掉（否则它仍带着当初完整未用的尺寸，下一个类型会当成整块可用，重复分配同一块地），并把它新产生的小路（`TakePathRoadLinks()`）记到`parent`身上（Forever层扫的是`GetLots()`里的顶层Lot）。`usedChild`本身不`delete`（`building->SetParentLot(usedChild)`还引用着）：新开局无人持有、泄漏到进程结束，读档时进`orphanLots`由Map持有。这个函数只能在Core编译的`map.cpp`里做，mod DLL不能调`GetFreeLots()`/`TakePathRoadLinks()`这类会分配/移动容器内容的方法（原因见`geometry.h`）。子块没有路网分配的地址，`GetAddresses()`为空会让`building->GetAddress()`退化成空路名、按地址找房间失败，所以沿用`adaptiveParent`的地址；`LocateBuilding`用`SameBlock`（指针相同或地址相同）比较所属地块。
- **小路归属**：`Map`自己不持有任何小路`Road*`。小路是`RequestPlacement`/`FillRemainder`裁剪顶层`Lot`空闲空间的副产品，记在那个`Lot`的`pathRoadLinks`里（`GetPathRoadLinks()`/`GetPathRoads()`），由`Lot`析构释放；`Road::IsPathRoad()`标分类；`Map::GetPathRoads()`只遍历`GetLots()`汇总，按值返回。

### PlacePresets（路网预设，2026-11-21）

`InitZones`开头、Assign之前调用一次，数据来自`Roadnet::GetPresets()`。按文件顺序对每个预设：在`lot->GetFreeLots()`里找完整包含矩形的自由子地块(跨小路=找不到=失败)，把矩形换算成该子块本地的`marginStart/marginEnd/depth`(WEST: depth=rx1; EAST: depth=tw-rx0; NORTH: depth=ry1; SOUTH: depth=th-ry0)，子块就是lot自己直接`lot->RequestPlacement`，否则`sub->RequestPlacement`+`PromoteAdaptiveRemainder(lot, sub)`(同Assign的自适应路径)，路径连接登记`pendingPathRoadLinks`。**无论id是否有效都占位**，保证和编辑器按创建顺序重放的结果一致。占位成功后：`ZoneFactory`认得这个id(`CheckRegistered`，不看id长什么样)就立即`CreateZoneAt`；其余存进`pendingBuildingPresets`，`InitBuildings`开头`CreateBuildingAt`。id为空、或哪个Factory都不认得/没启用(告警)都退化：`InitBuildings`里按顶层lot的分区权重(`PickRandomBuildingId`，`BuildingFactory::GetPower`)随机放一栋建筑，占位分区/没有候选则只占位。`CreateZoneAt/CreateBuildingAt`是和Assign共用的创建函数。存档存实例，预设不用进存档。各mod的`--skip`(见`zone_mod.md`/`building_mod.md`)只跳过自己的Assign，预设先放，所以和预设互不冲突。CoreTest的`presets`套件对照编辑器模拟器验证(注意Quad位置是中心)。

### InitGreens（绿化区，2026-11-20）

放在`InitBuildings`之后(接路要用`FlushPendingBuildingRoadAccess`的断开顺序)、`InitVegetation`之前；读档(`bMapRestored`)跳过。数据来自`Roadnet::GetGreenSites()`(路网文件`greens[]`，`RoadnetMod::greens`深拷贝并把`Road*`重映射，同lots)。每块绿化区：
1. 校验≥3点、规整成有符号面积>0、算包围盒；`linked`=存在非空连路。
2. **选mod**：路网指定了id(`GreenSite::modId`，`.roadnet greens[].id`)且该id已注册启用 → 直接用它，不走随机、不消耗随机数；id没填、或填了没注册/没启用(告警)→ 下面的权重随机。随机：对已注册启用的`green_*`按`linked ? GetPowerLinked : GetPowerFree`取权重做CDF轮盘(同`PickSchedulerId`)，全0=这块绿化区没有mod、不落地；`CreateGreen`后`Green::Layout`(在mod实例的`RandomScope`里)。
3. **每条边的材质段**(2026-12-21)：`Roadnet::GreenSite::edgeLots`(和顶点一起按翻转重映射)交给`ComputeGreenEdgeGaps`，按相邻地块里园区/建筑的占地切段、算最长相邻材质，交给`Green::Layout`，规则见`green.md`"边的材质段"。绿化区地面三角形由`BuildGreenGround`现算(只铺可建设格子)，见`green.md`"地面"。
4. **圆校验/装饰物过滤/地址**见`green.md`。
5. **行人导航**(只行人)：每个保留圆建圆心节点`MakeIsolatedAnchor`和边上垂足节点，两者连行人`Connection`，垂足投影到连路边的路上接入路网。一次性在生成阶段完成，守住"异步寻路开始后不能再加锚点"。

`GetGreens()`按生成顺序(存档下标)；`GetGreen(name)`按名字；`LocateGreen(address, circleIndex)`解析`<路名> -1 <绿化名> [圆序号]`(没写序号时`circleIndex==-1`)。植被：`InitVegetation`对每块绿化区把mod的`AddTreeSingle/Line/Area`展开，参考系=包围盒、`PlaceFilter`多加`PointInPolygon`。
路径：`PlanPedestrianRouteToGreen`(到圆心节点再追加圆内目标点，行人)、`PlanPedestrianRouteFromGreen`(从圆心节点出发，离开绿化=调用方先直线走到圆心)；**车辆不进绿化区**，车规划仍回退到最近车道点。

### Building内部布局（组合/房间/楼层几何/行人导航）

`roomFactory`/`componentFactory`等Factory的mod注册全在`Registry::Get()`（`common/registry.md`），`Map`每次构造/析构都不重新扫描dll。三处`building->Layout(direction, buildingLayoutLibrary, roomFactory, componentFactory, navResult)`除了解析footprint/楼层高度，还按mod声明的`AssignFloor`/`AssignRoom`/`ArrangeRow`实例化每层的`Floor`+`Room`+`Component`，并构建building内部导航图，产出`BuildingNavResult`（新建节点+连接+`"outside"`类型的待接路网端点）。调用完立刻`MergeBuildingNavigation(building, navResult)`：

- `result.nodes`/`result.vehicleNodes`登记进`navAnchorNodes`；`result.connections`双向插入`pedestrianNavGraph`；`result.vehicleConnections`**只按Connection自己的Start->End单向插入`vehicleNavGraph`**（车道有方向性，方向由`Building::BuildVehicleNavigation`按模板数据算好，Map不重新判断）。`Building`侧的实现是`BuildPedestrianNavigation`/`BuildVehicleNavigation`，共用`Building::BuildNavigationGraph`（按`isVehicle`选读行人/车辆导航数据），见`building.md`。
- `result.outsideNodes`（行人）以及`result.vehicleEntranceNodes`/`vehicleExitNodes`（车行，方向由layout的`entrance`/`exit`端点直接给出；同一个node可同时在两个清单里，各产生一个开口）：用`building->GetBoundaryRoad(building->GetDirection())`找到朝向的边界Road，`ProjectPointOntoRoad`求t，用法向偏移符号判断building在哪一侧（`>=0`为side0，`useForwardSide=true`，同`RoadJunction::Build`的`perp0`约定）。**这里不立即`AddRoadAccessNode`**，只记进`pendingBuildingRoadAccess`（`PendingRoadAccess`有`isVehicle`/`isExit`两个字段）。building没有可用边界Road（`GetDirection()`仍为-1，mod没能兜底选方向）时不产生pending项，端点仍通过`result.nodes`登记进`navAnchorNodes`（只是不连路网）。
- **宿主路重选（2026-11-14修复）**：`Lot::SplitWithPath`只记了Lot每条边的一条宿主Road，但检查盘路网里一条边常跨过好几段共线的Road（T字路口把路拆成多段），端点落在宿主之外时`ProjectT`夹到t=0/1，小路的锚点全挤到宿主一端的路口上，表现为一片小路的线在路口处缺掉、斜着连向同一个路口（修复前随机1024图里有70~250条贯通线端点偏离小路中轴线10~30单位）。`FlushPendingPathRoadLinks`开头按端点实际位置检查宿主：端点离宿主中线超过`半宽+1`就在`GetRoads()`+`GetPathRoads()`里找包含该点(距离<=半宽+1，取最近)的Road，换成它并用`ProjectPointOntoRoad`重算t，同时把划地时给原宿主挖的`RoadOpening`搬到新宿主。附近没有别的路时保持原宿主。
- **小路接小路的处理顺序（2026-11-08修复）**：`FlushPendingPathRoadLinks`用Kahn拓扑排序决定`ConnectPathRoad`顺序。除了同一(road,side)内按物理位置的依赖，还要保证"host是小路时，host自己的link先于挂在它上面的link"：小路的`throughLines`在它自己的`ConnectPathRoad`里才建，host还没建时`BreakThroughLine`找不到线段返回nullptr，这一端退化成孤立锚点，整条小路和它旁边的建筑从行人图里脱开（修复前约13%的建筑孤立、25%的寻路失败，全是小路上的建筑；当时的 EconSim `pathtest` 模式(工具已于后来删除)可复现统计，修复后失败为0）。小路没有宿主路的那一端（`hostRoad==nullptr`）是自由端(死胡同)，两条车道各留一个孤立锚点；`ConnectPathRoad`在死端把到达侧车道的锚点接到离开侧车道的锚点(掉头连接)，否则挂在这条小路上的车库入口/出口会单向(测试管线 world 套件 full 档 seed 14 抓到：20个车位车能出不能进)。 **2026-11-16补充**：组内相邻的软顺序在相邻小路互相交叉时极易成环（实测一个城市上千条link几乎全在环里），环兜底不能再按原始下标追加（会让挂在小路上的link先于宿主小路处理）；现在硬依赖(小路挂小路)单独记`hardIn`，卡环时选"硬依赖已满足、软入度最小"的link继续。
- **`FlushPendingBuildingRoadAccess()`**（`InitBuildings()`末尾调用）：先用`ResolveAccessLane`预判每项最终落在哪条车道，按`(road, side, laneIndex)`分组（`isVehicle`是第一排序键，车行/人行是独立车道空间），组内按该车道通行方向排序（side0沿Start->End即t升序，side1沿End->Start即t降序）再依次`AddRoadAccessNode`（开口宽度固定`kAccessOpeningWidth=1`）+建`Connection`：人行双向；车行单向，出口`outsideNode->access node`、入口`access node->outsideNode`。**为什么要延后排序**：三段落地循环的遍历顺序（显式占位按注册id、权重按lot、园区内部按`zones`这个`unordered_map`）与building在road上的物理位置无关；若就地断开，物理上靠后的building可能先断，把靠前building还没轮到的"剩余尾巴"抢先切掉，断点次序与物理顺序错位，行人贯通线在可视化上出现连线交叉/跳跃。building内部导航图和路网导航图因此共享同一个断点，不是靠坐标凑近似。

`ForwardBuildingHatches(building)`（每个落地路径里`MergeBuildingNavigation`之后）处理**地下室->世界地形的挖洞**：building有basement（`GetBasementCount()>0`）时，只取`building->GetFloor(-1)`（离地表最近的那层basement，越往下离地表越远，只有最上面那层会凿穿室外地表）的hatch，局部ratio坐标经`building->LocalToWorld`换算成世界中心（尺寸不用换算，旋转由`AddHatch`的`rotation`参数单独处理），逐个`AddHatch(quad, building->GetRotation())`——与roadnet隧道口复用同一套挖洞机制。不用于挖building自己楼层的`Ceiling`/`Ground`（那些照模板原样绘制）。

### ConnectPathRoad（小路正式接导航图）

`ConnectPathRoad(const PathRoadLink& link)`把`Lot::SplitWithPath`产出的一条小路接入导航图。调用点在`InitZones()`/`InitBuildings()`的每次`RequestPlacement`/`FillRemainder`前后各记一次`lot->GetPathRoadLinks().size()`，把新增的link记进`pendingPathRoadLinks`——**不管placement最终成功还是失败都要记**（`SplitWithPath`的小路即使整体请求失败也已是持久化的几何，被某个freeLot的边界引用着）。三段落地循环结束后统一`FlushPendingPathRoadLinks()`。

**为什么不就地调用、要按物理顺序处理**：lot的遍历顺序（`GetLots()`原序、按free acreage降序、`zones`哈希序）与小路在共享host道路上的物理位置（弧长t）无关；物理上靠后的先断会抢切靠前者的剩余尾巴，与`FlushPendingBuildingRoadAccess`同类问题。**这类bug更隐蔽**：导航图仍全联通，不报错不崩溃，只是路径在断点附近"先跳到更远的断点再折返"出现局部绕路。`FlushPendingPathRoadLinks()`因一条link占两个touch（`endRoad1/endT1`、`endRoad2/endT2`，可能在不同host road上）、两端必须在同一次`ConnectPathRoad`里处理（要一起建小路自己的4条贯通线），不能把touch当独立工作项排序，所以：用`ResolveNearSide()`（`ResolvePathEndAnchors`开头近侧判定的纯查询版）预判每个touch落在host的哪一侧，按`(road, side)`分组、组内按通行方向排序，用组内相邻touch构造"link A先于link B"的依赖边，Kahn拓扑排序得到link的全局处理顺序，再依次`ConnectPathRoad`。路网几何很反常时才会出现环，环内剩余部分按原始发现顺序追加（不阻塞不崩溃，环内仍可能有局部绕路，是已知兜底）。调用点在`InitBuildings()`末尾、`FlushPendingBuildingRoadAccess()`之前。

三条规则：

1. 小路横断面固定为中轴线两侧各0.3单位车道、再往外0.2单位人行道（`PathLaneSpec`，`geometry.h`）。
2. **小路接"大路"（`endRoad`非空且`!IsPathRoad()`）**：用小路伸向自己另一端的方向与大路在`endT`处`perp0`的点积判断最靠近小路的一侧（`dot>=0`为side0，否则side1）——小路总是往所属Lot空闲空间那一侧延伸，天然指向近侧。只处理这一侧：车行道断出2个node（`fromAnchor->Nin->Nout->toAnchor`，保留大路直行不中断），`Nin`接小路"驶入"方向车道、`Nout`接"驶出"方向车道；人行道同理断出`Pa`/`Pb`接小路两条人行道（人行边双向，不区分驶入/驶出）。近侧选车道用最外侧（下标size-1）；近侧没有该类车道（单行道）而退化用远侧时选下标0（紧贴中心线那条，小路此时紧贴中心线这一侧；若仍选outermost，所有退化到同一远侧的小路会挤到同一条车道上）；两侧都没有就退化成孤立锚点。`Nin`/`Nout`（`Pa`/`Pb`）不能在同一坐标上断两次——会得到两个重合的node，小路自己的side0/side1贯通线首尾重合成一条线（视觉上只有中轴线一条车道）。所以沿小路自身`pathPerp0`方向按车道/人行道半宽各偏移一点，让两个断点落在小路两条车道各自的延长线上。**`pathPerp0`必须用小路自己Start->End方向算，不能用"离开当前端、伸向另一端"的方向**（后者在Start/End端相反，side0/side1会在两端对应物理上相反的两侧，两端同一下标拼成一条线时交叉）。
3. **小路接"小路"（`endRoad`非空且`IsPathRoad()`）**：被连小路的近侧、远侧车行道/人行道各断出2个node，共4个车行node：近侧2个直接按规则2接新小路的2条车道；远侧2个不直接接新小路，而是单向搭桥到近侧对应node（远进入点->近进入点、近合并点->远合并点），让被连小路远侧车流也能绕到近侧拐进新小路，同时不影响其自身两侧车道的直行连接。人行道套用同一近/远侧模型（远侧与近侧对应node之间双向搭桥）。

"断出2个node"就是对同一`(road,isVehicle,side,laneIndex)`连续调两次`BreakThroughLine`，天然形成`fromAnchor->Nin->Nout->toAnchor`，无需额外拼接逻辑。这条路径**不调`Road::AddOpening`**：`SplitWithPath`创建小路时已在大路上标过跨越整个`pathWidth`的开口。

`ResolvePathEndAnchors(path, isStartEnd, hostRoad, hostT, outVeh, outPed)`解出小路在某一端的4个锚点（车行side0/1、人行side0/1）；`hostRoad`为空=孤立端点（4个新node，位置按小路自己的`perp0`偏移）。`ConnectPathRoad`拿两端各4个锚点后建小路自己的4条贯通线（车行side0 Start->End、side1 End->Start，人行两侧各自双向，与`InitRoadnet`对普通Road的规则一致），登记进`throughLines[path]`。小路自己两侧人行道之间不建"穿过小路本身"的横道（真实`RoadJunction`会建，小路不需要）。

### Zone内部布局（围墙/大门/出入口/内部道路/内部建筑）

`ZoneMod`的`walls`/`gates`/`vehicleEntries`/`vehicleExits`/`pedestrianAccess`/`internalRoads`/`internalBuildings`七个成员（字段语义见`zone_mod.md`），`InitZones()`对每个成功落地的`Zone`读一遍。围墙/大门纯数据搬运（渲染在Forever层）；出入口/内部道路/内部建筑需要Core实际接图/实例化：

- **`ZoneLocalToWorld(zone,x,y)`**：zone局部坐标（**原点在zone矩形中心**，与`Lot`局部坐标系原点在WEST-NORTH角不是同一约定，只用于Zone内部布局这几个结构体）转世界坐标，标准2D旋转，与`Lot::GetPosition`同一套cos/sin写法。
- **`ConnectZoneAccessPoint(zone,x,y,width,isVehicle,isEntry,anchorCache)`**：比较到zone四条边的局部距离找最近的一条（对应`FACE_DIRECTION`），取`zone->GetBoundaryRoad(direction)`；没有对应边界Road或该侧没有对应类别车道时返回`nullptr`（出入口一定要连到真实道路，连不上说明mod配置有问题，不静默退化成孤立锚点——与`ResolvePathEndAnchors`遇到无路可退化成孤立锚点不同）。找到host road后：用`ProjectPointOntoRoad`算t（曲线host也准确）；用zone中心相对该点`perp0`的点积判断zone在哪一侧；取该侧最外侧车道，`ComputeLaneAnchorPosition`+`BreakThroughLine`断出node，车行再补一个`RoadOpening`（`forwardSide`=落到的side是否为0；行人不记开口）；再在zone自己的世界坐标点`MakeIsolatedAnchor`一个"zone侧"锚点（登记进`anchorCache`），两个锚点间建一条`Connection`：车行按`isEntry`单向（true=road->zone），行人双向（忽略`isEntry`）。
- **`ConnectZoneInternalRoad(zone,spec,anchorCache)`**：把`ZoneInternalRoadSpec`实例化成真正的`Road`（`mesh=""`/`unit=0.f`，与小路同样"不参与`BuildRoadInstances`铺设、只连导航图"）。`spec`只能是"一条车辆单行道"或"一条人行道"二选一（`isVehicle`+单个`width`），固定用side0：车行沿Start->End单向插入`vehicleNavGraph`，人行双向插入`pedestrianNavGraph`。要双向车行/车行+人行都通，`ZoneMod`需声明多条`ZoneInternalRoadSpec`（端点相同的在`anchorCache`里自动合并）。锚点位置用`ComputeLaneAnchorPosition`（t=0/1，side=0；单车道时偏移恰为0，等价于中轴线坐标，保留调用只为与大路/小路同一套写法）。端点与`anchorCache`里已有世界坐标（含车行/行人类别——同坐标车行和行人各自独立）在`ZONE_ANCHOR_MERGE_RADIUS_SQ`（1个地图单位的平方）内重合就复用同一个node(多个候选时取最近的，不是第一个：车行入口/出口坐标很近，取第一个会让出口锚点接不上内部车道)，否则`MakeIsolatedAnchor`新建并登记；**新建锚点的Z取内部路端点的实际高度**(内部路两端本来就在zone地面上，不能写死0，否则高台园区路线会接到平台下面)。容差要大于车道偏移量级（0.15~0.4），才能让出入口锚点（mod声明的原始坐标）与带偏移的车道锚点自动桥接，又远小于zone尺寸（不会误合并），是刻意的近似。
- **`PlaceZoneInternalBuilding(zone,spec,builtInternalRoads,mod)`**：`ZoneLocalToWorld`算世界中心，`SetPosition`，`SetParentZone(zone)`+`SetParentLot(zone->GetParentLot(), spec.relativeRotation)`（`GetRotation()`走`parentLot`转发链，直接复用zone的`parentLot`所以基准天然一致，见`zone.md`），再用`builtInternalRoads`按`spec.roadIndices`（`FACE_DIRECTION`->下标）解析`Road*`逐个`SetBoundaryRoad`。`mod`是调用方为这个spec单独`CreateBuilding(spec.type)`出来的独占实例。内部不调`Layout()`，由`InitBuildings()`拿到返回的`Building*`后统一调。

`anchorCache`（`vector<tuple<float,float,bool,Node*>>`，`InitZones()`里每个zone一份）由出入口和内部道路共用，这是"内部道路端点恰好落在出入口位置时自动接上外部道路"的唯一机制：没有专门的桥接逻辑，纯靠坐标（含类别）重合复用同一个node。

### 寻址（Zone/Building/Room按名字/分层地址查找）

`zones`/`buildings`是`unordered_map<string, Zone*/Building*>`（`GetZones()`/`GetBuildings()`返回map）。

- **名字唯一性由mod自己保证**：`Zone::GetName()`/`Building::GetName()`转发`mod->GetName()`，mod构造函数里用`static int count`编号拼进返回值（每个mod实例独占服务一个Zone/Building，计数器天然对应"第几个真正落地的实例"）。`AddZone`/`AddBuilding`（私有）按`GetName()`插入，重名返回false并`debugf`警告、不生成消歧名字（只是兜底，触发说明某个mod的计数器有问题）；调用方发现false就`delete`刚构造的对象（`~Zone()`/`~Building()`顺带销毁独占的mod实例，不泄漏）。
- `GetZone(name)`/`GetBuilding(name)`是对map的简单`find`。
- **`LocateZone`/`LocateBuilding`**：按"Block->Zone->Building"解析地址，"Block"等价于顶层`Lot`。`Roadnet::AllocateAddress()`已在`InitRoadnet()`给每个顶层Lot登记了所有临街道路的`(road,index)`地址对（角地块可有多个，`Lot::AddAddress`/`GetAddresses()`），`LocateLot(road,index)`转发`Roadnet::LocateLot`——角地块的多个地址都指向同一个Lot，用哪个都查得到。格式：`"<road> <index> <zoneName>"`、`"<road> <index> <buildingName>"`（直接落在这个Lot上、没有`parentZone`的Building）、`"<road> <index> <zoneName> <buildingName>"`（Zone内部的Building，`Zone::GetInternalBuildings()`按name匹配）。`istringstream`按空格切分，找不到返回`nullptr`。路名是第一个 token，不能为空或含任何空白：`Road`构造时检查，不合法直接抛`DataException`（防止整条路因地址解析不了而静默查不到）。
- **`LocateRoom`**：格式末尾再加房间号（`"... <buildingName> <number>"`或`"... <zoneName> <buildingName> <number>"`）；取最后一个token当房间号，其余拼回交给`LocateBuilding`，再在`building->GetRooms()`里线性找`GetNumber()`匹配的Room。**绿化区地址**：`"<路名> -1 <绿化名> <圆序号>"`(连了路的绿化区)，`-1`让`LocateZone/Building/Room`返回空，由`LocateGreen`接手，见上面InitGreens和`green.md`。没有`LocateComponent`：Component没有`GetAddress`，不参与地址体系。正向查询（对象->地址）是`Lot::GetAddress()`（取`GetAddresses()[0]`）/`Zone::GetAddress()`/`Building::GetAddress()`/`Room::GetAddress()`，每层是"上一层地址 + 空格 + 自己的Name/门牌号"，格式与上面一一对应。

- **类型/实例请求**(`RegisterMapRequests`)：`zone types`/`building types`/`room types`返回地图上现有实例的mod id(去重排序)，`zone list`/`building list`/`room list {type}`返回这个类型全部实例的地址，手机导航app(`player/navigation.md`)用，见`common/implement.md`。

### 人口对接（Map不持有Citizen/Populace）

`Populace`是与`Map`平级的顶层Core类（不知道Map存在），Map只单向读外部传入的`Populace`，详见`Source/Core/populace/populace.md`：

- `ComputeAccommodationTarget()`：遍历所有building的room，`IsResidence()`的累加`ResidenceCapacity()`并数住宅房间数；累计容量小于住宅房间数两倍时目标人数=住宅房间数（每间至少一人），否则=累计容量的一半。`ComputeWorkCapacity()`：全部`IsWorkspace()`房间的`WorkspaceCapacity()×2`之和（容量是满编，岗位最多可超编到2倍，所以劳动力上限按2倍算），不参与人口随机采样，`Populace::Init(accommodation, workCapacity)`在随机扰动之后用它给人数封顶，避免劳动力远多于岗位造成大面积失业。
- `GetAllComponents()`：拍平每个Building的`GetComponents()`，供`EnsureSocietyGenerated()`喂给`Society::Init`（Society不知道Map/Building）。
- `Checkin(populace)`是**两个独立步骤**，"房产归属"决定每个zone/building/room的`owner`/`stated`，"住处分配"决定谁实际住进哪个room（owner可以从没住过，相当于房东），见`room.md`：
  1. **房产归属**：只在有成年citizen时进行。每个zone先`GetRandom(100)`在"公有（`stateOwnedChance`，写在各自mod里，换算百分数）/整个zone归一个随机成年人私有（`kZoneOwnershipChance`=2）/下探到各building"三选一；building一级同样三选一（公有/私有`kBuildingOwnershipChance`=5/下探到各room各自随机`SetOwner`）。**一旦某级判定"整体统一归属"，owner/stated一路级联写到其下所有building/room**；下探分支里上一级保持默认（`nullptr`/`false`），不需要显式重置（只在统一归属分支才调setter）。不属于任何zone的独立building单独走一遍building级roll，**跳过`GetParentZone()`非空的**（避免覆盖zone级联下来的归属），详见`populace.md`"房产归属"。
  2. **住处分配**：遍历所有building的room，`IsResidence()`的每个room贡献1个名额（不按`ResidenceCapacity()`重复贡献，那个只用于城市级目标）。按"一个家庭消费一个名额"算法：只遍历成年且还没房间的citizen，每人`GetRandom(pool.size())`抽一个名额（swap-remove出池）；配偶（`GetSpouse()`非空、还没房间）以90%概率（`GetRandom(10)>0`）跟着搬进同一间；未成年子女（`GetChildren()`里年龄<18且没房间的）无条件一起搬，**不依赖配偶是否同住**（否则单亲家庭的孩子永远分不到房间）。未成年citizen不独立抽房间。成年人都分完后，还没房间的未成年人(父母在人口生成时没物化，开局就没有父母)按兄弟姐妹(`RELATIVE_SIBLING`亲属经历)分组，每组再抽一个名额合住一间、自成一户，没有兄弟姐妹的一个人住一间(2026-12-12；名额用完了就分不到)。`SettleCitizen(citizen, room)`让citizen住进room：家（`SetRoom`/`SetBuilding`/`SetZone`/`SetLot`+`room->AddResident`，户的归并见`populace/household.h`）和当前位置（`SetCurrentRoom`，内部维护`room->occupants`）都设成这里；`Checkin`和`spawn_npc`的home字段共用。**这一步完全不碰`owner`/`stated`**。
- **`BuildEstateAssets()`**：`Checkin`之后（或读档恢复人口段的归属之后）、`Society`创建之后调用，按归属建`EstateAsset`（`Map`持有），**只记最高层**：园区有owner/stated→1个园区资产；建筑有归属且和所在园区的归属不同→建筑资产；房间有归属且和所在建筑的归属不同→房间资产（zone/building整体归属级联下来的同值下属不重复建）。私有的挂进`Citizen::GetAssets()`，公有的收进`GetStatedEstateAssets()`交给`Society::SetGovernmentAssets`。重复调用先清旧的，不存档，见`player/asset.md`。
- 调用顺序：`BuildMapBuildings()`（里面跑`InitBuildings()`）->`EnsurePopulaceGenerated()`里依次`populace->Init(map->ComputeAccommodationTarget(), ...)`->`map->Checkin(*populace)`，靠`BuildGenerationStages()`里各阶段的登记顺序保证，见`ForeverFrameworkActor.md`。

### 门系统、电梯、实体脚本、ApplyChange

- **门**：`CreateDoor(kind, zone, building, room, tag, spec, x,y,z,width,height,yaw,level,isVehicleGate)`创建一扇真正放了门扇的门（`DoorSpec.blueprintPath`非空才被调用方调用，见`door.h`的`ResolveDoorSpec`）：分配全局唯一id（`"Door"+doorCount`），按"所属对象名+spec.name"分组计数生成交互名（`<所属对象> <spec.name><n>`，n从1开始；所属对象名：Building/Zone用`GetName()`，Room用`GetAddress()`——Room的`GetName()`只是类型标签，不唯一），`spec.name`非空才有交互名/Script，登记进`doorsById`/`doorsByInteractName`/`allDoors`（都不持有，门的生命周期归创建它的Zone/Building/Room的`doorEntities`）。几何由调用方（`Zone::BuildDoors`/`Building::BuildDoors`）算好传入，这里不做几何计算；`tag`只记在Door上供查询。`InitZones()`在`zone->Layout()`之后、`InitBuildings()`各落地路径在`building->Layout()`之后调`BuildDoors(*this)`。完整设计见`door.md`。
- **电梯**：`CreateElevatorCabin`/`CreateElevatorFront(building, specIndex, number, spec)`（`Building::BuildElevators`成对调用）分别创建轿厢`ElevatorCabin`和门口`ElevatorFront`，交互名`"<building名> 电梯<n>轿厢"`/`"<building名> 电梯<n>门口"`（n=这栋楼已建电梯数+1，两者相同），轿厢初始停在1楼（楼层夹到`[minFloor,maxFloor]`），分别登记进`elevatorCabinsByName`/`elevatorFrontsByName`（不持有，归`Building::elevatorCabins`/`elevatorFronts`）。`FindElevatorCabinByName`/`FindElevatorFrontByName`按交互名查。见`cabin.md`/`front.md`。
- **`FindAssetByName(name)`**：遍历全部room的资产（含容器内容，`FindDescendant`），找不到返回`nullptr`；玩家身上/地上的见`Player::FindAssetByName`。
- **实体脚本**：`ZoneMod`/`BuildingMod`/`RoomMod`各有两个非虚字段`scriptModName`（默认空=脚本没有ScriptMod）和`milestoneNames`（里程碑脚本名数组，默认空），约定同`DoorSpec`/`ElevatorSpec`：**`milestoneNames`非空才创建Script**。Zone/Building在`Layout()`里把这两个字段快照到自己身上（Room在构造函数`SetProperty()`之后快照）。`BuildZoneScript(zone)`（`InitZones`里`BuildDoors`之后）、`BuildBuildingScripts(building)`（各落地路径`BuildElevators`之后，同时给这栋楼每个Room建）创建Script并写入变量`name`、`address`（Room另有`building`）；已有Script的实体跳过，重复调用安全。读档不跑`Layout`，Zone/Building的快照字段进存档（`world.map.structures`），Room的由重建时的`SetProperty()`重新得到，`MapSaveCodec::ReadStructures`末尾调`BuildAllEntityScripts()`补建，脚本状态仍由`script`恢复（键`zone:<名>`、`building:<名>`、`room:<地址>`）。Script归实体持有，实体析构时释放。**进出事件只发给对应实体自己的Script**：玩家进出zone/building/room时UE层（`BroadcastPlayerLocation`）只发给被进出实体的Script（没挂脚本就不发给任何人），`system.player.zone/building/room`系统变量照常更新；实体脚本仍收到`game_start`、计时器等普通广播。示例见`Forever_UE/Resource/Story/entity_event.script`。
- **`ApplyChange(change, context)`**：认识的Change一律返回true（不管目标找没找到，找不到静默忽略，与`Traffic::ApplyChange`同一宽松约定），否则返回false。目前处理：`AddOptionChange`/`RemoveOptionChange`（按名字依次尝试Door、电梯轿厢/门口、房间资产，都可能命中）、`LaunchElevatorChange`（`elevator`填轿厢名或门口名，门口名找它关联的轿厢；`floor`非空时直接按层号发车，否则`command`经`ParseElevatorCommand`解析层号：`B`/`b`后跟数字n->-n，否则取第一个数字n->n-1；`cabin->Launch(level)`，之后由Core的`WorldStep::Step`→`Map::AdvanceElevators`推进，不再依赖UE楼Actor）、`SetDoorChange`（`access`布尔表达式：true=常开，false=常锁）、`RegisterDoorChange`（`pass`留空按true）、`RecordObjectChange`（按`object`类别（zone/building/room）和`kind`过滤收集候选地址，排序后`policy=="random"`随机取一个、否则取第一个，写进`variable`；变量名规则同`set_value`；对只读变量打警告）。

### 路径规划（测试导航与公交）

- **`PlanVehicleRoute(startRoom,x,y,destRoom)`**转调`PlanVehicleRouteToNode`，返回`VehicleRoutePlan{status, points}`（地图单位折线，z只是图里的参考高度，真实高度由UE侧贴地决定）。起点在房间里（`startRoom`非空）-> 从`startRoom->GetNavigationNode()`出发（房间没有车行出边=`NO_ROAD_CONNECTION`；起点就是目的节点=OK且points为空）；否则在大路+小路+Zone内部路里按垂足距离取最近几条（`kEntryRoadCandidates`=2条"有车道"的路，每条两个行驶方向各调一次`GetLaneSegmentAt`，所以入线寻路`FindVehiclePath`共2~4次），取"车->垂足->车道下一个锚点->寻路到目的节点"总长最短的。找不到通路时退而求其次，用第一个拿到车道段的候选画"接到路上"的短折线，status=`NO_PATH_TO_DESTINATION`；根本接不上路（附近没有可用车道）=`NO_ROAD_CONNECTION`，points为空。
- **车头夹角**：`PlanVehicleRouteToNode(useHeading=true)`不硬过滤反向车道，而是把"车道方向与车头夹角"线性折算成额外距离（180度=`kHeadingPenaltyMapUnits`=1.5即15m）加进候选总代价，所以8m外的锐角车道优先于2m外的钝角车道（窄路上掉不了头）。
- **`PlanVehicleRouteToNode(startRoom,x,y,destNodeId,...)`**：终点是`vehicleNavGraph`节点id或已登记的辅助节点（公交站）id，不要求是房间；`destNodeId`既不在图里也不是辅助节点->`NO_PATH_TO_DESTINATION`且points为空。**`PlanVehicleLeg(fromNodeId,toNodeId)`**：节点到节点（任一端可为辅助节点），公交循环里站到站用；from==to只给一个点（辅助节点坐标）。
- **`GetLaneSegmentAt(road,x,y,dirX,dirY,out)`**：纯只读查询，不修改任何共享状态。用`ProjectPointOntoRoad`求t，用(dirX,dirY)与road在t处切线的点积判断同向侧，经`ResolveAccessLane`+`throughLines`（与`BreakThroughLine`同一套私有机制）找到覆盖t的那一段，返回段两端锚点与车道上的垂足世界坐标。road为空、没有车行道、或t不在任何已知段内返回false。
- **辅助导航节点`AuxNavNode`**（`RegisterAuxNavNode`/`UnregisterAuxNavNode`/`FindAuxNavNode`）：公交站的`stationNode`不在`vehicleNavGraph`里（`Station`自己拥有这些对象，导航图参与存档读写和析构释放，不能塞进去），在Map里单独登记（运行时、不存档、不拥有）。站作终点=路径到`laneFrom`再走`inEdge`；站作起点=先走`outEdge`再从`laneTo`出发；同一段车道上起点在上游的两个站=两个stationNode直线弦（`AppendLegPoints`）；室外起点恰在站所在车道段、位于站上游=垂足直接开到站（`direct`）。`Station::EnsureRoadLink`登记、`~Station`注销，见`traffic/route.md`"公交接入路网"/"同车道特例"。
- **`PlanPedestrianRoute(startRoom,x,y,destRoom,z)`**：`startRoom`有行人导航节点->从该房间节点出发；否则(走在半路上重新规划、玩家导航线)**接到离(x,y,z)最近的行人边上**(2026-12-13)：
  遍历行人图的边，按弦求垂足距离留最近8条(带控制点的曲线边再按采样折线重算)，从最近的一条开始，垂足沿边走到起点端或终点端再接图上的路线，两头取总长短的；两头都不通换下一条。
  points第一个点是垂足，edges第一段是这条边的一部分。`z`=脚底高度(地图单位)，给了按3D距离比(楼里上下层同一位置的走廊不会接错层)，NaN=只比水平距离。
  **为什么不接最近的节点**(以前的做法：最近的6个节点逐个试)：人行道贯通线只在路口和建筑接入点有节点，人走在人行道中段时最近的节点常常是墙后房间/楼内的节点，
  路线就直线穿墙进房间、再从房间绕出楼(UE里表现为市民朝楼走、被外墙挡住)。图里一条边都没有时才退回按最近节点。
  OK：points是完整折线，起点==终点时只有一个点；`NO_PATH_TO_DESTINATION`：找到了接入点但图不连通，points只含接入点(垂足或起点节点)；`NO_ROAD_CONNECTION`：行人图里没有任何可用起点节点（或目的房间没有导航节点），points为空。

### Registry引用成员

`terrainFactory`/`roadnetFactory`/`zoneFactory`/`buildingFactory`/`roomFactory`/`componentFactory`/`scriptFactory`七个Factory不是Map自己持有，而是引用`Registry::Get()`那份整个进程只注册一次的实例（所有concept集中注册的地方，不只是map域，见`common/registry.md`）。mod dll的发现/注册（`LoadLibrary`+`RegisterConcept`）与"实际生成/销毁地图对象"完全分开：Map每次开局构造/结束析构都不会重新扫描dll，也不会丢失已注册的mod类型。引用成员只能在构造函数初始化列表绑定，所以`map.cpp`必须include `common/registry.h`；**声明顺序必须与初始化列表书写顺序一致**（C++按声明顺序初始化）。`scriptFactory`给门/电梯/实体Script创建用。

## 路径边序列（`NavEdge`）

`VehicleRoutePlan` 除了 `points` 还有 `edges`：每项 `{Connection* edge, firstPoint, lastPoint}` 表示 `points[firstPoint..lastPoint]` 这段折线走的是哪条 Connection（车道边和路口连线都有，相邻两段共用端点）。`PlanVehicleRouteToNode`/`PlanVehicleLeg`/`AppendLegPoints` 车行路线填；室外起点接入车道的第一段是车道边的后半段（垂足→下游锚点），起点到垂足那一小段不属于任何 edge。`PlanPedestrianRoute` 也填（用 `FindPedestrianEdge` 回查）。`FindPedestrianEdge(from,to)` 是只读的行人图查边，线程安全。路口通行管理（`traffic/junction.md`）按 `Connection*` 指针识别路口连线。

### 拆除（DemolishAlongStrips）

`Map::DemolishAlongStrips(strips, keep)`：火车轨道(`RouteMod::AddDemolition`)请求的拆除。只能在生成阶段、`InitVegetation/InitLamps`之后、网格生成之前调用(`Route::Build`里，`Traffic`阶段)。
- **命中判定**：楼体(body，不是整块Building区域)四角世界多边形，与折线条带(宽width)相交(端点在内，或到边距离<=半宽)。命中园区内部建筑 → 整个园区(含全部内部建筑、内部小路)一起拆；`keep(building)`为true的建筑(`stationMod`)不拆，园区里有keep的建筑则整个园区不拆。
- **清理清单**(新增的"所属记录"`entityNav`：Building/Zone -> 它独占的导航节点 + 它在路上挖的车行开口)：门/电梯反注册(`doorsById/doorsByInteractName/allDoors/elevatorCabinsByName/elevatorFrontsByName`)；导航图里与这些节点相邻的边全删、节点从`navAnchorNodes`摘掉并delete(车行图是单向边，整图扫一遍清指向被删节点的边)；`Road::RemoveOpening`撤销开口；`RemoveBuildingHatches`撤销基坑洞；`Vegetation::RemoveIf`清掉楼体(body，不是整块Building区域，余量仅0.1)/园区范围内的树(之前用Building区域+0.5余量，会误删相邻大路的行道树)；园区内部小路的`throughLines`/`internalRoadOwner`；最后从`buildings/zones`摘掉并delete(先建筑后园区)。
- **记录来源**：`MergeBuildingNavigation`(楼内节点)、`FlushPendingBuildingRoadAccess`(`PendingRoadAccess::owner`，车行开口)、`ConnectZoneAccessPoint/ConnectZoneInternalRoad`(园区锚点/开口)、`BreakThroughLine`(在园区内部小路上新建的访问点归园区，`internalRoadOwner`)。**接路网时在公共道路贯通线上断出的访问节点留在路网里**(二度点，无害)，只删它与楼之间的连接边。
- **不处理**：读档时`entityNav`不重建(读档后不再拆)；拆掉后留下的空地不会被重新填充；`Station`已建好的带`stationMod`建筑不拆，所以不会有悬空Station。

## 存档

地图域整体由`map.h`的`MapSaveCodec`（`Map`的friend）写进存档/按存档重建，读档时不跑`Init*`里的任何生成，详见`map.md`。`orphanLots`只在读档时有内容：自适应占位用过的嵌套子块（生成时已从父块摘掉，新开局无人持有），读档后由Map持有、`~Map()`释放。

## 依赖关系

- 依赖：`terrain.h`/`terrain_factory.h`、`roadnet.h`/`roadnet_factory.h`、`zone.h`/`zone_factory.h`、`building.h`/`building_factory.h`、`door.h`、`vegetation.h`、`lamp.h`、`map/room.h`（`Checkin`/容量统计用`IsResidence()`/`ResidenceCapacity()`/`IsWorkspace()`等）、`populace/populace.h`/`populace/citizen.h`（`Checkin`参数类型，单向依赖，Populace/Citizen不反过来include map域头文件）、`geometry.h`（`Quad`/`Node`/`Road`/`Lot`等）、`story/change.h`/`script.h`/`script_factory.h`（`ApplyChange`与实体脚本）、`player/asset.h`（`FindAssetByName`）、`common/config.h`、`common/registry.h`、`common/utility.h`（`debugf`/`GetRandom`）。
- 被谁依赖：`Source/Forever/Framework/ForeverFrameworkActor`（持有`Map*`，`BuildMapTerrain`/`BuildMapRoadnet`/`BuildMapZones`/`BuildMapBuildings`/`BuildMapVegetation`/`BuildMapLamps`这几个阶段依次调用`InitTerrains`/`InitRoadnet`/`InitZones`/`InitBuildings`/`InitVegetation`/`InitLamps`；`ComputeAccommodationTarget`+`Checkin`在`EnsurePopulaceGenerated`里）、`ForeverTerrainFrameworkComponent`（读格子数据建mesh）、`ForeverRoadnetFrameworkComponent`（`GetRoads()`/`GetJunctions()`/`GetLots()`/`GetPathRoads()`/`GetPathRoadMaterial()`/导航图）、`ForeverZoneFrameworkComponent`（`GetZones()`）、`ForeverBuildingFrameworkComponent`（`GetBuildings()`）、`ForeverPopulaceFrameworkComponent`（寻路）、`ForeverStoryFrameworkComponent`（`GetAllDoors()`/`FindDoorByName`/`FindDoorById`）、`Traffic`（`FindVehiclePath`/`PlanVehicle*`/辅助节点）。
- 存档`MapSaveCodec`依赖：`map/*`、`common/archive`（`ByteWriter`/`ByteReader`/`SaveArchive`）、`common/save`（`JsonStateWriter`/`JsonStateReader`、段版本表）。
- `MapSaveCodec`被谁依赖：
  - `common/save.cpp`（`SaveGame::BuildArchive`）；
  - `Forever/Framework/ForeverFrameworkActor.cpp`（读档时 `BuildMapTerrain` 改走 `MapSaveCodec::Load`，后面几个 `BuildMap*` 阶段跳过对应的 `Init*`）；
  - `Forever/Mod/ForeverSaveSubsystem.cpp`（`Forever.SaveRoundTrip`）。

## 补充说明
- `Map::Tick`没有每帧逻辑，只做一件事：把游戏时钟(`routeClock`，秒)推进到`currentTime`，并每游戏小时清一次行人路线缓存里超过25游戏小时没命中的条目(见"行人路线缓存")。

## 导航线相关：外部连接点与到任意点的车行规划

- `Building::GetOutsideNodes()`：行人导航模板里"outside"端点（1楼外部连接点），`Map::MergeBuildingNavigation`在init时从`BuildingNavResult::outsideNodes`记下，节点仍由`navAnchorNodes`持有。进存档：`map`的Building段在`scriptMilestones`之后写`U32 count + 每项锚点id`，读档用`AnchorAt`还原（没加版本号，旧存档读不了）。
- `PlanVehicleRouteToPoint(startRoom,x,y,destX,destY,...)`：终点是室外任意点；取离它最近的车道段（两个方向×`kEntryRoadCandidates`条路），先`PlanVehicleRouteToNode`到该车道边的上游锚点，再补一个垂足点（最后一项`edges`是上游锚点→垂足），取总长最短的。导航线用它给"车到不了的房间"画到建筑外部。

## 车位进出库路线：PlanVehicleRouteFromSlot

`PlanVehicleRouteFromSlot(room, slot, destNodeId, vehicleLength)`：车停在`slot`里出库——从车位导航节点`C`规划到`destNodeId`
(语义同`PlanVehicleRouteToNode`)，并在最前面加倒车段`C→P`(`P=C+开口方向*(沿开口方向到第一条边终点N的距离+vehicleLength)`，即倒车越过与车位相连的connection另一端N再多一个车长，倒车结束时车身中心离N约1个车长；`vehicleLength`调用方给`VehicleMod::sizeX`，地图单位)，
`VehicleRoutePlan::reverseFirstSegment=true`；图路线里落在倒车跨度内、与倒车方向共线的前导点丢弃，倒车终点之后接路网上的点。
入库不需要特殊路线：目的地就是车位节点，layout连线+Core投影已经把锚点连到车位中心，最后一段=直线进车位，车头朝里。
车辆边是单向的，layout里车位和路径的连线要配成双向(顺+逆)才能既进又出。

## 寻路性能(2026-11-16)

`FindPath`(行人/车行共用)改走"编译图"`SearchGraph`：邻接表一次性转成下标数组，边权`CalcDistance`只算一次(原来每次松弛都采样17个曲线点)，节点坐标做A*启发(车行图以前没传坐标，等于整图Dijkstra)，启发缩放`heuristicScale`按边校验保证不高估；
每线程复用`thread_local`缓冲区(代数戳)，不再每次分配map/set；`FindPath`本身不再缓存(车辆路线因停车位每次不同、占内存大，不缓存)。图是否变了只看`NavGraph::Revision()`(O(1))：`vehicleNavGraph`/`pedestrianNavGraph`都是`NavGraph`类型。`NavGraph`**不继承unordered_map、也不暴露内部容器的非const引用**，所以没有办法绕过revision去改图：读接口(`begin/end/find/count/size/empty/at/SortedIds`，全是const)和unordered_map一致，修改只能走`AddEdge(from,to,conn)`、`EdgesOf(from)`(取/建出边表，读档用)、`RemoveEdges(from,to)`、`RemoveEdgesIf(pred)`、`EraseNode(id)`，每个都让revision+1，`SearchGraph`据此重建。以前用遍历所有边的校验和，每次寻路约0.5ms，比命中缓存本身还贵。车辆和行人用同一个接口，区别只是行人路线有缓存、车辆没有。外部(UE/测试/工具)按`const NavGraph&`取`GetVehicleNavGraph()`/`GetPedestrianNavGraph()`，别再用`const unordered_map<...>&`接。

**行人路线缓存**(`PlanPedestrianRouteFromNode`，`Plan*Green`系列经它也走缓存；从坐标出发/在路上的起点接最近的行人边，两个端点到终点的那两段也走缓存)：
- 缓存完整折线(points+edges)，放在行人`SearchGraph`里(图重建=整体作废)，键=(min(起点id,终点id),max(...))。**A→B与B→A共用一条**(行人边双向)：按min→max方向存，反向命中时`ReversePedestrianPlan`把点序倒过来、edges倒序并镜像点下标。不连通(`NO_PATH_TO_DESTINATION`)也缓存。
- 过期：条目带`lastHit`(游戏秒)，命中时刷新；`Map::Tick`每游戏小时扫一遍，`now-lastHit>25h`(`kPedestrianRouteCacheLifetime`)的删除，时钟倒退(读更早的存档)时把lastHit拉回now。暂不设数量/内存上限。
- 线程安全：缓存自己的`cacheMutex`，命中时拷贝一份返回；`GetPedestrianRouteCacheStats()`给条目数/估算字节/命中/未命中/已清理数，`ClearPedestrianRouteCache()`给测试用。
- 实测(256图，quick)：冷缓存p50约0.6ms，命中约0.002ms(正反向相同)；一条缓存约5.7KB(行人路线点数多，因为沿曲线采样)，300条约1.7MB。

## 逃跑选路（2026-11-19）
`StartPedestrianFlee(x,y,awayX,awayY)`：遍历行人图所有边取离(x,y)最近的线(点到线段水平距离)，两端点里选更背离目标的作下一个节点(另一端点记prev)；
`NextPedestrianFlee(nodeId,prevId,awayX,awayY)`：邻接里选终点方向与"目标→当前节点"方向点积最大的，不回头走prev，死胡同才回头。返回`FleeStep{ok,nodeId,prevNodeId,x,y,z}`(地图单位)。
`EnsureNodeIndex()`从`FindPedestrianPath`里抽出，两者共用。逃跑目前没有CoreTest覆盖，只在UE测试(`Source/Test/UE/ForeverTestSuites.inl`)里跑。

隧道口hatch(wall=true)存档多了`startWall/startWallBottom/endWall/endWallBottom`(端墙，见Dependence/map/roadnet_mod.md)。

## 预设→建筑（2026-11-23，线路环用）

`PlacedPreset::outputIndex`（预设在 `.roadnet output.presets` 里的原下标）；`InitBuildings` 里 `CreateBuildingAt(..., Building** created)` 建好后记 `presetOfBuilding[created]=outputIndex`（不存档）；`GetPresetIndexOfBuilding(const Building*)` 无记录返回 -1。`Map::GetTransit()` 返回 `Roadnet::GetTransit()` 的独立线路数据。

## 复活点（2026-11-27）

`PickJunctionRespawn(x,y,z)`：玩家死亡后"继续游戏"的复活点(UE`UForeverDeathFrameworkComponent::Revive`调)。收集每个路口各进路的行人锚点(`RoadJunctionApproach::pedestrianSide`，去重)，
只留有锚点的路口，先等概率挑路口、再挑锚点，返回锚点坐标(地图单位，z=地面高度)；一个都没有返回false。随机用独立的`core.respawn`域流，不动`core.map`等其它域的流。
以后有医院了改成医院门口(TODO.md)。

- **房间mod放的物品**(2026-11-26)：`BuildRoomAssets(building)`在每条建筑落地路径里紧跟`BuildBuildingScripts`，对每个房间调`Room::CreatePlacedAssets`(见`room.md`"房间mod放的物品")；"物品mod没启用"的警告按mod id去重(`warnedPlacedAssetMods`)。读档不调。

## 存档(MapSaveCodec)

地图域的存档读写，类名 `MapSaveCodec`。范围包括：
- 地形格子（含细高度）；
- 路网、Lot 树、路口；
- 导航锚点、车行图和行人图、贯通线；
- Zone、Building、Floor、Component、Room、电梯轿厢和门口（ElevatorCabin/ElevatorFront）；
- 门；
- 植被；
- 路灯。

存档系统总说明见 `Source/Core/common/save.md`。地图和建筑在这里一起恢复，原因见下面"为什么地图和建筑一起恢复"一节。

### 文件格式

地图拆成 5 个二进制段，都用 `ByteWriter`/`ByteReader` 读写，小端序。各段的版本号在 `common/save.cpp` 的 `GetSaveSectionVersions` 里登记。

| 段 | 内容 |
|---|---|
| `world.map.terrain` | 宽高；地形类型名调色板；每个格子的地形下标、可建设标记（1 字节，2026-11-21 起）、高度、水面、hatches、细高度（可选 17×17）。2026-11-24起不再存贴图段(地形材质由mod声明、读档后重新收集)；旧存档因此读不了，按约定没有版本号变动 |
| `world.map.roadnet` | 宿主的 `Node::count`；Roadnet（mod 注册 id、externs、intersections、hatches、桥墩 piers）；Road 表；Lot 表；`addressesByRoad`；路口；导航锚点；导航边表；车行图和行人图；贯通线 |
| `world.map.structures` | 门计数器；Zone；Building（含 Floor、Component、Room）；门；门的持有者列表；Green（mod id+状态、名字、多边形、links、保留的圆含节点id、装饰物，读档不重跑Layout） |
| `world.map.vegetation` | mesh 路径表、全部 `TreeInstance`、`nextId` |
| `world.map.lamps` | 蓝图路径表、全部 `LampInstance`、`nextId` |

所有 `unordered_map` 都按 key 排序后写出，Zone 和 Building 按名字排序。这样同一份数据每次写出的字节完全一样。

### 关键设计

- **存结果，不存种子**。世界生成里有 `random_device`，还依赖 `unordered_map` 的遍历顺序，无法复现。所以这里把各类对象的字段原样写出。读档时按存档重建对象，**不调用任何 mod 的 `Layout`/`Distribute`/`LayoutTrees`**。
- **直接读写私有字段**。相关类都声明了 `friend class MapSaveCodec;`，包括：
  - `Node`、`Connection`、`Road`、`Lot`；
  - `Roadnet`、`Map`、`Zone`、`Building`；
  - `Floor` 以及 `Stair`、`Elevator`、`Ramp`、`Ceiling`、`Ground`、`Hatch`、`Corridor`、`Single`、`Row`；
  - `Room`、`Component`、`Door`、`ElevatorCabin`、`ElevatorFront`、`Lamp`、`Vegetation`。

  友元声明不改变类的布局。mod 基类没有改动。
- **指针换成编号**：
  - Road 和 Lot 按存档时建的表的下标引用。表里还记着每个对象的持有者（见下）。
  - 导航边（`Connection*`）按边表下标引用。行人图里同一条边被两个方向各引用一次，表里只存一份。
  - 导航锚点按 `Node::GetId()` 引用。锚点表由 `Map::navAnchorNodes` 和路网 externs 组成，和 `Map::FindPedestrianPath` 反查指针用的是同一个约定。
  - Zone 和 Building 按写出顺序的下标引用；Room 用 (building 下标, 房间下标) 引用；门按 `Map::allDoors` 的下标引用。
- **持有关系照原样重建**。读档后由谁 `delete` 每个对象，和新开局完全一致：

  | 对象 | 持有者 |
  |---|---|
  | `Roadnet::roads`、只被顶层 Lot 边界引用的独立 Road 拷贝 | `Roadnet` 析构时去重释放 |
  | 小路 | 持有那条 `PathRoadLink` 的 Lot |
  | 园区内部道路 | Zone |
  | 子块 | 父 Lot 的 `freeLots`（Lot 表按前序遍历写出） |
  | 门 | 各自所属的 Zone/Building/Room 的 `doorEntities` |

  有一个例外：自适应占位用过的"游离"子块。新开局时它没有持有者，一直泄漏；读档后改由 `Map::orphanLots` 持有。
- **读档失败全部释放**(2026-11-29)：`Load` 用局部 guard 持有新建的 `Map`，成功才 release。失败(返回 false 或抛异常)时先调 `DiscardUnowned` 补删还没挂上持有者的对象，再析构 Map：
  - 园区/建筑读完最后一个字段才登记进 `map.zones/buildings`，中途失败的那一个只在 `LoadTables` 里；
  - 门建出来先进 `allDoors`，读到持有者列表才挂到 Zone/Building/Room；
  - 道路的持有者(上表)在读 Lot 和园区时才连上；
  - 导航边表先读，车行图/行人图后读，不在图里的边 `~Map()` 不删。

  其余对象(Lot、锚点、路口、Room、电梯轿厢/门口、车位、Green)建出来就挂到持有者上，随 Map 析构。总说明见 `Core/common/save.md`"读档失败的回收"。
- **mod 实例重新创建**。每个 Zone/Building/Room/Component 用存档里记的注册 id（不是 `GetType()`）调用 `Factory::Create*`，再调用 `LoadState` 恢复 mod 自己的私有数据。mod 的公共声明式字段（`floors`、`cabins`、`walls`……）在读档后是空的。所以 UE 和 Core 运行时只能读包装类在生成时拷下来的快照：
  - `Building::GetFloorSpec`、`GetElevators`、`GetStationMod`；
  - `Zone::GetWalls`、`GetGates`；
  - `Room` 的属性、家具(`Room::furniture`，写在`wallStyles`之后，没升版本号，旧存档不兼容；`mod->furniture`读档后为空，运行时只读`Room::GetFurniture()`)。

  **以后新增"运行时要读的 mod 公共字段"时，也必须在包装类里拷一份快照，并加进这里的存档。**
- **不从 Core 往 mod 的容器里写数据**。Core 和 mod DLL 的分配器不同（见 CONVENTIONS §4），所以 Core 不能写 mod 自己的 `std::vector` 等容器。这也是用快照而不是"把字段写回 mod"的原因。
- **门**：
  - 读档时用原来的 `Door` 构造函数重建，所以会和新开局一样按 spec 创建 Script。
  - 恢复 `access` 和按人登记的门禁例外 `registrations`。
  - `options`（剧情脚本加的交互选项）：读档会跳过 game_start 广播，所以按存档恢复。
  - Script 自身的状态由 `story/script` 恢复（键 `door:<门id>`）。
- **电梯**：每个 Building 按台存电梯：轿厢（spec 下标、交互名、所在楼层/Z、行程状态、`options`），后面跟同一台电梯门口的交互名和
  `options`。读档用 `ElevatorCabin`/`ElevatorFront` 构造函数按 `Building::GetElevators` 快照里的 spec 重建（各自创建 Script）并互相关联，
  再覆盖运行状态；`options` 同门，按存档恢复；Script 状态由 `story/script` 恢复（键 `elevator_cabin:<交互名>`/`elevator_front:<交互名>`）。
- **`Node::count`**。读档时每构造一个 Node 都会让计数器多加一，所以最后精确设回存档值。新开局之后新建的 Node 会从存档时的编号继续往后编，再存一次档时这个字段也和原存档一致。mod DLL 里各自的那份 `Node::count` 不受影响：读档不会再跑 roadnet mod。
- **布局模板不再需要**。Floor 的全部内容（楼梯、走廊、房间格子……）原样写进存档，读档不重新读 `.layout` 文件。manifest 里的 layouts 列表和读档前的资源检查保留，名字来自 `Building::GetFloorSpecs` 快照。

### 为什么地图和建筑一起恢复

生成 Zone/Building 时会改动路网和地形：
- 在道路上开出入口（`Road::openings`）；
- 切割 Lot 的空闲空间、生成小路；
- 把贯通线断开再接入建筑（`BreakThroughLine`）；
- 往地形上挖洞（hatches）。

存档时这些改动都已经做过了。如果只恢复地图、再在上面重新生成建筑，这些改动会叠加第二次。所以地图域整体按存档恢复。人口、社会、产业、交通、剧情、玩家各有自己的存档段（见 `common/save.md`），读档时在恢复出来的地图上按各自存档还原，通过 `SaveRefs`（`common/save.h`）引用 Room/Component。

### 往返一致性

UE 控制台命令 `Forever.SaveRoundTrip`：当前地图写段 → 读回成一张新 Map → 再写段，逐段比较字节。全部一致说明没有漏存的字段。只比较地图段，因为 manifest 里的计数器会因为读档新建 mod 而变化。

### 房间direction语义
`Room::direction`是"建筑局部坐标系下的房间朝向(正面)"，随 Room 原样存档，`Room::LocalToBuildingLocal`等直接读取。

### Building段：外部连接点

`scriptMilestones`之后、`floors`之前：`U32 count`+每项`I32 锚点id`（`Building::outsideNodes`，没登记进锚点表的丢掉），读档用`LoadTables::AnchorAt`。未加版本号，旧存档读不了。

### 六面材质
每层的地板、天花板，以及 Stair/Elevator/Ramp/Corridor/Single/Row 和 Room 的每面墙，各存六个面的材质。材质路径先写成一张表，面上只存表里的序号（`SurfaceWriter/SurfaceReader`，每层一张、每间房一张），相同样式不重复写。标签不存：读档后不再需要。没升存档版本号，旧存档读不了。

装饰（建筑和园区）多存一个 `outdoor` 标记。

Building 在 `floorHeights` 之后存一个字符串 `gapMaterialPath`（楼体空隙填充材质，没升存档版本号）。原来排在它前面的 `lodMaterialPath` 已经删掉（没有任何读取方），同样没升版本号，旧存档读不了。

- `Road`在`unit`之后多存`sidewalkFreeMesh[0]`、`sidewalkFreeMesh[1]`两个字符串（去掉某侧人行道的开口资产，见`geometry.md`），旧存档不兼容（按约定未升版本）。

### 车位

房间段写车位列表：每个车位存几何(centerX/Y、halfWidth/Depth)、direction、categories、`offRoad`(`U8`，排在categories之后；加它时没升版本号，旧存档读不了)、导航节点id；
占用(`reservedBy`/`parkedVehicle`)不存，读档时由`traffic`按车辆的`parkState`/`parkingSlotIndex`重建。楼层段有`parkings`矩形列表。

## 边界路跨多段(2026-12-21)

地块/建筑/园区的每条边只登记一条边界路，但新版 MapEditor 允许一条边由几段首尾相连、共线的直路组成(中间隔着路网节点，比如对面有岔路的 T 口)，只登记其中一段。以前只有小路接入处理了这种情况(`FlushPendingPathRoadLinks` 按端点位置重选宿主)；建筑/园区/车站接路直接用登记的那条路做投影，点正对着另一段时投影被夹到登记路的端点上，入口、路缘开口、行道树路灯避让全落在路口边上。

地块的边也可以只占登记那条路的一部分(角点落在路的中间，路在边的两头继续延伸)：接路点都在登记路的范围内，下面的函数直接返回 host，不需要特殊处理；读入地块(`roadnet_file`、`Lot::SetPosition`)只看四个角点的坐标，不要求角点是路的端点。CoreTest 的 frontage 套件里有一块这样的地。

`Map::ResolveFrontageRoad(host, px, py)`：点沿 host 方向的投影落在 host 范围之外时，在路网里找和 host 共线(两端离 host 所在直线不超过 0.1)、同高、范围盖住这个投影的直路，返回它；找不到或 host 本来就对就返回 host；host 是曲线时不处理。用在：
- `MergeBuildingNavigation`：每个室外接路点、每个标记的出入口各自解析，`pendingBuildingRoadAccess` 里记的是解析后的路(后面的开口、清路边、拆除时的 `RemoveOpening` 都跟着这条路)；
- `ConnectZoneAccessPoint`：园区的每个出入口；
- `Station::EnsureRoadLink`：挂在建筑上的站的停靠位。

不改 `Lot/Zone/Building` 的 `boundaryRoads` 存储、存档格式和 mod 接口：地址(`AllocateAddress`)仍然只登记在那一段路的名下，mod 的 `Layout` 拿到的也仍是那一条。

## 预设名(2026-12-21)

`presetNameOfBuilding`(预设落地成功的建筑 → 预设的显示名，没起名的不登记，不存档)，`GetPresetNameOfBuilding`。`Traffic::InitStations` 用它给挂在建筑上的站设显示名(站点显示名自己存档)。

## 存档：路口红绿灯开关(2026-12-21)

路网段里每个 Intersection 的节点后面多一个字节(1=有灯，0=路网把灯关了)。读档不重跑 roadnet mod，不存会丢。没升段版本，之前的存档读不了。
