# BuildingElement.h / .cpp

## 职责

`ABuildingElement`是每栋`Building`专属的`AActor`，由`UForeverBuildingFrameworkComponent::GenerateBuildings()`在`Map::InitBuildings()`之后`SpawnActor`并调`Init(building, framework)`。它自己承担这栋楼的：

- 两级LOD状态机(`ELod::Far`/`Near`)和操作队列；
- 外壳/近处组件的提交与清理(外壳实例实际由框架组件合并成全城ISM)；
- 楼体和房间的进出检测盒；
- 电梯轿厢网格、行程推进和轿厢/门口触发盒；
- 自己排队的自定义装饰、家具、固定物品/房间灯。

`UForeverBuildingFrameworkComponent`负责全城共享的资产/缓存、操作预算、外壳ISM合批/投影/组合碰撞和预热；两者的分工见`Framework/ForeverBuildingFrameworkComponent.md`。

## 初始化、Tick和EndPlay

- `Init`记录`building`/`framework`，在`elementsByBuilding`登记；`nearFloorCount=GetBasementCount()+GetLayerCount()`，按它分配`nearComponentsByFloor`、`nearFurnitureCollisionByFloor`。它注册自己定了显示距离的装饰Actor(`RegisterSceneProps`)，并拷下`buildingNameOnly`/`zoneNameOnly`。**Init不建外壳、不建任何进出检测盒**；这些由之后的LOD操作按需建。0层建筑(`nearFloorCount==0`)没有外壳也没有建筑/房间盒，但可以走Near加载自定义模型。
- `Tick`在`CORE_GUARD`里运行：`building`/`framework`无效、或世界还没生成完(`IsWorldGenerationDone`)就返回；先`UpdateCabins(DeltaTime)`(不管LOD，远景电梯也到站)；第一次通过后若`nearFloorCount>0`排`BuildShell`并计一次转场；等`IsGameStarted()`后有玩家Pawn才按`GetLodDistance`做Near/Far/家具碰撞判定和取消；最后用队首操作类型申请预算并执行，队列空时不申请预算。
- `EndPlay`把自己从`elementsByBuilding`移除、撤销`scenePropIds`登记的装饰Actor、清空`building`并让`cabins`/`fronts`里的Core指针为空，再调Super。Actor之间`EndPlay`顺序不保证，保证的是自身`EndPlay`后`Tick`不再解引用`building`。
- `BUILDING_WALL_THICKNESS=0.01`地图单位、`BUILDING_HEIGHT_EPSILON=1`世界cm、`kSlabThickness=0.02`地图单位、`BUILDING_SLAB_Z_SHIFT=1`世界cm、`BUILDING_COLLISION_MARGIN=0.01`地图单位、`ROOM_COLLISION_MARGIN=0.005`地图单位、`ROOM_FLOOR_MARGIN_CM=1`cm。`BUILDING_HEIGHT_EPSILON`加在水面/地形之上的渲染偏移层；地形网格自己的z-fighting偏移是2cm，所以地下室顶面不会从地面冒出来，同时保留正偏移避免共面。楼层世界Z同时包含`Building::GetFloorWorldZ`里的`GetGroundZ()`。

## 两级LOD与队列

- **Far**只有外壳(见下)。没有整栋楼的灰色替身box。
- **Near**在外壳之外增加：楼梯/坡道3D网格、每层房间检测盒、自定义装饰模型、室内家具ISM/骨骼网格和Actor、房间灯、电梯轿厢和门口触发盒、整栋楼检测盒。门由`ForeverDoorFrameworkComponent`独立流式加载，不在本Actor的Near队列里。
- Near/Far阈值和距离公式由框架提供：`lodNearEnterDistance`默认8、`lodFarExitDistance`默认16地图单位，`GetLodDistance`是到旋转后楼体(body)最近边界的水平距离(在楼体轮廓内为0)，加上到建筑楼层Z范围(最低地下层底～最高层顶)以外的高度差×`kLodHeightWeight`=5。家具碰撞另用`furnitureCollisionEnterDistance`/`ExitDistance`(默认4/8地图单位)，同一距离公式。
- 每个Element有一个`TQueue<FLodOp> floorTierOpQueue`。操作类型见头文件的`ELodOpType`：`BuildShell`、`BuildTriggers`、`BuildFloorExtras`、`BuildDecorations`、`BuildRoomFurniture`、`BuildFurnitureCollision`、`BuildElevatorCabins`、`FinishNear`、`DeleteFurnitureCollision`、`DeleteFloorNear`、`DeleteNearRest`、`FinishTransition`。
- `EnqueueNearBuild(withFurnitureCollision)`从Far→Near时依次排：`BuildTriggers`；有楼梯/坡道或房间的每层一条`BuildFloorExtras`；有自定义模型时一条`BuildDecorations`；有家具/固定物品的每层一条`BuildRoomFurniture`；若进入Near时已经在家具碰撞距离内，每层再一条`BuildFurnitureCollision`；`BuildElevatorCabins`；`FinishNear`。只排真有内容的楼层。`FinishNear`执行时`currentLod=Near`、清`transitionPending`。
- `EnqueueNearTeardown`从Near→Far时按层排`DeleteFloorNear`，最后`DeleteNearRest`；后者执行时清Near并置`currentLod=Far`。若远→近的一串还没执行完(`bBuildingTowardNear`)玩家已超出`lodFarExitDistance`，就清空队列、改排拆除(不再增加转场计数；原那次由`DeleteNearRest`结束)。`EnqueueFurnitureCollision(build)`只在Near下按家具楼层排建/拆碰撞，末尾`FinishTransition`；它不改`currentLod`。
- 排操作和结束时通过`NotifyLodTransitionStarted/Finished`维护框架的全局计数；队列首操作由`Tick`用`Peek`判断：`BuildShell`申请外壳预算，其余申请按时间的LOD预算。`transitionPending`为true时不做新的距离切换判断(取消路径除外)。

## 外壳

- `BuildShell`按`floorIndex=0..nearFloorCount-1`调`BuildFloorSection(i, shell=true, extras=false)`，再`BuildOpenAirFurniture()`，最后`framework->NotifyShellBuilt()`。框架登记了全城数量，最后一栋通知后一次性提交所有池。
- `AddCubeInstance`把目标尺寸的立方体(世界坐标/旋转/缩放，尺寸按`BUILDING_CUBE_MESH_SIZE=100`换算)和`ShellFrame`排进`QueueShellCube`；`AddBoxInstance`六面材质统一时折成Cube，否则排`QueueShellBox`。`ShellFrame`的cos/sin来自建筑旋转，原点=`ComputeWorldPosition(0,0)`、Z=`BUILDING_HEIGHT_EPSILON+GetGroundZ()*1000`。墙体/地板/天花板/空隙都走这套。
- `BuildOpenAirFurniture`：
  - 露天房间(`Room::IsOpenAir()`)的静态网格家具排`QueueShellProp`，常驻、不随近处LOD拆；骨骼网格/Actor仍在Near里由`GatherFloorFurniture`收集。
  - 带`DecorationInstance::outdoor`且是静态网格的建筑装饰也排`QueueShellProp`，Z抬到1楼室外铺地顶面(`EPS + 20cm - 1cm + item.z`)；非静态或没有`outdoor`时由`BuildDecorations`管理。
  - `building->GetWindowInstances()`：assetPath非空的窗都排`QueueShellProp`，带`building->GetWindowRoom(i)`、`building`和窗下标`i`；窗因此常驻、可破碎并参与房间灯照明。墙上的窗洞仍由墙分段挖出，窗网格是另外摆的资产。
- 墙/地/顶的具体构造在`BuildFloorSection`：
  - 每层用`building->GetFloor(level)`取模板，`floorBaseZ=building->GetFloorWorldZ(level)`，`floorHeight=building->GetFloorHeights()[floorIndex]`。默认资产来自框架；`FloorLayoutSpec::assets`指定的墙/地/顶材质、楼梯/坡道网格会覆盖默认。
  - **`FloorAssetSpec::buildShell=false`**：这一层不建任何墙(房间、走廊、楼梯、坡道、电梯井道)、地板、天花板(以及1楼空隙条带)；楼梯/坡道网格、房间检测盒等近处内容仍然建。外观由整栋成品模型(`AddDecoration`)提供的建筑用它来跳过程序外壳。
  - 楼梯/坡道：`shell&&buildShell`时用`BuildWallsForElement`建各自井道的墙；`extras`时用`SpawnMesh`摆3D网格。楼梯网格按模板footprint和整层层高缩放、Z从楼层底开始；坡道Z额外抬高`kSlabThickness*1000-BUILDING_SLAB_Z_SHIFT`(20-1=19cm)到坡道/地板面，避免上下坡头有坎。朝向=`buildingRotation+局部direction`，`WEST/EAST`交换X/Y尺寸(`ComputeDirectionalMeshTransform`)。电梯这里只建井道墙；轿厢和触发盒在`BuildElevatorsForBuilding`。
  - 走廊/房间：房间的门窗开洞已从模板槽位转移到`Room`，`ArrangeRow`也可能把一个槽位拆成多个`Room`，所以遍历`building->GetRooms()`按`GetLayer()==level`筛选并四面建墙，不直接遍历`Floor::GetSingles()/GetRows()`。地板/天花板是独立的薄slab(`kSlabThickness`)，地板贴楼层底往下移`BUILDING_SLAB_Z_SHIFT`、天花板贴楼层顶往上移；每边尺寸<=1cm的退化矩形不摆。
  - 一楼空隙：`level==0 && shell`且`building->GetGapMaterialPath()`非空时，用4块Cube铺`building`的quad与楼体body之间的回形空隙(左右两条占满quad高、上下两条只占body宽，不重叠)，位置/厚度同1楼地面(中心高于floorBase 9cm、厚20cm)，材质`ResolveMaterial(gapPath, floorMaterial)`。
  - 墙的开洞：`BuildWallsForElement`把门/窗洞统一当作`FBuildingWallOpening`，x1/x2=ratio×墙长+偏移，y1/y2=ratio×层高+偏移；按x1排序。每个洞前的整墙段、洞顶的过梁(仅`y1>0`)、洞底的窗台/门槛(仅`floorHeight-y2>0`)、最后的尾段。**y1/y2是从天花板往下量**：y1=开口顶到天花板的实心墙厚度，y2=开口底到天花板的距离；`floorHeight-y2`才是开口底到地板的实心墙。搞反会把门楣/门槛上下颠倒。每段是一个Box实例，六个面继承该整面墙的`SurfaceStyle`(未指定的面回退层材质/默认)，墙厚固定`BUILDING_WALL_THICKNESS`；墙向所属元素内侧偏`1/4`墙厚(西/北为正，东/南为负)，相邻元素共边时两堵墙错开半个墙厚、不共面。洞内不生成门/窗的墙段；门、窗都是独立资产。
- `ResolveBox(style, fallback)`把`SurfaceStyle::materials[6]`(按`SURFACE_SIDE`)经`framework->ResolveSurface`解析；六面相同走单材质Cube，否则走六槽`/Game/Asset/Core/Building/Mesh/Box`。墙/地/顶的默认材质(White/White/White)由框架按默认资产创建。

## 近处检测盒

- **楼盒**`BuildCollisionBox`在Near开始时`BuildTriggers`若`nearFloorCount>0`才建。Profile `Trigger`、`Static`、先设位置再注册；水平=楼体body矩形(`ComputeBodyWorldCenter`)半尺寸+`BUILDING_COLLISION_MARGIN`(0.01地图单位=10cm)；垂直=整栋楼Z范围(`ComputeFullZRange`，含`GetGroundZ`)上下各加同样margin；注册后`UpdateOverlaps()`补发玩家已在盒里的Begin。离开Near时`ClearNearSections`销毁。Overlap回调只认玩家Pawn，用烘焙的`buildingNameOnly`/`zoneNameOnly`构造事件，脚本则经`FindBuildingScript`按名字通过FrameworkActor/Map现查。
- **房间盒**`BuildRoomCollisionBoxes(level)`在`BuildFloorExtras`里每层建该层所有Room的盒。水平半尺寸=room size/2×1000−`ROOM_COLLISION_MARGIN`(5cm)，四边都缩；垂直底=楼层世界底+`ROOM_FLOOR_MARGIN_CM`(1cm)、顶=楼层世界顶−5cm，与下一层盒之间留空隙。Profile `Trigger`、`Static`，注册后`UpdateOverlaps()`。Room盒存进`roomBoxLabels`(`UPrimitiveComponent* → Room*`，不能标UPROPERTY)，离开Near时销毁并清表；建好后`DetachAssetsOutside`把Core中已不在盒内的可移动物品交给`UForeverAssetFrameworkComponent::DetachFromRoom`。
- 房间Overlap只处理玩家Pawn和物品：玩家进盒更新`Player::SetCurrentRoom(room)`，并发`EnterRoomEvent`/`LeaveRoomEvent`(带`zone/building/room`名和`room->GetScript()`)；离开当前房间时若身体还压着其它房间盒，当前房间换成其中一个，否则置空。物品的**根网格**结束和房间盒重叠时，若原点确实在盒外，调`assets->DetachFromRoom`(选项触发盒自身的EndOverlap、流式销毁补发的EndOverlap都不算)。回调读`roomBoxLabels`里的`Room*`，因此组件销毁顺序必须先销毁盒再清表(见`ClearNearSections`)。

## 家具、固定物品、装饰和房间灯

- **统一收集**`GatherFloorFurniture(floorIndex, transformsByMesh, props, lamps)`：`baseZ=GetFurnitureBaseZ(level)`；扫该层每个Room的`GetFurniture()`和`Room::GetAssets()`里的固定物品(`IsFixture()`且`assetPath`非空，用地面摆位和`GetMeshScale3`)。静态网格→按资产路径聚合到`transformsByMesh`(露天房间的静态家具已经在壳里，传`bStaticElsewhere=true`时不收)；`ALampElement`子类Actor→`lamps`(给`UForeverRoomLightFrameworkComponent::AddLamps`)；其余有效骨骼网格/Actor→`props`。
- `GetFurnitureBaseZ(level)`：`BUILDING_HEIGHT_EPSILON + (该层有程序外壳 ? 0.02*1000-BUILDING_SLAB_Z_SHIFT=19cm : 0)`，总高20cm或1cm，和家具/固定物品站在同一条地板面上。`FurnitureTransform`的yaw从弧度转度；Core存的摆位已是世界地图单位，乘1000得UE坐标。
- **室内家具**`BuildRoomFurniture(floorIndex)`：骨骼/ Actor 经`ModProp::Place(this, elementRoot, asset, transform)`放进`nearProps`；静态网格按每个资产路径在本楼建一个`UInstancedStaticMeshComponent`(`nearFurnitureISM`，跨层复用)，`Static`、不产生重叠、`SetCastShadow(indoorFurnitureShadow)`，一次`AddInstances`。它**只画**：`Classify(mesh)==Fallback`的网格保留ISM自己的`FurnitureCollision::Apply`碰撞；其它网格设`NoCollision`，碰撞等`BuildFurnitureCollision`。
- **家具碰撞**`BuildFurnitureCollision(floorIndex)`：先删该层旧组合体，再只收静态网格的转换(不含骨骼/Actor/灯)，用`UCompoundCollisionComponent::BuildPacked(this, elementRoot, items, ApplyBlockingResponse, kFurnitureMaxExtent)`建包存入`nearFurnitureCollisionByFloor`。它只在Near且在家具碰撞距离内存在；`DeleteFurnitureCollision`移除。`FurnitureCollision.md`记录碰撞形状/响应。
- **自定义装饰**`BuildDecorations`：遍历`Building::GetDecorations()`，跳过`outdoor`且静态网格的(已在壳里)和`HasOwnRange`的(见下)；其余`ModProp::Place`进`nearProps`，随Near清理。`RegisterSceneProps`在`Init`时对装饰中`asset.kind==Actor`且`ASceneElement::GetRange(asset.actorClass).bCustom`的Actor登记到`UForeverPropFrameworkComponent`(id存`scenePropIds`，EndPlay注销)，这些Actor按自己的距离流式，不由建筑Near管理。`DecorationTransform`：位置map×1000，Z=`BUILDING_HEIGHT_EPSILON+decoration.z*1000`(Core已按建筑朝向算好世界摆位)，缩放直接取资产的scale倍数，不按单位立方体拟合。
- `ClearNearSections`按顺序清理：销毁并清空`roomBoxLabels`和各房间盒(先销毁盒以触发EndOverlap，再清表；回调会查表)，再销毁`collisionBox`；销毁`nearComponentsByFloor`里的楼梯/坡道网格；对电梯先解绑回调、收起正在显示的选项再销毁comps/触发盒；清`cabins`/`fronts`；`roomLights->RemoveLamps(this)`；`nearProps`逐个`Destroy`；销毁`nearFurnitureISM`；逐层`DeleteFurnitureCollision`。外壳、窗、露天家具不在这里清。

## 电梯

- 一台电梯在Core里是`ElevatorCabin`和`ElevatorFront`两个实体(见`Source/Core/map/cabin.md`/`front.md`)。`UpdateCabins(deltaSeconds)`每帧在`Tick`最前面运行：对`building->GetElevatorCabins()`里`IsMoving()`的轿厢调`cabin->Advance`，再在UE世界单位做`StepCabin`积分并写回`SetCurrentZ`/`SetVelocity`，到站调`cabin->Arrive(targetZ)`。`StepCabin`把`deltaSeconds*60`向上取整为子步数，每子步不超过1/60秒；速度上限`cabinCruiseSpeed`(默认600cm/s)，加速度`cruiseSpeed/cabinEaseSeconds`(默认1.5s)；可中途反向，剩余距离不够时按需求减速度(不超过1.5倍a)刹停，否则以a加速到巡航；剩余<=0.5cm且速度足够小、或穿过目标且速度小时吸附到站并返回true。目标Z来自`building->GetFloorWorldZ(targetLevel)`。
- **近处表现**(`BuildElevatorsForBuilding`，在`BuildElevatorCabins`操作里)：对每个`coreCabin`找到对应`ElevatorSpec`、最低层和井道：轿厢网格用`spec.cabinMeshPath`或默认`SM_Cabin_Residence`，水平缩放到井道footprint×`kCabinScale=0.95`，高=`max(minFloorHeight*1000-2*kCabinFloorLift,1)`，Z=`coreCabin->GetCurrentZ()*1000+BUILDING_HEIGHT_EPSILON+meshZOffset`(高度从Core当前高度生成，不跳回最低层)，`SpawnMesh(isMovable=true)`。`FElevatorCabin::lastSyncedZ`避免没动时每帧SetWorldLocation；同步的是轿厢组件和跟着它移动的轿厢内触发盒。
- 轿厢内触发盒：用最低层模板的井道定位，尺寸为轿厢宽/高×`kElevatorInnerScale=0.8`，沿开口方向深度为轿厢进深×`kElevatorInnerDepthScale=0.5`，贴轿厢门那一半，高度=最低层高×0.8，`Movable`；注册profile `Trigger`。
- 门口触发盒：每台电梯一个`UBoxComponent`贯穿可到达楼层；用最低层井道定位在开口(`Elevator::GetDirection()`没有墙的一面)外，宽=开口宽×`kElevatorMarkerScale=0.8`，深`kElevatorFrontDepth=0.2`地图单位(2m)，高从最低层底到最高层顶，`Static`。进入时先按脚底高度算`Building::GetLevelAtZ`，由`ElevatorFront::SetPlayerFloor`写入门口脚本的`self.floor`再弹选项；离开收起。各层门口共用这个盒和同一组选项。**正在显示选项的门口每帧重算`self.floor`**(`Tick`里`UpdateCabins`之后对`bShown`的front调`SyncElevatorFront`)：站在门槛上随轿厢升降时玩家一直和贯穿各层的盒子重叠，不会发新的Overlap事件，只靠事件会把`self.floor`停在进入时的层。
- 交互快照`FElevatorInteract`保存`interactNameOnly`、`cachedOptions`、`hasScript`和`bShown`。进入/离开Overlap、`RefreshElevatorCabinOptions`/`RefreshElevatorFrontOptions`以及换Pawn后的`SyncElevatorOptionsForPlayer`，都用当前玩家Pawn是否和触发盒重叠(`IsOverlappingActor`)来重判弹/收，不维护计数；`AForeverPlayerController::OnPossess`调用静态的`SyncElevatorOptionsForPlayer`处理“换成另一个Pawn不会发新Overlap”的情况。`ShowElevatorOptions`/`HideElevatorOptions`只用快照，经玩家控制器的`UMeetOptionWidget`按`interactNameOnly`添加/移除选项；Overlap回调本身不读`building`之外的Core对象(仅`SyncElevatorFront`会用`building->GetLevelAtZ`写玩家楼层)。`RefreshElevator*Options`在脚本选项变化时重新烘焙并同步当前显示。
- `ClearNearSections`销毁轿厢组件/触发盒前先`RemoveAll(this)`解绑Overlap并收起选项；玩家还在触发盒里时UE补发的EndOverlap不会打到已清空的表上。

## 性能与组件约束

- **为什么每栋楼一个独立Actor**：UE物理对同一个Actor根下的Static简单碰撞子组件做焊接，新增组件的开销随该owner已有组件数增长。全部楼共用一个owner会让地图越大、探索越久越卡；每栋一个Actor把范围限制在本楼。Zone数量级小，碰盒留在`ForeverZoneFrameworkComponent`的单个owner上；Room盒挂在楼的Element上。
- 可动性：`SpawnMesh`生成的组件和各类碰撞盒都在`RegisterComponent`前设`Static`和世界变换；外壳实例进的是框架的`Static` ISM。唯一`Movable`的是电梯轿厢及其内触发盒。楼根`elementRoot`本身也`Static`。运行时不要再移动已注册的Static组件。
- 外壳墙/地/顶、窗、露天家具用框架的全城合并ISM(见框架文档)，不按建筑数增长；近处家具按(楼,资产)合并成ISM(跨楼层复用)，不是一个家具一个组件。凸包/三角网碰撞的网格保留ISM碰撞，其余家具用组合碰撞体。

## 依赖关系

- 依赖：`Framework/ForeverBuildingFrameworkComponent.h`(共享资产/配置/预算/外壳入队)、`Element/ModProp.h`与`Mod/ModAssetSubsystem.h`(装饰/家具/固定物品/灯蓝图)、`Element/AssetElement.h`、`Element/FurnitureCollision.h`、`Element/LampElement.h`、`Element/CompoundCollisionComponent.h`、`Framework/ForeverPropFrameworkComponent.h`、`Framework/ForeverRoomLightFrameworkComponent.h`、`Framework/ForeverAssetFrameworkComponent.h`、`Player/ForeverPlayerController.h`、`UI/MeetOptionWidget.h`、Core的`map/{map,building,room,cabin,front,zone,geometry}.h`、`player/{player,asset}.h`、`story/event.h`、UE `StaticMeshComponent`/`InstancedStaticMeshComponent`/`BoxComponent`/`SceneComponent`/`PrimitiveComponent`、`MaterialInstanceDynamic`、`Kismet/GameplayStatics`、`UGameplayStatics`。
- 被谁依赖：`UForeverBuildingFrameworkComponent::GenerateBuildings`(Spawn/Init)；`AForeverFrameworkActor`/`ForeverStoryFrameworkComponent`经`RegisterActorOwner`等事件链、`AForeverFrameworkActor::DescribeLocation`经`FindBuildingOfBox`/`FindRoomOfBox`/`FindForBuilding`反查位置；`AForeverPlayerController::OnPossess`调`SyncElevatorOptionsForPlayer`；`UForeverRoomLightFrameworkComponent`接收本Actor的`AddLamps`/`RemoveLamps`；`UForeverWindowFrameworkComponent`接收外壳里登记的窗。
