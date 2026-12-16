# building_mohar.h / building_mohar.cpp

## 职责

`MoharBuilding`(`building_mohar`)：用`AddDecoration`放一个成品建筑模型(Mohar)，并和楼层/房间系统融合。2026-12-09 从内置的Basic搬进Test mod组，当作"外部mod自带建筑+layout+UE资产"的测试用例。

## 放在哪

- 代码：`Forever_Mod/Test/Cpp/Test/building_mohar.{h,cpp}`，编进`Test.dll`；`mod_test.cpp`导出`GetModBuildings`/`RegisterModBuildings`/`FinishModBuildings`注册它，`GetModDependencies`声明依赖Basic的`component_residence`、`room_empty`(按id跨dll依赖)。
- layout：`Forever_Mod/Test/Resource/3rdparty_mohar_{fg1,fu2,fu3,fu4}.layout`，靠`config.json`的`resource_paths`里有`Forever_Mod/Test/Resource`才找得到。
- UE资产：Test迷你工程的插件`Forever_Mod/Test/UE/Test/Plugins/Test/Content/Mohar/{StaticMeshes,Materials,Textures}`，游戏里挂载成`/Test/Mohar/...`(编辑器/PIE直接挂插件目录，`resource_paths`里要有`Forever_Mod/Test/UE/Test`或它的`Plugins`；打包版用`pak.bat`打的`Test.pak`)。搬家脚本`Forever_Mod/Test/UE/Test/Scripts/move_mohar.py`，只读校验`verify_mohar.py`。
- `MoharBase`的父材质是插件自己的`/Test/Mohar/Materials/M_MoharGround`(2026-12-16 起，原来借用主程序的`BasicAlign`)：只做顶面投影，世界XY按每实例数据0/1(地块旋转的cos/sin，同主程序外壳)转到地块方向，除以`TileSize`取UV，采样`Color`/`Normal`/`ORM`三个贴图参数。其余三个材质的父材质是引擎`InterchangeAssets`插件里的。

## MoharBuilding

`building_mohar`：用`AddDecoration`放`/Test/Mohar/StaticMeshes/mohar`成品建筑模型，同时和框架自带的楼层/房间/行人导航融合。所有尺寸都是从导出的FBX实测的(2026-12-06/07)，写成文件顶部的`MOHAR_*`宏。

- **坐标约定**：宏按"朝北"(face=2，大门在北墙)定义、相对模型原点，+X东、+Y南，单位是资产单位(资产单位×缩放=厘米)。模型转了`MOHAR_YAW=-90`之后：朝北X = 资产y，朝北Y = -资产x(资产+x是北)。其余朝向按`InversePoint`同一套旋转换算，朝东/西时宽进深互换。
- **楼体footprint**：`MOHAR_BODY_*`(58201×58002资产单位) = z=0处的底座(资产x -28390~29612、y -30760~27441)，和底座严格对齐(2026-12-07)：gap铺在楼体矩形外面，楼体比底座大的话两者之间会空出一圈既没有gap也没有底座的地方。南侧阳台/屋顶露台和北侧楼梯平台悬挑出底座最多57cm(0.06缩放)，房间矩形裁到楼体边上；这点悬挑比角色胶囊体半径大不了多少，站到栏杆边也不会完全离开楼体检测盒。楼体放在地块正中；模型的`DecorationSpec::position`是模型原点相对楼体中心的位移。远处LOD的灰方块、进出建筑的检测盒都是这个范围。
- **xy缩放自适应**：缩放 = min(`MOHAR_SCALE_XY_MAX`=0.06, 地块宽×1000/楼体宽, 地块进深×1000/楼体进深)，楼体(=底座)正好放得进建筑quad，地块够大时封顶在0.06(约34.9m见方)不再放大。z缩放固定`MOHAR_SCALE_Z=0.04`。
- **层高**：4层，层间分界线取在模型楼板厚度的正中间(`MOHAR_FLOOR2_Z`=13300、`MOHAR_FLOOR3_Z`=24100、`MOHAR_FLOOR4_Z`=33700)，四楼(屋顶露台)的顶`MOHAR_TOP_Z`=49260=屋脊最高处46760再高1m；乘z缩放是5.32m/4.32m/3.84m/6.224m。各层地板面在2840/13640/24440/34040(一楼地板比地面高1.14m，是台基)。
- **楼层模板**：`3rdparty_mohar_fg1/fu2/fu3/fu4.layout`，矩形和导航节点全是楼体范围内的纯比例(偏移全0)，xy缩放怎么变都贴合。房间(single)分界线落在模型的墙中线上，个数写在`MOHAR_FLOOR1..4_ROOMS`(2/3/7/1)，改模板时同步改：
  - fg1：主厅、翼(主厅和翼之间没有墙，按主厅北墙的延长线分)；门廊是corridor。
  - fu2：主厅、翼、露台(北侧+东侧，楼梯到达的那块)。
  - fu3：西侧三间(西南/西中/西北)、东侧两间(东南/东北)、东露台、北露台；走廊和南廊是corridor。
  - fu4：屋顶露台；楼梯间是corridor。
  - 门廊/走廊/南廊/楼梯间这些过道不做房间(用户要求，2026-12-07)，在模板里写成`corridors`，只占位，没有Room和触发盒。
- **行人导航**：四个模板都画了`pedestrianNavigation`(只有node和node-node/node-single连接，节点带`height`=所在面的高度占层高的比例)，路线是模型里真正走得通的：
  - 北侧路 → 底座 → 台基台阶 → 门廊 → 主厅北墙上的门(资产x=6675，y -7700~-5000) → 主厅/翼；一二楼的门在同一个位置。
  - 门廊东侧下台基 → 室外楼梯A(楼体东北角：先向北上到平台z=8500，再折回向南上到二楼北露台)。
  - 二楼露台东侧 → 室外楼梯B(贴着东墙向南的直梯) → 三楼东露台。
  - 三楼东露台 → 东侧两间的门(都开在东墙)；东露台 → 北露台 → 走廊北端的门 → 走廊 → 西侧三间(西南间要从西中间穿过去)；走廊里的楼梯C向南上到四楼楼梯间 → 东墙上的门 → 屋顶露台。
  - 上下层靠`upstair`/`downstair`端点配对。房间自己的导航节点是Core自动放在房间矩形中心、高度=该层底面(一楼房间的节点因此比台基上的地板低1.14m)。
  - 二楼南侧/东南侧那条阳台在模型里没有门通过去，没接导航。
- **模板怎么生成的**：一次性脚本(不在仓库里)把模型的近水平面栅格化成"每格有哪些高度的面"、把墙/栏杆/门扇体素化当阻挡，从北侧地面按"台阶≤46cm、净高≥1.6m"泛洪出可达区域；房间和导航节点在资产坐标里手写，每条导航线每100单位采样一次，必须全部落在可达面上才输出。模型或房间划分要改时照这个思路重做。
- **房间全是`room_empty`**，挂在同一个`component_residence`下：模型自带陈设，不让`room_flat`再摆家具；房间只划分范围(触发盒)、当导航终点。因此这栋楼不提供居住容量。
- 每层的`FloorAssetSpec::buildShell`由`MOHAR_FLOOR1..4_BUILD_SHELL`控制，**都是false**(框架不画墙壁/地板/天花板，房间和Room碰撞盒照常生成)；核对某层范围时把那一层临时改成true。
- **gap材质**：`MOHAR_GAP_MATERIAL`=`/Test/Mohar/Materials/MoharBase`(父`M_MoharGround`，`TileSize`=3000)。贴图`T_MoharBase_{B,N,ORM}`(2048²)是从模型图集`mohar_texture_1/3/2`里底座顶面那块UV(列5168~6840、行2254~4264)的中间裁出世界里25000×25000资产单位的一块，缩到1024²再2×2镜像拼成无缝(法线镜像时对应通道取反)；一张贴图代表50000资产单位，0.06缩放下是30m。原图集的金属通道恒为255，铺石不该是金属，ORM的B通道置0。

- Mohar现在只有这一个建筑mod在用(2026-12-07)：低密度住宅`building_residence_low`原来拷贝了这份布局，已经换成别墅模板，不用再两边同步。

- 走权重CDF：`GetPower`在高密度住宅区(`AREA_RESIDENCE_HIGH`)是0.5，在低密度住宅区(`AREA_RESIDENCE_LOW`)是0.1(2026-12-07加，和权重1的别墅一起竞争)，其余分区0；`RandomAcreage`在3000~8000之间；`config.json`的`building_mods`里要有`"building_mohar"`，`dll_paths`里要有Test的dll目录。

## 依赖关系

- 依赖：`Forever_UE/Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；Basic里的`component_residence`、`room_empty`(按id引用，依赖表在`mod_test.cpp`)。
- 被谁依赖：没有。
