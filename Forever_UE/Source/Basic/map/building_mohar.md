# building_mohar.h / building_mohar.cpp

## 职责

`MoharBuilding`(`building_mohar`)：Mohar：用AddDecoration放一个成品建筑模型(3rdParty/Mohar)，并和楼层/房间系统融合，详见building_*.md。

## 关键设计

- **"一个本体独占一个mod实例"模型**：`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`/`GetPower`/`Assign`全是不需要实例的static方法，通过`BuildingFactory::RegisterBuilding`注册；楼层/房间等实例级数据都在非static的`Layout()`里设。
- **`direction`兜底**：`direction`对显式占位是真实方向，权重CDF/`FillRemainder`落地时是`-1`。住宅/商店/工厂/Mohar的`Layout()`先从`boundaryRoads`里随机挑一个有真实边界路的方向回写(行人/车辆导航的"outside"端点要靠它找到该连的路，见`building_mod.h`的`Layout()`注释)；之后按`quad`尺寸/长宽比算一个偏好方向，**只有偏好方向在`boundaryRoads`里确实有非空条目时才采用**，否则保留兜底方向。
- **`GetPower(AREA_TYPE)`限定分区类型**：住宅/商店/工厂分别只在住宅/商业/工业三档分区返回`1.f`，否则会在别的分区和其它类型一起参与`FillRemainder`的权重CDF竞争而混入。没有对应建筑类型的分区(目前办公区，除中心lot被火车站/机场/园区占用外)保持空地，属预期。分区由路网生成，见`roadnet_jing.md`。
- **火车站/机场/Mohar的`Layout`依赖`RoadnetMod`之外的约定**：`stationMod`字符串指向`traffic/station_*`里的StationMod。

## 三档密度与办公楼

- `GetPower`只在对应类型和密度的分区返回`1.f`：`AREA_{RESIDENCE,COMMERCE,INDUSTRY,OFFICE}_{HIGH,MIDDLE,LOW}`。

## MoharBuilding

`building_mohar`：用`AddDecoration`放`3rdParty/Mohar`成品建筑模型，同时和框架自带的楼层/房间/行人导航融合。所有尺寸都是从导出的FBX实测的(2026-12-06/07)，写成文件顶部的`MOHAR_*`宏。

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
- **房间全是`room_empty`**，挂在同一个`component_residence`下：模型自带陈设，不让`room_residence`再摆家具；房间只划分范围(触发盒)、当导航终点。因此这栋楼不提供居住容量。
- 每层的`FloorAssetSpec::buildShell`由`MOHAR_FLOOR1..4_BUILD_SHELL`控制，**都是false**(框架不画墙壁/地板/天花板，房间和Room碰撞盒照常生成)；核对某层范围时把那一层临时改成true。
- **gap材质**：`MOHAR_GAP_MATERIAL`=`/Game/3rdParty/Mohar/Materials/MoharBase`(父`BasicAlign`，`TileSize`=3000)。贴图`T_MoharBase_{B,N,ORM}`(2048²)是从模型图集`mohar_texture_1/3/2`里底座顶面那块UV(列5168~6840、行2254~4264)的中间裁出世界里25000×25000资产单位的一块，缩到1024²再2×2镜像拼成无缝(法线镜像时对应通道取反)；一张贴图代表50000资产单位，0.06缩放下是30m。原图集的金属通道恒为255，铺石不该是金属，ORM的B通道置0。

- Mohar现在只有这一个建筑mod在用(2026-12-07)：低密度住宅`building_residence_low`原来拷贝了这份布局，已经换成别墅模板，不用再两边同步。

- 走权重CDF：`GetPower`在高密度住宅区(`AREA_RESIDENCE_HIGH`)是0.5，在低密度住宅区(`AREA_RESIDENCE_LOW`)是0.1(2026-12-07加，和权重1的别墅一起竞争)，其余分区0；`RandomAcreage`在3000~8000之间；`config.json`的`building_mods`里要有`"building_mohar"`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类)、`common/utility.h`(`GetRandom`)；用字符串引用`room_*`/`component_*`里各类型的id(Basic层文件间不互相`#include`)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModBuildings`注册七个类型，依赖表声明所需的component/room/script)；`zone_*.cpp`(`Residence{High,Middle,Low}Zone::Layout()`内部建筑分别引用`building_residence_{high,middle,low}`)；`traffic/station_*`(火车站楼/机场楼的`stationMod`指向`station_train`/`station_air`，依赖表里是站点依赖楼，楼不依赖站点)。
