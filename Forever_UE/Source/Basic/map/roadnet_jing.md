# roadnet_jing.h / roadnet_jing.cpp

## 职责

`JingRoadnet`(`roadnet_jing`)：井字路网生成器。

## 关键设计

- **`--length N`构造参数**(config.json里`"roadnet_jing --length 3"`)：每个臂向外最多伸出N个lot，紧邻中心的象限lot算第1个，N=0则只剩中心lot；N<0或不填=不限制(原行为)。只限制lot，放射路本身仍铺到地图边界的`extern`。
- **非中心lot的分区类型按1:1:1随机分配**：井字中心lot固定`AREA_TEST`(测试分区)；其余所有lot(4个紧邻中心的臂lot+4条放射臂细分出来的外圈lot，每次细分独立随机)调用
  文件内匿名namespace的`RandomHighDensityArea()`，从`{AREA_RESIDENCE_HIGH,
  AREA_COMMERCE_HIGH, AREA_INDUSTRY_HIGH}`等权重随机选一个(每个lot独立掷骰子，不保证
  整张地图恰好1:1:1均分)。各建筑靠`GetPower(AREA_TYPE)`按分区类型竞争lot，所以同一张地图上
  才会出现住宅、商业、工业多种建筑。
- **放射臂上没有Intersection，Road在"格点"处用普通Node断开**：`buildArm`沿臂每
  `ARM_SAMPLE_STEP=1`单位(10m)采样一次地形，每`ARM_SAMPLES_PER_CELL=32`个采样点(32单位=320m)
  是一个lot格子边长，这些"格点"(lot角点)、隧道出入口P/Q、抬升山路的每个采样点都只是普通`Node`，
  不进`intersections`。
  `RoadJunction::Build`的setback裁剪只对`Intersection`生效，所以相邻两段Road在这些点首尾直接
  相接，没有路口造成的mesh空缺；lot的边界Road仍然靠两端Node id精确匹配(`makeBoundaryRoad`)。
  **extern是臂所在直线与地图边界矩形的交点**(从角点沿臂方向的射线求出射点)，不是最后一个
  采样点；最后一个采样点至少离extern 1个采样步(1单位)，免得最后一段Road退化。extern的Z由最后一段
  是否抬升决定，还要看边界内最后一格的实际高程，不能写死0。
- **放射臂分两遍，每座山单独决定过山方式**：第一遍沿臂采样，只记录每个采样点的地形类型、地面高度和
  水面(`getHeight`/`getWater`)。山体按实际高程判断：高处且不可建设的地形(包括山里的高河段，河道虽然会把
  地形名改成`terrain_river`，但水面仍在基准面以上)连续成段；真正回到基准地面的谷地仍分成两段。相邻采样点
  按实际地面/水面高度的坡度全都不超过`MOUNTAIN_MAX_SLOPE`(0.5)，或者山后面是基准高度的水面，这座山就
  **抬升**，否则**挖隧道**。不能只按`terrain_mountain`认山，否则河段会按0高度漏处理；每座山打一行
  `Log: Roadnet ...`日志(采样范围、最大坡度、是否连海、做法)。第二遍按结果建节点铺路。
- **抬升**：山里每个采样点建节点，Z=该点实际可通行表面高度(地面/河面取高者，不能取更低的河床)，山脚前后各多一个采样点
  (Z=0)作过渡；有一端Z>0的路段在`addRoad`里调`AddTerrainFit(&roads.back(), 0, 1, GetTotalWidth(),
  TERRAIN_FIT_FALLOFF)`，让宿主(`Map::ApplyTerrainFits`)把路面下和路边的地形高度贴到路面高度上(路面比山
  高就填、比山低就切，机制见`Core/map/map.md`"地形贴合")，`TERRAIN_FIT_FALLOFF`=1.5单位是路面边缘向外
  渐变回原地形的距离。路面竖向曲线：`addControls`的控制点Z按节点坡度给(`startSlope/endSlope`)，节点坡度
  取前后相邻节点连线的坡度(Catmull-Rom)，地面节点和隧道节点坡度取0(上山的坡从山脚开始、起始导数不
  小于0)，每段两端坡度再夹到单调范围(与高度差同号、不超过3倍平均坡度，Fritsch-Carlson条件)，曲线不会冲出
  两端高度；两端等高且坡度0的路段不加控制点，直线。行道树照常种在抬升的山路两侧。
- **隧道**（陡的山、且后面不是海）：路面保持0，从山底下钻过去。隧道口（地面↔隧道的引道+下坡）整个做在
  山外面的平地上：入口隧道节点`tIn`是进山前的最后一个采样点，地面端`p`在它前面`rampSamples`格
  （`TUNNEL_HATCH_LENGTH`=8单位=80m）；出口隧道节点`tOut`是出山后的第一个采样点，地面端`q`在它后面
  `rampSamples`格——进山之前就已经下到隧道高度，出山之后才开始爬回地面。隧道内（`tIn`到`tOut`）的格点
  `z=TUNNEL_HEIGHT=-1.f`(相对平坦Z=0基准往下10m)，`p`/`q`和其余格点`z=0`；`p`到`tIn`、`tOut`到`q`之间的
  格点去掉（只有一段完整的80m过渡，那里离山不到80m也铺不了lot）。山前/山后的平地（`p..tIn`、
  `tOut..q`必须全是`plain`或可建设的格子）不够`rampSamples+1`格，或者隧道口和上一个隧道的口重叠，就放不下
  隧道口，这座山改成抬升（日志里写原因）；不再有"隧道穿过水面"、"一直延伸到extern"的情况。地面端`p`
  必须严格在起始路口之后(`p>0`)，否则入口引道会压在路口上并生成k=0的重复节点/零长度路段，路口方向和
  车道锚点都会错；放不下时同样退化成抬升。隧道口
  斜坡段额外调`AddTunnelHatch(&roads.back(), 0.f, 1.f, roads.back().GetTotalWidth())`挖开地形(同时让UE层给洞的
  两条长边加侧壁)，否则隧道段会被
  山体实心地形完全挡住看不见；消费方`ForeverTerrainFrameworkComponent::BuildLevel`的挖洞条件是
  "这个格子有hatch(不论地形类型，不只认`construction`)"，见该文件`.md`。挖洞宽度直接取`roads.back().GetTotalWidth()`，
  跟着这条路实际配好的车道宽度走，不用固定常量。
- **隧道内路面用`_t`资产**：两端Z都<0的路段（以及三段拆分里的第三段平路）的mesh路径在`default_x_x_x`后加`_t`后缀（`meshPathFor(..., tunnel=true)`，如`default_1_0_1_1_0_1_t`），隧道口的引道和下坡仍用普通资产。
- **lot格点按采样序号对齐**：每条臂的格点用`map<采样序号, Node>`保存，不按数组下标配对。隧道过渡会删掉
  一些格点，两臂的`vector`下标会错位；lot构造只用同一采样序号(32的整数倍)的四角，缺任一格就停在这个方向，
  不拿下一格外推。非法矩形(如构造throw `DataException`)只警告跳过该lot，不中止整局生成。
- **`addRoad`的地面↔隧道过渡拆成三段Connection**：①`groundNode→flatNode`(长
  `TUNNEL_FLAT_APPROACH_LENGTH=1.5`，两端Z相同，`addControls`在两端Z相同时产出的曲线严格
  保持水平)；②`flatNode→splitNode`(真正的S形下坡)；③`splitNode→隧道`(两端同高，不需要
  控制点)。水平引道①的作用是保证`RoadJunction::Build`按`setback`裁掉的那一截必然落在水平
  段以内，不会裁到下坡曲线已经降高的位置，否则路口mesh和裁剪边界处曲线高度会不一致。
  `TUNNEL_FLAT_APPROACH_LENGTH`只需大于`setback`即可，不需要精确相等。两段hatch(引道段+
  下坡段)首尾相接，合起来覆盖范围和未拆分前一致。隧道节点离地面端不超过
  `TUNNEL_HATCH_LENGTH`(8单位)时没有"下坡后再接平路"的空间，下坡直接以隧道节点收尾，不产生
  splitNode和第三段(避免零长Road)。
  - **`flatNode`/`splitNode`不登记进`intersections`**——它们是几何过渡点，不是真正的路口，
    `RoadJunction::Build`按`setback`裁剪+摆水平路口平面的逻辑不适用于这两个点(尤其
    `splitNode`正好卡在下坡曲线中间)。为了不让导航贯通线在这两个点断开，
    `Map::InitRoadnet()`的`resolveAnchor`专门加了一个"既不是`RoadJunction`也不是`extern`"
    的兜底分支：按端点切线的右手垂线方向+真实车道宽度现算每条车道/人行道各自的锚点(和
    `RoadJunction::Build`同一套横向偏移换算，只是不产生`setback`/路口平面)，按
    (端点id,车行/行人,side,laneIndex)缓存，前后两段`Road`在这个端点各自解析出同一个
    `Node*`，贯通线因此天然接上。详见`Source/Core/map/map.md`"导航图"一节。
- **`addControls`按端点各自的`Z`和坡度取控制点高度**(`c1.z=n1.Z+startSlope*L/3`、
  `c2.z=n2.Z-endSlope*L/3`)，坡度默认0，两端Z相同时效果和固定`0.f`一样，两端Z不同时(隧道过渡段、
  抬升的山路)能画出平滑升降的曲线。
- **车道配置按左右两侧车道数参数化**：`configureLanesEx(road, leftV, leftP, leftPd, rightV, rightP, rightPd)`按六个数量分别调`AddVehicleLane`/`AddParkingLane`/`AddPedestrianLane`(每条宽`LANE_WIDTH=0.5`)。`addRoad`默认`(1,0,1,1,0,1)`(两侧对称、车行道每方向1条、不设停车道、人行道每侧1条)，当前井字最中间四条"中山×路"和所有放射臂都用这一套，参数化接口保留给不对称/单行配置(验证车道居中见`roadnet.md`"车道居中"、单行道开口见`map.md`"单行道开口")。left/right对应`Road`的side0/side1(side0=右手边，整个代码库一致)。
- **`Lot`的margin从临街`Road`自己的车道宽度直接算**：`roadMargin(road)`返回
  `road.GetTotalWidth() * 0.5f`，不需要关心lot落在road哪一侧("车道居中"改造后，连线是
  整条车道横断面的几何中心，两侧最外缘到连线的距离永远相等)。边界Road先落地成局部指针
  (`Road* boundary2 = makeBoundaryRoad(...)`)算完margin后再传进`unordered_map`。margin
  数组里`0.0f`的位置表示那条边不是真正临街的道路，而是相邻lot之间的内部分界线，不需要让出
  道路宽度。
- **`makeBoundaryRoad`在`roads`里按名字+两端`Node`id查找已存在的真实`Road&`，返回其地址**，
  不新构造独立对象(独立对象即使配置一样也是另一个C++对象，改它不影响`roads`里的真实路段，
  会导致"小路接到大路上加开口画不出来")。调用时必须保证`roads`不会再增长，否则取到的地址
  会被之后的`vector`扩容废掉。
  - **找不到匹配时返回`nullptr`，调用方必须直接放弃这块lot**(不铺Zone/Building)——不要为
    了保住一小块贴着隧道口的地皮而构造一个假边界，隧道里也不应该摆建筑。象限lot用
    `if (boundary&&boundary)`包住`lots.emplace_back`；细分循环里用`break`：这块lot被取消后这条
    放射臂方向后面也不再放任何lot(路本身仍继续铺到extern)，和`isLotFullyConstruction`不通过
    时的语义一致。
- **道路3D资产命名规则按车道数编码**：`meshPathFor`拼出
  `default_左车行_左停车_左人行_右车行_右停车_右人行`(六个数字，和`configureLanesEx`的
  六个参数一一对应)，比如默认对称配置对应`default_1_0_1_1_0_1`，单行配置如左0右2对应`default_0_0_1_2_0_1`，对应资产在`Content/Asset/Roadnet/Unit/Mesh/`按这套命名放好(`Tools/Internal/RoadUnit`生成)。
  `meshUnit`固定`0.5f`不随配置变化(假设所有变体资产按同一个物理长度制作，是美术资产层面
  的约定)。
- **`lots`的`emplace_back`里margin的`{...}`必须显式写成`vector<float>{...}`**，不能用裸
  花括号列表——`emplace_back`是模板参数转发，裸花括号在这种上下文推导不出类型，编译不过。
- **放lot之前必须整块扫描地形，不能只抽样四个角**：`isLotFullyConstruction(nw,ne,se,sw)`
  先按四个角算出lot的坐标范围(可能是旋转过的，因为整套井字路网带一个随机`theta`旋转角)，
  对范围内每个element用`isPointInQuad`(凸四边形叉积法，四条边同号即在内部)判断是不是真的
  落在这个lot内部，是的话就要求`isConstruction(x,y)`，只要有一个不是就整块
  lot放弃(`break`/跳过，不`emplace_back`)。严格只认可建设标记，不认`"plain"`——
  可建设标记是`Map::InitTerrains`"周围3x3高度一致"规则标出来的(不保证在z=0，所以代码里用`isGround`：
  `isConstruction`再加`getHeight`≈0，本路网只在z=0的地面上建)
  (见`Source/Core/map/map.md`)，没被标记的那一圈格子，本质就是贴着mountain/river/
  ocean这类不规则地形的边缘地带。只抽样四个角会漏判——四个角都在可建设区内，lot中间却可能横穿一条贴着山体边缘的
  窄长plain地带，那种地方实际地形不规则，不适合铺建筑用地。所有9处`lots.emplace_back`
  调用都经过这个检查：井字中心+4个象限lot是直接`if`包住，4条放射臂
  的细分循环是检查不通过就`break`(停止沿这条臂继续往外细分)。
- **行道树(`JingRoadnet::LayoutTrees`)**——地图全部生成完之后才调用，遍历Core
  传进来的大路(跳过小路；只放在平地和贴合地形(抬升山路)的路上——隧道口挖洞段和隧道内的段不放，和编辑器路网"只有ground/hug默认有树灯"一致；由`plantable`(和`roads`并行，建路时记)决定)，对每一侧有人行道的种一排：横向偏移沿用`Map::ComputeLaneAnchorPosition`的约定
  (`perp0=(-dy,dx)`、`shift=(side0宽-side1宽)/2`)，从人行道内侧量起占人行道宽度的`TREE_SIDEWALK_RATIO`(0.25)处；间距`TREE_SPACING`(1格=10m)。mesh是`TREE_MESH_PATH`(杨树大树`SM_Tree_Poplar_L`，高10.5米，见`plant_style.md`)，
  scale=`TREE_SCALE`(1，按原尺寸种)。纵向让出的距离不用定值，统一规则是"缺口边缘之外再留半个间距"：
  - 端点是Intersection(按`this->intersections`的id判断，Core深拷贝保留id)：缺口=路口收缩距离，
    和`RoadJunction::Build`同一个定义(该路口所有连接大路`GetTotalWidth()`最大值的一半)，即这条
    路可见路面开始的位置；
  - 端点是普通Node(lot角格点、地图边缘残端)：道路连续，缺口=0，相邻两段拼起来正好一个完整
    间距，树不断也不重复；
  - 开口(`Road::GetOpenings`，只有小路接口和建筑/园区出入口两种来源)：缺口=开口自己的`width`，
    中心两侧各`width/2`，两侧人行道都去(小路开口没有可靠的side信息)。
  剩下连续的几棵合成一条`AddTreeLine`。河面和隧道口挖洞格子仍由Core的`Map::CanPlaceTree`跳过(程序化路网`filterRoadPlants`保持默认true)。
- **路灯(`JingRoadnet::LayoutLamps`)**——和行道树共用私有的`LayoutRows(hostRoads, spacing,
  sidewalkRatio, emit)`（路口收缩距离、开口避让、每侧偏移都在这里，`emit`每次收到一段连续位置：side、起止点、盏数、沿路方向角）。
  灯行放在行道树**外侧**：`LAMP_SIDEWALK_RATIO`(0.9，树是0.25)，间距`LAMP_SPACING`(1.5格=15m)，蓝图路径`LAMP_BLUEPRINT_PATH`
  (`/Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp.BP_StreetLamp_C`)。朝向=沿路方向角 + (side0:-90 / side1:+90) +
  `LAMP_YAW_OFFSET`，所以两排自然差180度，两排都朝向路面；`LAMP_YAW_OFFSET`统一补偿蓝图里灯臂的初始朝向。
- **路口缩进(`AssignJunctionSetbacks`，`DistributeRoadnet`最后调用)**：所有路的车道配好之后，对每个Intersection的每条连接路，分别看它和左侧、右侧相邻路的夹角theta：
  theta<=直角时精确算缩进=`(对方半宽 + 本路半宽*cos(theta)) / sin(theta)`(本路和对方朝向对方那侧的路缘线交点沿本路中线的距离)；theta>直角时缩进=对方半宽；
  theta>=平角(减容差约3°)的那一侧没有重叠，不缩进。每条路取两侧缩进的较大值，再按0.45倍路长封顶，用`Road::SetSetback(isStart, value)`写进Road，
  Core的`RoadJunction::Build`和行道树/路灯`LayoutRows`都读它。只连两条路的路口同一套规则，但平角容差放宽到5°(夹角>=175°不缩进)，其余按标准路口算。`roadnet_checkboard.cpp`、`roadnet_file.cpp`有拷贝，改一边要同步。

## 依赖关系

- 依赖：`map/roadnet_mod.h`(`RoadnetMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(`GetModRoadnets`/`RegisterModRoadnets`/
  `FinishModRoadnets`导出符号，注册`JingRoadnet`)。

## 补充说明
- **开口用的无人行道资产**：`addRoad`（以及`roadnet_checkboard`的同名lambda）建路后调`Road::SetSidewalkFreeMesh`：某侧有人行道就配“该侧人行数为0、其余不变”的资产。资产名左三位=side0、右三位=side1，所以side0版是名字里左人行为0的文件（如`default_1_0_1_1_0_1`的side0版是`default_1_0_0_1_0_1`），side1版是右人行为0的文件（`default_1_0_1_1_0_0`）；资产几何上side0=本地+Y(沿路方向的右手边)，命名要和几何一致，隧道内路段不配。资产在`Content/Asset/Roadnet/Unit/Mesh/`，原点在各自横断面中心，渲染端自己补偿偏移，见`ForeverRoadnetFrameworkComponent.md`。
- 隧道端(第二段hatch的t2端)传`endWallBottom=隧道端路面高度+TUNNEL_ROOF_CLEARANCE`(1=10m，资产房顶)加端墙，jing/checkboard/火车(route_train)/file(mouth，由编辑器写的wallFrom/wallTo决定)同理。
两条路的路口(拐角)的缩进见roadnet_file.md"两条路的路口"一条，jing/checkboard同一份逻辑。
