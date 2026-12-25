# feature.h / .cpp

Dependence/map里所有"feature"的纯数据描述(spec)统一放在这一个文件里：门(`DoorSpec`)、窗(`WindowSpec`)、
植被(`TreeSingleSpec`/`TreeLineSpec`/`TreeAreaSpec`/`TreeRequests`)、路灯(`LampSingleSpec`等)、建筑装饰和房间家具。都是mod填写、Core读取的纯值类型，不含任何UE类型，
资产只是待加载的软路径字符串。以后map域再有新的spec也加在这里，按下面的格式各占一节，
不再一个spec一个文件。

## 门(`DoorSpec`)

### 职责

`DoorSpec`：一扇门"长什么样、谁能开"的纯数据描述，供`BuildingMod`/`RoomMod`/`ZoneMod`
共用，分别填在`doorSpecs`表（按layout标签`tag`索引）或`ZoneGateSpec.door`里。本身不含
任何UE类型，`blueprintPath`只是一个待加载的蓝图类路径字符串，和`BuildingMod::gapMaterial`
这类"纯数据，UE层按路径加载"的字段是同一个约定。

### 关键设计

- **`blueprintPath`为空=只是门洞，不放门**：这是门系统的核心设计，不是这个struct专属的——
  layout里没有标签的门洞不可选中，永远只是个洞；有标签但查不到对应`DoorSpec`、或者
  查到了但`blueprintPath`为空，同样只是个洞。只有`blueprintPath`非空才会真正创建Core的`Door`实例和UE的
  门Actor，见`Core/map/door.h`的`ResolveDoorSpec`。
- **门是蓝图Actor**：`blueprintPath`指向的蓝图必须继承`ADoorElement`。Core/Forever层只给出一个"开合度"(0~1，`openSeconds`秒走完)和往哪一侧开，门怎么动、模型/骨骼网格/动画类怎么配都由蓝图决定：给自带的`DoorMesh`选骨骼网格和动画类，或者重写`OnOpenProgressChanged`移动自己加的网格。`DoorSpec`没有网格/动画类字段。做法见`Source/Forever/Element/DoorElement.md`。
- **门洞高度(2026-12-18)**：`fixedHeight`>0时开到地面的门洞从地板起固定这么高(地图单位)，上面补成墙；没开到地面的洞不改。
- **门洞宽度(2026-12-18)**：`fixedWidth`>0时门洞固定这么宽(地图单位)，以 layout 门洞的中心为中心改宽度，挖墙和放门都按它；不管设没设，门洞都会被 Core 裁到所在那面墙的长度以内(`Source/Core/map/building.md`"门窗洞口")。
- **门的缩放**：`widthScale`/`heightScale`/`thicknessFollowsHeight`由`ADoorElement`用来缩放蓝图`DoorRoot`下的全部模型，缩放系数都是相对模型原始(关门姿势的包围盒)尺寸的倍数。`widthScale`默认0=让包围盒宽度匹配门洞宽度，非0=直接用；`heightScale`默认0=建筑/房间门匹配门洞高度、园区门(没有门洞高度)跟随宽度缩放，非0=直接用；`thicknessFollowsHeight`默认false=厚度跟随宽度缩放(平开/推拉门绕竖直轴转动，XY等比才不会让转开的门扇变形)，true=厚度跟随高度缩放(掀开的车库门)。这三个字段随DoorSpec一起存档。
- **`access`用`int`不用`DOOR_ACCESS_TYPE`枚举**：`DoorSpec`是纯数据配置（mod作者在`Layout()`/
  `SetProperty()`里手写的字面值），`DOOR_ACCESS_TYPE`枚举定义在`Core/map/door.h`——
  `Dependence`层不能反向依赖`Core`，所以这里用`int`（0=Open/1=Owner/2=Locked，和
  `DOOR_ACCESS_TYPE`的枚举值顺序保持一致），`ResolveDoorSpec`/`Map::CreateDoor`负责
  转换成真正的枚举。

### 依赖关系

- 依赖：无（纯值类型，只用`std::string`/`std::vector`；文件本身因为植被那一节include了`geometry.h`）。
- 被谁依赖：`Source/Dependence/map/building_mod.h`（`doorSpecs`表）、
  `Source/Dependence/map/room_mod.h`（`doorSpecs`表）、
  `Source/Dependence/map/zone_mod.h`（`ZoneGateSpec::door`）、
  `Source/Core/map/door.h`（`ResolveDoorSpec`读取这个struct决定要不要放门）。

### 补充说明
- `scriptModName`/`milestoneNames`只有`name`非空时才会被`Map::CreateDoor`读取，`name`
  为空的纯自动门这两个字段即使填了也不会生效，不是bug。

## 窗(`WindowSpec`，2026-12-17)

`WindowSpec{mesh, width, height, tile}`：一种窗"用哪个网格、标称多大"的纯数据描述，`BuildingMod::windowSpecs`按layout里窗洞的标签登记。
- `mesh`：静态网格软路径，空=不放窗(只是洞)。约定网格原点在洞口底边中点、墙厚正中，宽沿X、高沿Z，**-Y是室外一侧**。
- `width`/`height`：网格的标称洞口(地图单位，1=10米)。实际摆放时X、Z分别缩放到洞口宽/高(每块宽/格高除以标称值)，墙厚方向Y不变；原点在底边中点，所以随墙的朝向和缩放直接摆到洞口中心。
- `tile`：沿墙按`width`均分拼接(连排窗、橱窗、幕墙)，块数=`max(1, round(洞宽/width))`，每块宽=洞宽/块数。
- 窗和露台摆件、`outdoor` 静态模型走同一个常驻整件模型 ISM(`QueueShellProp`)，每个实例有7个逐实例数据：0~4是占位默认值`(1,0,0,0,0)`，5=所在房间灯亮度(0~1，走廊等没有房间的窗恒为0)，6=房间随机种子(按房间地址哈希，没有房间为1)。内置玻璃材质`M_WindowGlass`读5、6控制亮灯和窗帘；自定义窗材质按同样的索引读才有同样的亮灯行为(见`Forever_Mod/README.md`"材质的数据位")。窗带网格自己的碰撞，人和子弹都挡。
- 怎么生成实例见`Source/Core/map/building.md`"建筑窗"。

## 植被(`TreeSingleSpec`/`TreeLineSpec`/`TreeAreaSpec`/`TreeRequests`)

### 职责

植被请求的数据结构：单棵(`TreeSingleSpec`)、一排(`TreeLineSpec`，沿线段均匀种`num`棵，含两端)、
一片(`TreeAreaSpec`，两个对角围成的矩形内均匀随机种`num`棵)，统一存在`TreeRequests`里。mod只负责
"提请求"，Core把请求展开成一棵棵树，UE层统一渲染，见`Source/Core/map/vegetation.md`。
资产是`assetPath`+`animPath`(`common/mod.md`"资产路径规则")；静态网格合并渲染、有统一的风摆，骨骼网格和Actor按相机距离逐个生成，大片的树别用。

### 关键设计

- **三个宿主一视同仁**——`RoadnetMod`/`ZoneMod`/`BuildingMod`都有同样签名的
  `AddTreeSingle`/`AddTreeLine`/`AddTreeArea`(非虚工具方法，转发到各自的成员`TreeRequests trees`)，
  在各自的虚函数`LayoutTrees`里调用(整张地图生成完之后的最后阶段，见`Map::InitVegetation`)。
  Mod类的继承关系不变，`LayoutTrees`有默认空实现，不种树的mod不用管。
- **坐标统一用`PointParams`，参考系由宿主决定**：
  - 路网：整张地图(原点地图西北角，ratio相对地图宽高，不旋转)——写世界坐标就用`{0,x,0,y}`；
  - 园区：园区quad(原点西北角，+X东+Y南)，按"朝北"(大门在北)写，Core按大门方向+园区旋转换算；
  - 建筑：建筑quad(整块地，不是楼体footprint)，按"朝北"写，Core按建筑朝向+建筑旋转换算。
  园区/建筑按朝北写的好处是mod只写一份就适配四个朝向；矩形在旋转90°之后仍然沿宿主局部轴，
  Core在局部坐标里取矩形再整体旋转。
- **只记请求，不在mod里展开随机**——每棵树的随机旋转(绕Z轴0~2π均匀)、随机缩放(在请求的
  `scale`基础上乘一个均值1、σ=0.1、夹到[0.8,1.2]的高斯随机数)、"不种在水面/挖洞格子上"的
  过滤全部由Core统一处理，规则只有一份。
- **跨DLL安全**——mod只往自己对象的`trees`里写(`TreeRequests`的Add方法编译在Dependence里、
  链进各自DLL)，Core只按值拷贝/只读遍历，符合CONVENTIONS.md §4。num<=0或assetPath为空的请求直接忽略。
- **`assetPath`按`common/mod.md`"资产路径规则"**：静态网格进ISM合并渲染(每个网格一个ISM，有统一的风摆)；骨骼网格(`animPath`可给动画序列/动画蓝图)和Actor蓝图由`ForeverPropFrameworkComponent`按相机距离逐个生成，不合并、没有统一风摆，只适合零星几棵。静态网格树的每个实例还写有逐实例数据0=树根世界高度(cm)，内置树材质用它算离根高度；骨骼网格/Actor树不是ISM，材质读不到这项。

### 依赖关系

- 依赖：`map/geometry.h`（`PointParams`）。
- 被谁依赖：`roadnet_mod.h`、`zone_mod.h`、`building_mod.h`、`Source/Core/map/vegetation.h`。

## 路灯(`LampSingleSpec`/`LampLineSpec`/`LampAreaSpec`/`LampRequests`)

### 职责

路灯请求的数据结构，和植被同一套：单盏、一排(沿线段均匀放`num`盏，含两端)、一片(矩形内均匀随机`num`盏)。mod只"提请求"，
Core的`Lamps`展开成一盏盏灯(见`Source/Core/map/lamp.md`)，UE层逐盏生成Actor。

### 关键设计

- 与植被的区别：灯要由主程序调亮度、切远近，所以字段是`blueprintPath`(父类必须是`ALampElement`)；
  没有scale，换成`rotationDegrees`(宿主局部系下的朝向，度，0=+X逆时针，Core叠加宿主旋转)，同一个请求的所有灯朝向相同。
- 坐标仍是`PointParams`、参考系由宿主决定；目前只有`RoadnetMod`提供入口(`LayoutLamps`+`AddLampSingle/Line/Area`+成员`lamps`)。
- `num<=0`或`blueprintPath`为空的请求直接忽略；跨DLL规则同`TreeRequests`。

### 依赖关系

- 依赖：`map/geometry.h`（`PointParams`）。
- 被谁依赖：`roadnet_mod.h`、`Source/Core/map/lamp.h`。

## 建筑自定义模型(`DecorationSpec`)

### 职责

建筑mod在`Layout()`里用`BuildingMod::AddDecoration(spec)`指定在场景里放一个模型(比如一整栋
建筑的成品模型；静态网格、骨骼网格、Actor蓝图都行，见`common/mod.md`"资产路径规则")，给出位置/离地高度/缩放/旋转。位置和yaw按一个固定朝向(face=2)定义，实际朝向不同时自动旋转。

### 关键设计

- **朝向约定和楼层模板一致**：`position`是楼体局部的`PointParams`(xRatio,xOffset,yRatio,yOffset，原点
  在楼体左下角，ratio相对楼体宽高)，按face=2(`FACE_NORTH`，模板"原样"那个朝向)定义；Core在
  `Building::Layout()`里按建筑最终`direction`调`BuildingLayoutLibrary::InversePoint`换算——和
  .layout模板里的楼梯/房间用的是同一个函数，所以模型和楼层布局永远一起转。yaw按同一个旋转叠加
  (face0=+270°、face1=+90°、face2=0、face3=+180°)，再叠加建筑自身的世界旋转。
- `outdoor=true`：室外常驻的摆件(花坛、长椅)，并进外壳一样的常驻合批，远处也看得见、有碰撞；只对静态网格有效，对骨骼网格和Actor不起作用(Actor想在远处看见，见下面"骨骼网格和Actor")；默认 false=随近处LOD出现和拆除。
- `z`/`scale*`/`pitch`/`roll`不随朝向变化；缩放是资产原尺寸的倍数，不像楼梯那样按包围盒拟合。
- **骨骼网格和Actor**：建筑里的跟近处LOD出现和拆除，例外是自己定了显示距离的Actor(蓝图继承`SceneElement`且`loadDistance`非0，见`common/mod.md`"资产路径规则")——它不跟近处LOD，按自己的距离生成和销毁；园区、绿化区的按相机距离生成(`Source/Forever/Framework/ForeverPropFrameworkComponent.md`)。`animPath`给骨骼网格循环播放动画，例子是牧场的奶牛(`Source/Basic/map/building_ranch.md`)。
- 除上面两种(`outdoor`的静态网格、自己定了距离的Actor)之外只在建筑近处LOD显示，见`Source/Forever/Element/BuildingElement.md`。
- **铺地的高度**：建筑地块空隙铺地(`gapMaterial`)的上表面比楼体地面基准高19厘米(0.019地图单位)。标了`outdoor`的静态网格主程序会自动抬到铺地上面；Actor和不标`outdoor`的不会抬，要站在铺地上就自己把`z`加0.019。

### 依赖关系

- 依赖：`map/geometry.h`(`PointParams`)。
- 被谁依赖：`building_mod.h`(`decorations`)、`Source/Core/map/building.h`、`zone.h`(换算成`DecorationInstance`)。

## 建筑摆进房间的家具(`BuildingFurnitureSpec`，2026-12-07)

户型固定的建筑(别墅)自己知道每个房间在哪、该摆什么，不想让房间mod各摆各的，就在`Layout()`里用`BuildingMod::AssignFurniture(level, slot, spec)`直接往第`level`层第`slot`个single槽位的房间里摆。

- 位置和yaw跟`DecorationSpec`同一套约定：`position`是楼体局部`PointParams`、按face=2(模板原样)定义，Core按建筑最终朝向用`InversePoint`换算；yaw 0=模板里朝东(+x)、90=朝南(+y)，再叠加朝向和建筑旋转。和`DecorationSpec`不同的是`z`从**这一层的地板**起算。
- 网格约定同房间家具：原点在底面中心、+X是正面。
- `fixtureType`为空=纯家具：换算成`DecorationInstance`并进这个房间的`furniture`，之后和房间mod自己摆的家具完全一样(存档、ISM显示、碰撞盒)。
- `fixtureType`非空=固定物品(等同`RoomFixtureSpec`，比如能睡的床)：`scriptModName`/`milestoneNames`照`RoomFixtureSpec`的意思，Core在`Room::CreatePlacedAssets`里和房间mod自己`PlaceFixture`的一起建成`Asset`。
- 槽位上没有房间(没`AssignRoom`)的那几件被跳过。只支持single槽位，row切出来的房间、过道、露台上摆不了。
- Core不检查位置是不是真的落在那个房间里，摆在哪由mod自己负责；归到哪个房间只决定它跟哪个房间一起存档、固定物品的选项在进哪个房间时出现。

## 摆位实例(`DecorationInstance`)

- `DecorationInstance`：`DecorationSpec`按宿主(建筑/园区)最终朝向换算好的世界摆位，Core算好、UE层只读，
  建筑和园区共用。`x`/`y`/`z`地图单位，`yaw`弧度，`pitch`/`roll`度，`scale*`是资产原尺寸倍数，`animPath`照抄`DecorationSpec`(存档里紧跟`assetPath`写，没升存档版本)。

## 房间家具(`FurnitureSpec` / `RoomLayoutInfo` / `RoomOpening`)

房间mod在`RoomMod::Layout(info)`里用`AddFurniture(spec)`摆家具，Core换算成`DecorationInstance`存到`Room`(见`Core/map/room.md`"家具")。全部在**房间局部坐标系**下、单位是**米**(不是地图单位)：u沿正面墙(从房间局部原点角起)、v朝正面增大，yaw 0度=家具正面朝向+v(朝门/临路一侧)，+u方向是yaw -90、-u是+90、-v是180。

- `FurnitureSpec{assetPath, u, v, z, yaw, scaleX/Y/Z}`：`u`/`v`是家具原点(地面中心)的位置，`z`=离本层地面的高度(吊柜用)，`yaw`度，`assetPath`为空会被`AddFurniture`丢弃。家具网格约定：原点在底面中心、+X朝前(正面)、+Y朝右、+Z朝上(UE坐标)，单位米。
- `RoomLayoutInfo::blocked`(2026-12-16)：房间范围里不能摆东西的矩形(`RoomArea`，米)——本层的楼梯/电梯/坡道/走廊(屋顶楼梯间)/地板洞口/停车位，以及下一层通上来的楼梯和坡道口；已裁到房间内，可能互相重叠。`openAir`=露天，家具可以高过`height`。住宅、别墅的布局没用这两项。
- `RoomLayoutInfo{width, depth, height, doors, windows}`：`width`=沿u的墙长、`depth`=沿v的进深、`height`=层高(米)；`doors`/`windows`是`std::vector<RoomOpening>`，布局时必须避开(`room_flat`的做法见其md)。
- `RoomOpening{wall, a0, a1, z0, z1, tag}`：`wall`是`ROOM_WALL_FRONT/BACK/U_MIN/U_MAX`(v最大的墙/v=0的墙/u=0的墙/u=W的墙)，`a0..a1`是沿这面墙的范围(FRONT/BACK墙上是u，U_MIN/U_MAX墙上是v)，`z0..z1`离地面高度，`tag`是layout里门窗洞的标签。由`Room::BuildLayoutInfo()`从`WallHole`换算。

## 房间mod放的物品：`RoomAssetSpec` / `RoomFixtureSpec`(2026-11-26)

紧挨`FurnitureSpec`，坐标约定和它完全一样(房间局部米、原点在角上、yaw度且0=朝+v)。mod用`RoomMod::PlaceAsset`/`PlaceFixture`写进自己的vector，Core只读。

- `RoomAssetSpec { assetType; count; u, v, z, yaw; }`：由`AssetMod`生成的普通物品。`z`是物品**底面**离地板的高度(网格原点不一定在底面，
  UE层第一次生成实体时按包围盒抬高)。`count`是这一件的堆叠数量。
- `RoomFixtureSpec { type; assetPath; u, v, z, yaw; scaleX/Y/Z; scriptModName; milestoneNames; }`：没有`AssetMod`的固定物品。
  网格约定同家具(原点在底面中心、+X朝正面)。`type`是这类东西叫什么(脚本里的`$$self.type`，也用来拼名字)；脚本描述两项都空就没有脚本。
  弹选项的检测盒不在规格里：UE层取网格包围盒向外扩一圈。阻挡和家具同一套：用网格资产自带的简单碰撞(见`Forever/Element/FurnitureCollision.md`)，资产里没有简单碰撞就不挡人。
