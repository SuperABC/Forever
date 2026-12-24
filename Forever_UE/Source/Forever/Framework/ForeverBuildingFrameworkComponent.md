# ForeverBuildingFrameworkComponent.h / .cpp

## 职责

这个组件**不持有任何per-building的渲染状态或组件**。真正的楼体footprint/楼层/LOD渲染/
电梯轿厢逻辑全部在`Source/Forever/Element/BuildingElement.h/.cpp`
（`ABuildingElement`）——`GenerateBuildings(Map* inMap)`遍历`map->GetBuildings()`
（`unordered_map<string,Building*>`，寻址用，见`Source/Core/map/map.md`"寻址"一节，遍历用
结构化绑定），给每栋building各`SpawnActor`一个专属的`ABuildingElement`并调用`Init()`——
Element自己同步建好远处灰色cube作为基线状态，之后的LOD状态机、近/远处组件创建销毁、电梯
轿厢动画全部由Element自己的`Tick`驱动。**独立建筑和园区内部建筑一视同仁**——不区分
`building->GetParentZone()`是否为空，统一走同一套楼体footprint/楼层/LOD渲染。

这个组件保留的职责：
1. 集中加载/缓存全地图共用的默认资产（`cubeMesh`/`defaultStairMesh`/`defaultRampMesh`/
   `defaultCabinMesh`/`defaultWallMaterial`等，构造函数`ConstructorHelpers`加载，
   `ResolveMaterial`/`ResolveMesh`按软路径缓存），Element通过公开的`Get*`/`Resolve*`方法
   拿这些——按软路径缓存的东西不适合每个Element各自维护一份，会互相拿不到对方缓存的结果。
2. 通过`TryConsumeLodOpBudget()`给所有Element提供一个全局共享的"每帧最多处理几条LOD操作"
   预算，避免大量building同时穿越距离阈值时所有Element在同一帧一起疯狂建组件（见下面
   "LOD切换"一节）。

**为什么是每栋building一个专属Actor，不是全地图共用一个owner**：UE的物理引擎对"同一个
Actor根组件下挂大量Static简单碰撞子组件"会做"焊接"（weld），焊接开销随这个owner身上已有
组件总数线性增长——如果全地图所有building的近处LOD组件共用一个owner，就是所有building
互相拖累，地图越大/玩家探索得越久，新建一层楼越卡（见下面"性能"一节）。
拆成每栋building专属Actor之后，这个爆炸范围被关进了"单栋楼自己的组件数"（几百到几千），
不会波及其它building。

近处LOD不是"填满楼体子矩形的一个扁cube"，而是`Building`真正的楼层内部结构——走廊、房间
隔墙、门/窗洞缺口（门/窗都只是纯几何缺口，没有窗户网格——窗户资产有问题，已删掉窗户网格
显示）、楼梯/坡道实体、电梯井墙体、地板/天花板两层独立薄slab，数据全部来自
`Source/Core/map/building.h`的`Floor`/`Room`（`Building::GetFloor(level)`/`GetRooms()`），
几何生成逻辑照抄老工程`ABuildingBase::ConstructBuilding`/`ConstructQuad`。以下几节描述的是
算法本身；承载这些算法的代码在`ABuildingElement`里。

- **0层且没有自定义模型的建筑不生成Element**——`GenerateBuildings`跳过
  `GetBasementCount()+GetLayerCount()==0`且`GetDecorations()`为空的building(例如只有植被的建筑；公园现在是绿化区`Green`，不再是建筑)；0层但有自定义模型的照常生成，模型靠Element的近处LOD加载，
  Element自己跳过外壳和进出触发盒，见`BuildingElement.md`"自定义模型"一节。

## 两级LOD

- **外壳（常驻）**：整栋楼所有楼层的墙/地板/天花板(含楼梯/坡道/电梯井道的墙、一楼回形缝)，
  世界生成完后每栋由`BuildShell`一次建完(不按层)，走`TryConsumeShellBudget`(`maxShellOpsPerTick`，
  默认每帧8栋)，之后永远不拆。远/近两个LOD都有它。
- **近处（`ELod::Near`）**：外壳之上再加楼梯/坡道网格(按层、只排有楼梯坡道的层)、电梯轿厢、
  自定义模型；门由门框架组件按距离另行流式加载。离开近处只销毁这些，外壳不动。
- **远处（`ELod::Far`）**：只有外壳(没有"整栋一个灰box"的远景替身)。
- **切换距离，两个阈值形成迟滞区间**：`lodNearEnterDistance`（默认16，远→近的触发距离）/
  `lodFarExitDistance`（默认32，近→远的触发距离），都是`UPROPERTY(EditDefaultsOnly)`，
  地图单位。近→远的阈值故意比远→近的大——已经精细化的building要离得更远才会退回只有外壳，
  防止玩家在临界距离附近小范围来回走动时反复Near/Far抖动式切换（每次切换都要建/删楼梯/电梯/模型
  的组件，抖动会反复触发下面"性能"一节的那类卡顿）。按viewer
  （`UGameplayStatics::GetPlayerPawn(GetWorld(),0)->GetActorLocation()/
  BUILDING_WORLD_SCALE`）到`building`的距离判定(`ABuildingElement::GetLodDistance`，2026-12-19改)：到楼中心的水平距离，
  加上viewer在楼的高度范围(最低层底~楼顶)以外的高度差×`kLodHeightWeight`(5，和市民/载具流式一样)。人在楼里时高度差是0；
  飞机在几百米高空时脚下的楼不会进近处(原来只算水平距离，飞过的楼都要全套建一遍)。
- **家具碰撞单独一档距离**(2026-12-19，用户定80米)：`furnitureCollisionEnterDistance`/`ExitDistance`(默认8/10地图单位)。近处的楼家具都显示(只画不碰)，
  只有这么近的楼才建家具的组合碰撞体(`UCompoundCollisionComponent`，按层每层一条操作)。

## 外壳：全城合并的ISM，楼梯/坡道/电梯轿厢仍是独立组件

墙体分段/地板slab/天花板slab(外壳)不再每栋楼各建ISM，而是由框架组件按(格子, 材质)合并成全城共享的
`UInstancedStaticMeshComponent`：
- `ABuildingElement::AddCubeInstance/AddWallInstance` 只调 `QueueShellCube/QueueShellWall`，把 transform、
  建筑朝向和楼体原点(`FShellFrame`，5 个数)、材质(或六面材质组合 `FBoxMaterialKey`)暂存进对应 `FShellPool`(`shellCubePools`/`shellBoxPools`)。
- 格子 = 建筑中心的地图坐标按 `shellCellSize`(默认64地图单位)取整；`<=0` 表示全城一个格子。
- 六面材质的盒子只是朝向不同(东墙和西墙)时算同一组：`QueueShellBox` 取四种 90° 转法里排最前的当组名，实例跟着转、长宽对调。贴图按世界坐标铺，转网格不影响花纹。
- `GenerateBuildings` 里每个有楼层的建筑 `RegisterShellBuilding()`，每栋 `BuildShell` 完成后 `NotifyShellBuilt()`；
  全部建完时 `FlushShellInstances()` 对每个池一次 `AddInstances(pending,false,true)` 并写入 `PerInstanceSMCustomData`，
  之后外壳永远不再增删(LOD不动它)，日志 `Building shell merged: ...`。一次性提交会在开局（时间冻结期间）有一次较长的卡顿。
- 距离剔除：每个ISM组件`SetCullDistance(shellCullDistance*1000)`(默认0=不剔除；设正数才生效)，由引擎渲染时按视点到包围球的距离判断，超过就不画(含阴影)；碰撞不受影响。**要求Cube/Box两个网格关掉Nanite**(Nanite不理会图元最大绘制距离，开着时实测不生效；改用`SetVisibility`手动隐藏会重建渲染代理，实测明显更卡)。Cube仍开Nanite时提交日志会警告。**实测结论(2026-11-18)：关Nanite+距离剔除，性能比开Nanite画全图更差，所以默认关闭剔除、网格保持Nanite。**
- 阴影：池只在玩家水平距离到其格子矩形 ≤ `shellShadowDistance`(默认64地图单位，独立于近处LOD阈值)时投射阴影，`TickComponent` 每0.25秒 `UpdateShellShadows()`。
- **外壳ISM只画不碰**(2026-12-19)：碰撞是每栋楼一个组合碰撞体(`UCompoundCollisionComponent`，见`Element/CompoundCollisionComponent.md`)。
  `QueueShellCube/Box/Prop`多带一个`collisionOwner`(建筑Element)，实例同时记进`shellCollisionQueues[owner]`；`FlushShellInstances`提交完ISM后`BuildShellCollision`
  给每栋楼建组合碰撞体，挂在它自己的根组件上，分三组：墙/楼板(`BlockAll`，纯阻挡、不产生重叠事件，和原来一样)，露天摆件、窗(都是`FurnitureCollision::ApplyBlockingResponse`)。
  窗单独一组(2026-12-22)、每个形状带"这栋楼的第几扇窗"的编号：打碎一扇窗时只删它的形状、重建它所在的那一包；提交完每扇窗登记给`UForeverWindowFrameworkComponent`(`QueueShellProp`的`windowBuilding/windowIndex`，见`ForeverWindowFrameworkComponent.md`)。
  每组按`UCompoundCollisionComponent::BuildPacked`的规则打包(见`Element/CompoundCollisionComponent.md`"打包")：按层、层内按Z字形曲线排序，每个组合体最多32个形状(外壳不限水平跨度，10米上限只用于室内家具)。
  不能一栋楼一个：引擎的场景查询对一个物理体里的形状是逐个检查的，一整栋楼几千个盒子放进一个物理体时，楼里每次查询都要走几千遍(第一版就是这样，楼里游戏线程从约9ms涨到70~120ms)。
  也不能切太碎：每个组合体是一个组件加一个BodySetup，按8米格子切过一版，8万多个组合体平均3个盒子，UObject从8万涨到25万，省下的内存又被吃回去。
  碰撞是凸包或三角网的网格(mod的资产可能这样)放不进组合体，这种网格的外壳ISM保留自己的碰撞，和改之前一样。
  形状是网格资产自带的简单碰撞(外壳方块各1个盒子，窗1个盒子，摆件1~7个盒子/胶囊)按实例变换摆好，不需要烘焙，日志`Building shell collision: ...`。
  原来是外壳ISM自己带碰撞，每个实例一个物理体，全城约20万个，Chaos占1.18GB(OPTIMIZATION.md M1)；没有任何逻辑用到外壳ISM的命中实例编号。

楼梯/坡道这类有真实3D资产的元素，和电梯轿厢(`isMovable=true`每帧播动画)、门
(`ADoorElement`，单独的Actor)不纳入ISM，用`SpawnMesh`各自生成独立
`UStaticMeshComponent`（网格是边长100的单位方块，按layout矩形和层高非均匀缩放，见下面"每层网格"）——网格/材质/移动性各不相同、数量级
也小，继续走独立组件路径(`nearComponentsByFloor`现在只记录这部分)。

### 墙体开洞分段算法（`BuildWallsForElement`，照抄老工程`ConstructQuad`::`processFace`）

对`Corridor`/`Single`/`Row`（隐含4面都有墙）/`Stair`/`Elevator`/`Ramp`（按各自的
`GetWall(direction)`）的每一侧墙：把这一侧的门/窗开口（`WallHole`，沿墙方向ratio+offset）
按位置排序，在水平方向切分成若干段——没有开口就是1段整墙；有开口时，每个开口贡献最多3段
（开口前的墙段、开口上方过梁"仅当`y1>0`才有"、开口下方门槛/窗台"仅当开口没到地板才有"），
最后加一段trailing墙段。门/窗都只是缺口，不生成任何东西——窗户不摆网格，只保留开洞几何，
和门一样纯几何缺口；`FBuildingWallOpening`不区分门/窗，没有`isWindow`字段。墙体厚度固定
`BUILDING_WALL_THICKNESS`(0.01f，地图单位，照抄老工程写死值)。

**`y1`/`y2`是从天花板往下量的，不是从地板往上量**——完全照抄老工程`ConstructQuad::
processFace`的约定：`y1`是"开口顶到天花板"这段实心墙(过梁/门楣)的厚度，贴着天花板往下铺
（`if (y1>0)`才有）；`y2`是"开口底到天花板"的距离，`floorHeight-y2`才是"开口底到地板"这段
实心墙(门槛/窗台)的厚度，贴着地板往上铺（`if (floorHeight-y2>0)`才有）。两段的Z方向不能
搞反——门（`y1≈0`、`y2≈floorHeight`，开口几乎顶到天花板）如果把`y1`当成贴地板的门槛、
`floorHeight-y2`当成贴天花板的过梁，效果会和预期正好上下颠倒（对照老工程
`BuildingBase.cpp:400-404`：`op.y1>0`那段墙的Z中心是`center.Z + vertSpan/2 - op.y1/2`，
贴着天花板；`bH=vertSpan-op.y2`那段墙的Z中心是`center.Z - vertSpan/2 + bH/2`，贴着地板）。

### 楼层局部坐标 → 世界坐标（`ComputeWorldPosition`）

`Floor`/`Room`等Core对象的坐标都是"楼体局部坐标"（原点在`Building`楼体子矩形的左下角，未
旋转），和`Building::LocalToWorld`（Core侧，纯map单位）同一套约定，这里是它的UE世界单位
版本：先减去半楼体尺寸、加上`bodyOffsetX/Y`换算成"相对Building自身中心的局部偏移"，再按
`building.GetRotation()`旋转、加上`GetPosX/Y()*SCALE`得到世界坐标。

### 楼层Z范围

楼层底部Z用`Building::GetFloorBaseZ(level)`（Core侧现成方法，grade-相对、地图单位，不含
`BUILDING_HEIGHT_EPSILON`这个纯渲染层的"避免和地形共面z-fighting"偏移），渲染层自己加回
这个偏移换算世界Z——`basements`部分往地坪以下堆叠，地上部分从地坪往上堆叠，和远处LOD
`ComputeFullZRange`（最深地下室的底到最高楼层的顶）用同一套grade约定。

### 每层材质/网格解析

按`building->GetMod()->floors[level].assets`（`FloorAssetSpec`，`AssignFloor`时mod声明的）
解析这一层的`wallMaterial`/`floorMaterial`/`ceilingMaterial`（`ResolveMaterial`，留空用
组件默认，不分内外墙，统一一份默认墙体材质）+`stairMeshPath`/`rampMeshPath`
（`ResolveMesh`，留空用组件默认的`SM_Stair_Return_Residence_22`/`SM_Ramp_Concrete`(标准 100x100x100，`Tools/Internal/Props/fam_parts.py`生成；Basic的建筑用`building_style::ApplyParts`按种类和层高选，见`Basic/map/building_style.md`)）。地板/天花板两层独立薄slab
（`kSlabThickness=0.02f`地图单位，照抄老工程），贴地坪往上一点点/贴楼层顶往下一点点，中间
留一条窄缝，和相邻楼层的对应slab不共面。

楼梯/坡道网格摆放时`SpawnMesh`按`.layout`模板里`Stair`/`Ramp`实际声明的footprint尺寸
（X/Y）+整层高度`floorHeight`（Z）缩放，和`SpawnCube`同一套"资产包围盒是边长
`BUILDING_CUBE_MESH_SIZE`(100)的正方体"约定（缩放系数=目标世界尺寸/这个边长）——这样不管
换成哪个美术资产，只要包围盒统一按这个单位大小做，就能直接互相替换，不用改代码。

**楼梯/坡道网格的朝向除了building自身的世界旋转，还要叠加这个楼梯/坡道自己的局部
`direction`**（`ComputeDirectionalMeshTransform`）——照抄老工程`ABuildingBase::
ConstructBuilding`里`GetRotation(stair.GetDirection())`那段：`NORTH=0°`、`EAST=90°`、
`SOUTH=180°`、`WEST=270°`，`WEST`/`EAST`方向还要交换`sizeX`/`sizeY`（网格局部坐标系默认
按`NORTH`朝向对齐世界X/Y，旋转90°/270°之后局部X/Y和世界X/Y互换，缩放必须按局部轴给，不然
会被拉伸成错误的长宽比）。这段角度相对building自身世界旋转是局部附加旋转，必须显式和
`building->GetRotation()`相加才等价——漏加这一步的话所有building的楼梯/坡道网格会只贴
building自身的世界旋转，看起来永远朝同一个方向，和building实际朝哪条路无关。

### Room墙体不用`Floor::GetSingles()`/`GetRows()`

`Single`/`Row`是"模板槽位"，槽位数量/大小和实际生成的`Room`数量不是一一对应（`ArrangeRow`
会把一个row槽位切成好几个`Room`），而且门/窗/朝向在实例化时已经转移到`Room`身上（见
`Building::AssignRoom`/`ArrangeRow`）——渲染时改成遍历`building->GetRooms()`按
`GetLayer()==level`筛选，画每个真正`Room`自己的墙体（隐含4面都有墙）。

## LOD切换：每个Element自己的队列 + 框架组件的全局共享预算

`Init()`只建进出触发盒，外壳由`Tick`排`BuildShell`建，**近处专有几何(楼梯/坡道/轿厢/模型)不在Init建**——近处楼层完全交给`ABuildingElement`
自己的`Tick`按距离增量构建。每个Element自己就是渲染状态（`currentLod`/`transitionPending`/
`nearFloorCount`/`nearComponentsByFloor`都是Element的成员，不需要一个`TMap<Building*,
...>`去存"谁的状态是什么"——Element本身就对应一个building）。`ABuildingElement::Tick`
每帧：

1. **入队自己的队列**：跳过`transitionPending`为true的情况，按水平距离和`currentLod`比较
   决定要不要切换：
   - 开局一次：入队`BuildShell`(整栋楼所有楼层的墙/地板/天花板，远近都有、常驻不拆，走外壳预算`TryConsumeShellBudget`)。
   - 近→远（`currentLod==Near`且距离超过`GetLodFarExitDistance()`）：往`floorTierOpQueue`入队
     每层一条`DeleteFloorNear`(这层的房间检测盒、楼梯/坡道网格、家具碰撞)，最后一条`DeleteNearRest`(建筑检测盒、电梯、自定义模型、家具ISM)。
     拆除分帧(2026-12-19，原来整栋一条，高速路过时一帧拆上千个物理体)。外壳保留。
   - 家具碰撞(楼已经是近处)：进`GetFurnitureCollisionEnterDistance()`入队每层一条`BuildFurnitureCollision`、最后`FinishTransition`；
     出`GetFurnitureCollisionExitDistance()`入队每层一条`DeleteFurnitureCollision`、最后`FinishTransition`。也算转场(`IsLodSettled`等它)。
   - **取消**：远→近那一串还没建完(`bBuildingTowardNear`)玩家已经走出`GetLodFarExitDistance()`(高速路过)，清空队列，直接排拆除那一串；
     拆除的最后一条结束这次转场的计数。
   - 远→近（`currentLod==Far`且距离不超过`GetLodNearEnterDistance()`）：依次入队`BuildTriggers`、
     每个有楼梯/坡道/房间的楼层一条`BuildFloorExtras`、`BuildDecorations`(有自定义模型才排)、
     每个有家具的楼层一条`BuildRoomFurniture`(只画不碰)、这时已在家具碰撞距离内的话每层再一条`BuildFurnitureCollision`、`BuildElevatorCabins`、最后一条`FinishNear`。门不在这里排队：门由`ForeverDoorFrameworkComponent`独立流式加载（见`ForeverDoorFrameworkComponent.md`）。
   - 入队后立刻把`transitionPending`置`true`。
2. **drain自己的队列**：每次执行一条之前，先向框架组件的
   `TryConsumeLodOpBudget()`申请一份全局共享预算(2026-12-19起按时间算：这一帧第一条一定给，之后从第一条算起不超过`lodOpBudgetMs`(2毫秒)就继续给，
   冻结等近处细节时(开局/读档黑屏)放宽到`lodOpBudgetFrozenMs`(8毫秒)，每帧最多`maxLodOpsPerTick`(16)条；按`GFrameCounter`判断换帧，
   不依赖框架组件和各Element的Tick先后。原来固定每帧1条，不看那条有多贵)——申请失败（这一帧全地图的预算已经被其它building的Element用完）就先停手，下一帧再继续。**必须先判断
   自己的队列是否为空，再申请预算**，不能反过来：如果反过来，每一栋"这一帧其实无事可做"
   的building也会白白申请（并消耗）一份全局预算，挤占真正需要建楼层的building的份额。
   **只有序列的最后一条**（`DeleteNearRest`/`FinishNear`/`FinishTransition`）执行时才更新`currentLod`+
   清`transitionPending`，中间的操作只是建几何，不改状态。

这个设计的取舍：具体的LOD状态机/队列下放到每个Element自己身上（每个building的近/远状态、
当前排队的操作，天然就该是这栋楼自己的状态），但保留了框架组件作为"全局节流总闸"的角色——
如果完全不设共享预算、让每个Element各自决定自己的每帧处理量，大量building同时穿越距离
阈值时（比如玩家瞬移/沿着阈值边界走）依然会在同一帧集中爆发，回到"每次LOD切换都巨卡"的
老问题。

## 冻结世界直到LOD切换队列清空（`RequestFreezeUntilLodSettled`）

游戏刚开始/`ChangeControlChange`切换玩家控制权的那一刻，附近building的近处LOD（楼层/
房间细节）可能还没排队建完——玩家/市民会先掉到还没生成细节的地面上（物理碰撞体缺失），
等建筑加载完才落地，观感很差。`UForeverStoryFrameworkComponent::ApplyControlChange`
每次成功`Possess`之后都会调用一次`RequestFreezeUntilLodSettled()`：向`UForeverTimeDilationSubsystem`登记暂停请求
(`LodFreeze`)，整个世界的时间倍率归零（物理/
移动全部停摆，市民不会掉空），`TickComponent`每帧检查`pendingLodTransitionCount`是否
清零，清零后撤销这个请求(别的系统还有暂停请求时世界继续停着，见`ForeverTimeDilationSubsystem.md`)。

**开局的两段等待(2026-11-30)**：`IsWorldGenerationDone()`现在读`AForeverFrameworkActor::IsWorldGenerated()`(生成阶段走完)，
外壳从这时起建；`IsGameStarted()`读`IsInitialGenerationDone()`(进入"加载近处细节"，新游戏即game_start广播完)，`ABuildingElement`的近处LOD从这时起才做。
`IsShellSettled()`=旧的判定(生成完过2帧、没冻结、没有待处理转场)，FrameworkActor用它等"加载场景外壳"排空再执行主线剧情；
`IsLodSettled()`=`IsShellSettled()`且游戏开始后又过了2帧(`postGameStartFrames`)，"加载近处细节"和开局黑屏用它。
**帧数门槛**：各`ABuildingElement`的Tick可能排在本组件Tick之后才把LOD排进队列，所以解冻要求生成完后过了`kPostGenerationGateFrames`(2)帧(`postGenerationFrames`)，
游戏开始后(近处LOD从那时起才排队)同样要过2帧(`postGameStartFrames`)，免得剧情占有市民的冻结被提前解开。游戏进行中这两个计数早已过了门槛，运行时的占有/瞬移冻结行为不变。
见`ForeverFrameworkActor.md`"分阶段生成"。

这个机制之所以能生效，关键在于**时间倍率只缩放`Tick`函数收到的`DeltaTime`参数，不会
阻止`Tick`函数本身按正常帧率被调用**——`frameOpBudgetRemaining`的重置、
`ABuildingElement::Tick`里drain`floorTierOpQueue`的循环都不读
`DeltaTime`，所以"世界静止"期间LOD队列依然能照常按每帧预算排空，不会因为倍率归零而
卡死。门级操作此时仍然受全局优先级门槛约束——如果恰好有building在冻结期间还有楼层级
操作排队，门会继续等，但这不影响冻结判定本身（判定只看楼层是否就位，见下面
`pendingLodTransitionCount`）。`pendingLodTransitionCount`
是一个全局计数器，由`ABuildingElement`自己在`transitionPending`置`true`/`false`时同步
调用`NotifyLodTransitionStarted`/`NotifyLodTransitionFinished`维护——框架组件不需要反过来
遍历全地图所有`ABuildingElement`逐个查询各自的`transitionPending`，O(1)。

## EndPlay安全性

这个组件自己的`TickComponent`只重置`frameOpBudgetRemaining`，不解引用`map`拥有的任何
数据，但仍保留`EndPlay`置空`map`，和其它Framework组件的约定保持一致，防止以后有人往
`TickComponent`里加新逻辑时忘了这茬。

真正需要小心的是`ABuildingElement`（独立Actor，见`BuildingElement.md`），它的`Tick`每帧
都解引用自己的`building`成员。**关键点**：`ABuildingElement`和`AForeverFrameworkActor`是
两个不同的Actor，`AForeverFrameworkActor::EndPlay`里"先`delete map`、再`Super::EndPlay()`
触发自己组件的`EndPlay`"这套顺序保证，只对它自己的`ActorComponent`成立，不能假设对其它
独立Actor的`EndPlay`调用顺序也生效——UE在关卡卸载/PIE停止时对不同Actor的`EndPlay`调用
顺序不保证谁先谁后。`ABuildingElement`的安全性不依赖这个顺序：它只需要保证"自己的
`EndPlay`一跑完，自己的`Tick`就再也不会被调用"（UE对同一个Actor自身生命周期的基本保证，
和其它Actor的`EndPlay`顺序无关），所以`ABuildingElement::EndPlay`只需要把自己的
`building`置空就足够安全。

## 碰撞检测（Building进入/离开）

`ABuildingElement`在近处LOD的`BuildTriggers`操作里(`nearFloorCount > 0`时)调`BuildCollisionBox()`，`Init()`里不建——
真正的`UBoxComponent`+`OnComponentBeginOverlap`/`OnComponentEndOverlap`（不是手动Tick
轮询），碰撞Profile用UE自带的`"Trigger"`预设。水平=body矩形（`ComputeBodyWorldCenter`，
和远处LOD灰box同一个框），垂直=整栋楼Z范围（`ComputeFullZRange`，和远处LOD灰box同一个
公式），三个方向各**+0.01**（地图单位，`BUILDING_COLLISION_MARGIN`，和
`BUILDING_WALL_THICKNESS`同一个量级）——和Room碰撞盒的各`-0.01`（见
`ForeverRoomFrameworkComponent.md`）配对，两者贴合的边界（比如Room贴building外墙的那一侧）
不会因为完全重合而在Overlap判定上抖动。这个碰撞盒**随近处LOD生成/销毁**
（`ABuildingElement::collisionBox`），进入近处时由`BuildTriggers`创建，离开近处时`ClearNearSections`销毁(玩家还在里面时引擎补发EndOverlap)；Room碰撞盒同理，随各层的`BuildFloorExtras`创建。园区碰撞盒仍然常驻。

Overlap回调（`OnOverlapBegin/End`）只使用生成时预先烘焙好的名字
（`ABuildingElement::buildingNameOnly`/`zoneNameOnly`，一个Element只对应一个碰撞盒），绝不解引用
`Building*`/`Map*`——和上面`EndPlay`那条安全原则完全一致。`OtherActor`过滤成只认
`UGameplayStatics::GetPlayerPawn(GetWorld(),0)`，和LOD距离判定同一个约定。只发进出建筑事件
(`enter_building`/`leave_building`)。

## 电梯

一台电梯是Core里的两个实体：轿厢`ElevatorCabin`(所在楼层、行程、Script、交互选项，`building->GetElevatorCabins()`)和
门口`ElevatorFront`(Script、交互选项，`building->GetElevatorFronts()`，下标和轿厢一一对应)，见`Source/Core/map/cabin.md`/
`front.md`。`ABuildingElement`只负责两件事：

- **推进行程(不管LOD)**：`Tick`最前面(玩家Pawn检查之前)调`UpdateCabins`，对每台`IsMoving()`的电梯
  `Advance(dt)`，用`StepCabin`按(高度, 速度)状态积分(加速度=`cabinCruiseSpeed/cabinEaseSeconds`，中途改目标速度连续)写回
  `SetCurrentZ`/`SetVelocity`，到站调`Arrive`。远景下电梯照样会到站。曲线是"匀速+两端缓入缓出"：smoothstep速度曲线，
  缓入段位移`cabinCruiseSpeed*te*(u³-u⁴/2)`，缓出段对称复用；`te`夹到不超过半程对应时间。
  `cabinCruiseSpeed`(默认600 UE单位/秒)/`cabinEaseSeconds`(默认1.5秒)是本组件的`UPROPERTY`。
- **近处LOD的表现**：远→近切换时在所有楼层的`BuildFloorSection`/`BuildRoomFurniture`之后跑`BuildElevatorCabins`
  (`BuildElevatorsForBuilding`)，近→远的`ClearNearSections`一并清空。对每台Core电梯：
  - 轿厢网格：用`minFloor`那一层模板的这口井定位/定尺寸(`ComputeDirectionalMeshTransform`，资产默认
    `/Game/Asset/Building/Mesh/SM_Cabin_Residence`，Z缩放用`minFloor`的层高；预加载`PrewarmMeshes`也会提前加载各台电梯的轿厢网格)，**从Core记录的当前高度生成**；
    `UpdateCabins`在近处每帧按Core高度摆放。
  - 交互触发盒(`SpawnElevatorTrigger`，Trigger碰撞预设)，轿厢和门口各自一套快照(`FElevatorCabin`/`FElevatorFront`，
    共用`FElevatorInteract`的交互名/选项/计数)、各自的Overlap回调：
    - 轿厢内一个(宽/高为轿厢的`kElevatorInnerScale`=0.8，沿开口方向深度为轿厢进深的`kElevatorInnerDepthScale`=0.5、
      贴着轿厢门平面，Movable，跟着轿厢移动)，玩家进入弹出轿厢的选项，离开收起。
    - 门口一个，贯穿这台电梯所有可达楼层：用`minFloor`那一层模板的这口井定位，在开口(`Elevator::GetDirection()`那一侧)外放
      宽=开口宽×0.8(`kElevatorMarkerScale`)、深`kElevatorFrontDepth`=2米且贴着开口平面、高从最低层层底到最高层层顶的盒子。
      玩家进入时先按脚底高度(`(Z-GetSimpleCollisionHalfHeight)/BUILDING_WORLD_SCALE`)调`Building::GetLevelAtZ`，经
      `ElevatorFront::SetPlayerFloor`写进门口脚本的`self.floor`，再弹门口的选项，离开收起。各层门口共用这一个盒子，选项相同。
    - 两个盒子在开口处相邻，站在门槛上时两组选项可能同时出现(名字不同，互不影响)。
    - `ClearNearSections`销毁前先解绑回调，玩家还在里面就显式收起。
  - 选项运行中变了：`RefreshElevatorCabinOptions`/`RefreshElevatorFrontOptions`重新烘焙，玩家正压着时整组换掉。

## 性能：组件挂载粒度决定物理引擎碰撞焊接开销

UE对"同一个Actor根组件下挂大量Static简单碰撞子组件"会做"焊接"（weld），新增一个子组件的开销正比于
这个owner身上已有组件总数。由此得到几条约束，以后遇到"随运行时间越用越卡"的症状优先怀疑这几点：

- **Mobility必须显式设成Static，且要在`RegisterComponent()`之前**：`USceneComponent`不设置时默认是
  `Movable`，父级`Movable`时子级即使设了`Static`也不会真正生效。`SpawnCube`/`SpawnMesh`、各组件的
  `BuildCollisionBox`在`NewObject`之后、`RegisterComponent()`之前`SetMobility(Static)`，
  `SetWorldLocation`/`Rotation`/`Scale3D`也必须在注册之前（`Static`组件注册后引擎不允许再"移动"它）；
  `AForeverFrameworkActor`的`sceneRoot`同样显式`Static`。唯一的例外是电梯轿厢（`SpawnMesh`的
  `isMovable=true`），因为它每帧`SetWorldLocation`播动画。Movable图元会把渲染器/物理引擎的动态结构
  基数堆得很高，Room碰撞盒这类成千上万的常驻组件尤其明显。
- **不要让全地图的近处LOD组件共用一个owner Actor**：每栋building是专属`ABuildingElement`Actor，
  近处组件全部attach在它身上，"owner组件总数"被关进单栋楼自己的量级。Building/Room两级碰撞盒在
  `ABuildingElement`里（见`Source/Forever/Element/BuildingElement.md`），
  `UForeverRoomFrameworkComponent`是空骨架（见`ForeverRoomFrameworkComponent.md`）；Zone一级数量级
  不大，碰撞盒直接留在`ForeverZoneFrameworkComponent`的单例owner上。
- **墙体/地板/天花板用全城合并的常驻ISM**（见"外壳"一节）：组件数不随建筑数增长，LOD切换完全不碰它们。

如果某栋特别大的楼转场卡顿仍然明显，可以考虑把挂载粒度再细化成"每栋building的每一层楼一个Actor"，
目前未验证是否必要。

## 建筑预热(`WarmUpDecorations`，2026-12-06)

加载界面的"预热建筑"阶段(`AForeverFrameworkActor`的生成步骤，排在"构建载具"之后、"预热物品"之前)调用。建筑的自定义模型(`BuildingMod::AddDecoration`，比如Sample mod里`building_church`整栋教堂的成品模型)只在走近(near LOD)时由`ABuildingElement::BuildDecorations`建组件，第一次`ResolveMesh`要在游戏线程里同步加载网格+材质+贴图(编辑器里还要等静态网格编译)，大模型会卡很久。`WarmUpDecorations`遍历全城建筑的`GetDecorations()`，逐个`ResolveAsset`(进`UModAssetSubsystem`的缓存，之后直接命中)，静态网格去重后编辑器里`FinishCompilation`，再给每种网格临时注册一个`UStaticMeshComponent`立刻销毁(把模型自带碰撞的物理体创建也摊到加载界面)，最后打一行日志(预热了几种网格、用了几秒)。没覆盖的：第一次真正画出来时的着色器/PSO编译和贴图流送；园区(`ZoneMod`)的自定义模型不在这里。骨骼网格加载完就行，Actor顺带构造一次量包围盒，都不做临时注册。楼梯/坡道/墙的网格是另一处`PrewarmMeshes`(世界生成完后的第一帧)，没动。

## 依赖关系

- 依赖：`Source/Forever/Element/BuildingElement.h`（`GenerateBuildings()`
  `SpawnActor<ABuildingElement>()`）、`map/map.h`（`Map::GetBuildings()`）、
  `map/building.h`（`Building`，读层数、装饰物和各层的楼梯/坡道资产路径）、
  `UObject/ConstructorHelpers.h`（默认资产加载）、`UMaterialInstanceDynamic`、
  `Engine/Engine.h`、`Framework/ForeverTimeDilationSubsystem.h`（冻结世界）。真正的楼体几何生成依赖（`map/room.h`/`map/geometry.h`/
  `ProceduralMeshComponent`/`Components/StaticMeshComponent.h`/`Components/
  BoxComponent.h`/`Kismet/GameplayStatics.h`/`Containers/Queue.h`）现在都在
  `BuildingElement.cpp`里，这个组件自己不再需要。
- 被谁依赖：`Source/Forever/Framework/ForeverFrameworkActor.h/.cpp`
  （`GenerateBuildingMesh()`调用一次`GenerateBuildings`，排在园区模型之后）；
  `Source/Forever/Element/BuildingElement.cpp`通过`TWeakObjectPtr<
  UForeverBuildingFrameworkComponent>`反向调用`ResolveMaterial`/`ResolveMesh`/
  `Get*默认资产`/`GetLodNearEnterDistance`/`GetLodFarExitDistance`/`GetCabinCruiseSpeed`/`GetCabinEaseSeconds`/
  `TryConsumeLodOpBudget`/`TryConsumeShellBudget`/`NotifyLodTransitionStarted`/`NotifyLodTransitionFinished`；
  `Source/Forever/Framework/ForeverStoryFrameworkComponent.cpp`（`ApplyControlChange`
  切换玩家控制权后调`RequestFreezeUntilLodSettled`）。
- **露天家具的常驻ISM(`QueueShellProp`，2026-12-16)**：屋顶、露台的家具按(网格单元, 网格路径)分池，和外壳一起在`FlushShellInstances`里提交，同一套按距离开关阴影；材质用资产自己的，碰撞在每栋楼的组合碰撞体里(家具的碰撞响应，见上面"外壳ISM只画不碰")。`indoorFurnitureShadow`=室内家具(近处LOD)投不投影。窗也走这里；整件模型的逐实例数据在`FShellFrame`的5个之后多两个：房间灯的亮度和房间的随机数，窗玻璃材质用，提交后登记给`ForeverRoomLightFrameworkComponent`。
