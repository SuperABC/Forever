# building_mod.h / building_mod.cpp

## 职责

`BuildingMod`：具体建筑类型的mod基类。Building有两种生成方式(显式占位+权重CDF随机填充，见`Source/Core/map/map.md`"InitBuildings"一节)，落地之后通过`Layout(...)`一次性声明楼体footprint/楼层/LOD材质，以及每层楼内部的布局(`AssignFloor`/`AssignRoom`/`ArrangeRow`)，由`Source/Core/map/building.h`的`Building::Layout()`解析成真正的`Floor`/`Room`/`Component`数据。

## 关键设计

- **一个本体独占一个mod实例**：和`Zone`一样，`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower(AREA_TYPE)`/`Assign(lots, emit, context)`是不需要实例的`static`方法，每个具体子类必须实现(基类不声明，不是override)，通过`BuildingFactory::RegisterBuilding`以裸函数指针注册，只有真正落地成功时才`CreateBuilding`一次。`Assign`一次扫完全地图的lot，想显式占位哪块就调一次`emit(context, request)`，`request.lot`必须设成对应lot；不需要显式占位给空实现。`GetPower`返回该类型在某种分区lot上的权重，0=不考虑。放置请求(`LotPlacementRequest`/`PlacementEmitFunc`)机制及"mod不能直接调Core对象非虚成员"的跨DLL原因见`zone_mod.md`。**权重必须在[0,1]**(2026-12-11)：ModTest检查，游戏运行时Core用`ClampModWeight`夹紧到[0,1]并警告(见`Core/common/registry.md`"权重上限")。
- **`GetName()`**：遵循CONVENTIONS §5的`static int count`模式，每个实例独占一个Building，名字在整个进程生命周期内唯一。
- **`Layout(int& direction, quad, boundaryRoads)`**：真实例的`SetPosition`/`SetBoundaryRoad`都设好后由`Building::Layout()`调用一次(构造函数此时不知道落地上下文，所以这些值不能在构造函数里定)。`direction`是引用参数：显式占位落地时传入`Assign`选中的方向；权重CDF/`FillRemainder`落地时传入-1。此时若mod关心方向，应从`boundaryRoads`里挑一个非空的key随机选一个方向回写，让building最终有一个确定的、有真实边界路的方向——building内部行人导航的`"outside"`端点要靠这个方向找到该连去哪条路(见`Source/Core/map/building.md`)；一条边界路都没有就保持-1。不关心方向的mod不动这个参数即可。`quad`/`boundaryRoads`是纯只读输入，无跨DLL容器所有权问题。
- **配置字段**：`footprint`(`BuildingFootprintSpec`，全是比例，故意不复用`Quad`以免语义混淆)、`basements`/`layers`、`floorHeights`(长度应为`basements+layers`，长度不对由`Building::Layout()`补默认值)、`stateOwnedChance`(被政府拥有的概率，`Map::Checkin`读取)、`stationMod`(承载的StationMod id，空=非站点建筑，`Traffic::InitStations()`据此创建Station，见`traffic/station_mod.md`)、`scriptModName`/`milestoneNames`(建筑自己的Script，`milestoneNames`非空才创建，进出事件只发给它自己的Script，见`Source/Core/map/map.md`"实体脚本")。
- **`FloorAssetSpec`/`FloorLayoutSpec`**：一层楼的资产(墙/地/顶材质、楼梯/坡道网格)，留空由Forever层的组件级默认值兜底。不区分外墙/内墙材质。`.layout`模板本身不携带任何材质/网格信息，楼梯/坡道的3D网格必须由mod在`AssignFloor`里显式指定。`buildShell=false`表示这一层不由框架构造近处墙/地板/天花板(外观已由`AddDecoration`的成品模型提供时用)；只影响渲染，房间/导航/门/楼梯网格/Room碰撞盒与远处LOD方块照常，见`Source/Forever/Element/BuildingElement.md`。
- **`ArrangeRowEach`**(非虚helper)：同`ArrangeRow`，但切出的每个Room各自独立一个Component(类型由参数`component`指定，不带id)；记进`eachRows`，`Building::Layout()`里逐个房间创建Component。用于"每间房一个组织"的场景(如餐厅)。
- **`AssignFloor`/`AssignFloors`(x2)/`AssignRoom`/`ArrangeRow`**：把调用记录进`floors`(key=人类直觉层号，0=1楼，负数=地下室，同一层重复调用覆盖)、`singles`/`rows`(key=`(component名字,id)`，`BuildingComponentKeyHash`；同一key下的Room归到同一个Component，哪怕分布在不同楼层)。`AssignFloors`向量版按最深地下室到最高层排列，多出的条目忽略，不够的层不赋值。容器增长全发生在mod自己编译的代码里，`Building::Layout()`只读。
- **`ElevatorSpec`/`AssignElevator`**：一台电梯由轿厢和门口两个实体组成。`shaftIndex`是每层`.layout`模板`elevators`数组里的下标，**不从几何位置反推**，要求mod保证模板里elevator条目顺序跨楼层一致。同一口井可按楼层分段声明多台(范围不能重叠，重叠的后一条被跳过)。`cabinScriptModName`/`cabinMilestoneNames`指定轿厢的Script，`frontScriptModName`/`frontMilestoneNames`指定门口的Script，里程碑留空就不建那一份Script(没有选项)。`cabinCruiseSpeed`(地图单位/秒，默认0.6=6m/s)和`cabinEaseSeconds`(默认1.5秒)是Core积分用的电梯运动参数，`AssignElevator`末尾可传或`AssignElevator`后改`elevators`条目。Basic里的楼用`elevator_cabin_basic`/`elevator_front_basic`。`Building::Layout()`把`elevators`快照下来创建电梯实体`ElevatorCabin`/`ElevatorFront`，见`Source/Core/map/cabin.md`/`front.md`。
- **`SetSurfaceMaterial(tag, materialPath)`/`surfaceMaterials`**：面的标签->材质实例软路径，在`Layout()`里填。墙、地板、天花板共用这一张表，见下面“面的标签”。
- **`doorSpecs`**：tag->`DoorSpec`，负责非single/row元素(目前只有corridor)上的门；layout里门洞带的tag查不到、或查到但`blueprintPath`为空，就只是个洞(见`feature.md`/`Source/Core/map/door.md`)。门是`blueprintPath`指向的`ADoorElement`蓝图 Actor，没有单独的网格/动画类字段。
- **长短边朝向偏好**：`BuildingMod::ResolvePreferredDirection(preferred, boundaryRoads)`(静态非虚工具)——`preferred`是偏好边(西/东或北/南成对)随机抽到的一侧，该侧有真实路就用它，没有就换同一对的另一侧(`preferred^1`，同样是长边)，两侧都没路返回-1(调用方保留原`direction`)。住宅/商业/办公/工厂各high/middle/low的`Layout()`统一用它，避免只有随机到的那侧没路就退回短边。
- **树**：`LayoutTrees(quad, boundaryRoads)`(默认空)在整张地图生成完后由`Map::InitVegetation`对每栋building调用一次，mod里调`AddTreeSingle/AddTreeLine/AddTreeArea`只记请求进`trees`(`TreeRequests`，见`feature.md`)。参考系是整块建筑quad(不是楼体footprint)，按朝北写，Core按建筑朝向换算。
- **`AddDecoration`/`decorations`**：放自定义模型(如成品建筑模型；静态网格、骨骼网格、Actor蓝图都行，见`common/mod.md`"资产路径规则")，位置/yaw按face=2定义，Core按最终朝向换算；`assetPath`为空直接忽略；默认只在近处LOD显示，两种例外：标了`outdoor`的静态网格常驻，自己定了显示距离的Actor(父类`SceneElement`)按它自己的距离，见`feature.md`的`DecorationSpec`。`Building::Layout()`在`mod->Layout()`之后读取。
- **`AssignFurniture(level, slot, spec)`/`furniture`**(2026-12-07，非虚成员，仿`AssignParking`)：往第`level`层第`slot`个single槽位的房间里直接摆一件纯装饰家具(`BuildingFurnitureSpec`，见`feature.md`"建筑摆进房间的家具")，给户型固定、不想经房间mod`Layout`的建筑用(别墅)。位置/yaw按face=2定义，`assetPath`为空忽略。`Building::Layout()`在房间都实例化之后读(`BuildAssignedFurniture`)。
- **`AssignAsset(level, slot, spec)`/`assets`**(2026-12-29)：同一套位置/yaw/z，但摆的是指定`AssetMod`类型的物品(床等`mobility=Fixture`)，用`BuildingAssetSpec.assetType`。Core在`Room::CreatePlacedAssets`里建成`Asset`，模型/缩放/脚本由AssetMod决定。
- **存档钩子**：`SaveState`/`LoadState`/`GetStateVersion`/`GetInstanceCounter`/`SetInstanceCounter`，默认什么都不存；公共声明字段由Core直接快照，只有mod私有数据走钩子，见`Source/Dependence/common/mod.md`。

- **`windowSpecs`**：tag->`WindowSpec`，整栋楼(走廊和房间)的窗洞都查它；窗洞没有标签、查不到或`mesh`为空就只是个洞(见`feature.md`"窗")。`mesh`约定：静态网格，原点在洞口底边中点、墙厚正中；洞口宽沿X、高沿Z，**-Y是室外一侧**；按标称`width`/`height`建模，摆进实际洞口时X、Z分别缩放，墙厚Y不变；`tile=true`时沿墙分`max(1, round(洞宽/width))`块均分。房间mod没登记的门标签也退回本类的`doorSpecs`。

## 按tag分配 / 不给component(2026-12-09)

- **`AssignRoomTag(level, slot, tag, fallbackRoom, component="", id=0)`/`ArrangeRowTag(level, slot, tag, acreage, fallbackRoom, component="", id=0)`**(非虚helper，记进`tagSingles`/`tagRows`)：不写死房间id，Core在已启用、声明了这个tag的房间里按权重随机挑(`RoomFactory::GetTagCandidates`)，row切出来的每一间各抽一次；一个候选都没有就用`fallbackRoom`。
- **依赖**：按tag抽到的房间不算建筑的依赖(建筑不知道会有哪些)；`fallbackRoom`和给了的component算存在依赖。Basic的约定(2026-12-09用户定)：每个tag的退化房间就是现在那个通用房间(flat→`room_flat`、shop→`room_shop`、restaurant→`room_restaurant`、stall→`room_stall`、office→`room_office`)；以后加了同tag的新房间，想让它们取代通用房间就把通用房间的权重改成0。
- **component**：给了=按`(component,id)`分组，和`AssignRoom`/`ArrangeRow`同key的分组共用一个实例(可以跨row、混着按tag和写死的房间)；空=每间用抽到的房间自己声明的component各建一个(相当于`ArrangeRowEach`)。
- **`AssignRoom`/`ArrangeRow`/`ArrangeRowEach`的component也可以传`""`**：同上，每间用房间自带的component各建一个。房间没声明component时`Building::Layout`抛`ModException`。

## 依赖关系

- 依赖：`map/feature.h`(`DoorSpec`/`DecorationSpec`/`TreeRequests`)、`map/geometry.h`(`Quad`/`Road`/`AREA_TYPE`/`PlacementEmitFunc`)、`common/mod.h`。
- 被谁依赖：`building_factory.h`、`Source/Core/map/building.h`/`.cpp`(`Building::Layout()`读取`floors`/`singles`/`rows`/`elevators`/`doorSpecs`/`decorations`/`stationMod`)、各具体`XxxBuilding`子类(`Source/Basic/map/`)与外部Mod。

## 面的标签
`.layout` 里墙、地板、天花板的六个面各有标签，`SetSurfaceMaterial(tag, path)` 给标签登记材质，命名空间共用。
没有标签、没登记、或材质加载失败的面，退回这一层 `FloorAssetSpec` 的材质，再退回框架默认（墙是 `Asset/Building/Material/White`）。
写法见 `Core/map/building.md`“六面标签”，标签命名规则见 `Tools/Internal/Building/README.md`。单间房要换材质用 `RoomMod::SetSurfaceMaterial`。

## 楼体空隙填充（gapMaterial）
`std::string gapMaterial`：building 整块 quad 与楼体(body)之间空隙的地面材质软路径，空=不填充（默认）。Core 在 `Building::Layout` 拷贝成快照 `gapMaterialPath`（进存档）。

## 材质逐实例数据

主程序给材质提供两套不同的运行时数据：ISM 的逐实例数据（材质节点 `PerInstanceCustomData`，每个实例一份）和图元自定义数据（`CustomPrimitiveData`，每个组件一份）。这里只涉及前者。

| 用在哪些实例上 | 索引 | 值 |
|---|---|---|
| 外壳 cube/box：墙、地板、天花板、楼体空隙铺地（`SetSurfaceMaterial`的墙面/地面/天花板、`gapMaterial`都贴在这些实例上） | 0、1 | 建筑朝向的 cos、sin |
| | 2、3、4 | 楼体原点的世界 X、Y、Z（cm） |
| 窗（`windowSpecs.mesh`）和`outdoor`静态摆件、走`QueueShellProp`的整件模型（和外壳同类 ISM） | 0~4 | 占位默认值 `(1,0,0,0,0)`，不是楼体的朝向/原点 |
| | 5 | 所在房间的灯亮度 0~1；没有房间的窗（走廊）恒为0 |
| | 6 | 房间随机种子（按房间地址哈希，固定；没有房间为1） |

- 主程序的`M_Building`读0~4，从楼体角和一楼地面开始铺贴图（`Tools/Internal/Building/import_building.py`）；窗的玻璃材质`M_WindowGlass`读5、6控制亮灯和窗帘（`Tools/Internal/Props/import_props.py`）。给`SetSurfaceMaterial`/`gapMaterial`/`windowSpecs.mesh`的材质要保留同类对齐或窗的亮灯效果，就按同样的索引和单位读。自定义材质可以完全不用这些数据。
- 破碎后换上的发光假窗也是同样的0~6布局（`UForeverWindowFrameworkComponent`）。
- 没有写数据的实例（例如别处直接挂的普通 StaticMeshComponent）读到的 `PerInstanceCustomData` 是材质里设的 `const default`，不会自动带建筑朝向。

## 停车位映射 `parkings` / `AssignParking`

`std::map<std::pair<int,int>, std::vector<ParkingSlotSpec>> parkings`：(楼层, single room slot) → 这个房间用的停车位矩形列表；
`ParkingSlotSpec{parkingIndex(layout里parkings的下标), spacing(切分间距，地图单位), categories(可停种类), stocked, offRoad}`。
`AssignParking(level, slot, parkingIndex, spacing, categories)`是**新增的非虚成员**(仿`AssignRoom`)，不改任何现有虚函数/继承。
车位数=`floor(矩形沿垂直开口方向的边长/spacing)`，实际车位宽度>=spacing；`spacing<0`(约定-1)=整个矩形是一个车位(2026-11-22，只改Core的切分，没动头文件)；`spacing==0`=不生成。Basic里各停车场建筑在`AssignRoom(room_parking)`之后调用，
间距/种类由各建筑mod在`Layout()`里直接写明。
`ParkingSlotSpec::stocked`(默认false)：设为true时，Core切出的每个车位带`ParkingSlot::stocked`，
开局由`Traffic::InitStockedVehicles`预置一辆车(种类从`categories`里随机)，用于没有"主人"的载具——机场的飞机(`{"plane"}`)、港口的船(`{"boat"}`)，Core里不写死种类。
`ParkingSlotSpec::offRoad`(默认false)：true=这个车位**不接公路**(船位在水里、机位在停机坪上)，layout里不给它画车行连接，车位节点不进车行导航图，公路上的车开不进来也开不出去；Core切出的车位带`ParkingSlot::offRoad`(进存档)。默认的false=普通停车位，必须经layout的车行连接接进车行图。"接不接公路"按车位声明而不是按载具种类推：种类是mod自己起的字符串，Core不认识。
`AssignParking(level, slot, spec)`是直接给完整`ParkingSlotSpec`的重载(同样是非虚成员)，要指定`stocked`/`offRoad`时用——港口的船位、机场的机位都是`stocked=true, offRoad=true`；五个参数的`AssignParking`只是填好spec(两个标记都是false)再转给它。
CoreTest的route套件据此检查：`offRoad==false`的车位必须都在车行图里，`offRoad==true`的车位不能在车行图里。

## --skip 参数(2026-11-21)

所有`zone_*`/`building_*`mod都认`--skip`(config里写`"id --skip"`)：工厂层的`Assign`看到它就直接返回，该mod不再自己选地块；按权重的分布(`GetPower`/`AddCandidate`)和`CreateXxx`(预设创建)不受影响。mod本体不用处理它。
