# basic.cpp

## 职责

`Basic.dll`的**运行时导出入口**：把Basic里所有默认mod(地形/路网/分区/建筑/绿化/组合/房间/姓名/调度/工作/组织/脚本/产品/仓库/工坊/线路/站点/载具/资产/应用/小游戏/武器/党派/服务，共24个concept)按concept注册进各自的`Factory`。没有对应的`basic.h`。

## 关键设计

- **Basic是运行时DLL**：编译为`DynamicLibrary`(`Basic.dll`)，由`Config`/`ModLoader`根据`config.json`的`dll_paths`在运行时扫描加载，**不静态链进`Forever.Build.cs`**，只`#pragma comment(lib, "Dependence.lib")`。和`Forever_Mod/*`的外部mod走同一套加载机制，见`Source/Basic/README.md`。
- **每个concept三个导出函数**(`extern "C" __declspec(dllexport)`)：`GetMod<Concepts>()`返回本DLL提供的mod id列表(`static vector<string>`)，`RegisterMod<Concepts>(Factory*)`把creator/deleter(以及`Assign`/`GetPower`/`GetCategory`/`AssignRoads`这类static函数指针)注册进Factory，`FinishMod<Concepts>(Factory*)`是注册完成后的收尾钩子(目前全为空)。
- **creator接收参数字符串**：签名是`(const std::string&)`，所有creator都会收到参数串，实际解析的mod：地形`terrain_ocean`/`terrain_mountain`/`terrain_river`(`--skip`)、`terrain_file`(`--path`)；路网`roadnet_jing`(`--length`)、`roadnet_checkboard`(`--merge`/`--bridge`/`--min`/`--max`)、`roadnet_file`(`--path`)；线路`route_bus`/`route_train`/`route_air`(`--skip`)；载具五款私家车(`vehicle_supercar`/`vehicle_sedan`/`vehicle_fastback`/`vehicle_offroad`/`vehicle_bug`)、`vehicle_bus`/`vehicle_train`/`vehicle_plane`/`vehicle_boat`/`vehicle_speedboat`，资产`asset_burger`/`asset_grenade`/`asset_book`/`asset_clothes_cheap`/`asset_clothes_luxury`，武器`weapon_pistol`/`weapon_camera`都读`--script a,b`追加剧情脚本；其余忽略。各mod的参数写在各自的`.md`的`## 参数`里；参数传递约定见`CONVENTIONS.md`第5节，解析统一用`ModArgs`(`Dependence/common/mod.h`)。
- **依赖(2026-12-05分成两种)**：每个mod id自己声明依赖的mod id列表，id按字符串匹配、不区分concept(mod id全局唯一，见`CONVENTIONS.md`第5节)。
  两个导出：`GetModDependencies()`=**存在依赖**(开局/读档校验，配置界面标红、锁定)，`GetModConsumptions()`=**消费依赖**(不校验，配置界面标黄)，
  区别见`Dependence/common/mod.md`"依赖的两种"。**存在依赖不要成环**：A依赖B、B又依赖A会让两个都启用后互相锁定，配置界面里哪个都关不掉(ModTest会查；消费依赖不锁定，不受限制)。
  依赖声明全不全没有测试兜底(ModTest只查被依赖的id存在、存在依赖不成环)，改mod时要对着下面的判定标准自己核对。

  **先看有没有引用**：只有代码里确实点名了另一个mod才算——字符串id或`Xxx::GetId()`(`AssignRoom`/`AssignElevator`的room、component、script id，
  `stationMod`/`storageType`/`manufactureTypes`/`productType`/`weaponType`/`ammoType`/`vehicleType`/`scriptModName`，组织要求的`component_*`/`room_*`类型和生成的岗位id，
  配方里的`product_*`，园区的内部建筑id)；线路按`stationType`匹配站点、仓库按`categories`匹配产品、河按地形串找山也算。

  **再分两种**(问"它不在的时候我这个mod会怎样"；Core对缺失的mod一律跳过或打警告，几乎不抛异常，所以不能拿"会不会崩"判断)：
  - **存在依赖**——生成出来也是坏的：楼→自己`AssignRoom`的Room/Component(空楼)、`room_empty`占位槽、按tag分配的退化房间(按tag抽到的房间不算)；带tag的房间→自己声明的component；Zone→内部楼(一圈空围墙)；
    组织→岗位(没人上班的空壳)；`*Manufacture`→产出的Product(产能0)；线路→`vehicleType`车辆(轨道照修、没车)；武器→弹药资产(不能换弹)；
    武器资产→`weaponType`武器(用不了)。
  - **消费依赖**——只是不会生成/少一种来源/少点东西：河→山(没有山就没有河)；组织→要求的Component/Room(没有这种楼组织就不成立)；
    `*Manufacture`/`ShopStorage`/`RestaurantStorage`→生成它们的房间(只从房间的`manufactureTypes`/`storageType`生成，同一种工坊可以开在几种房间里)；
    `BurgerProduct`→原料(缺了按缺口外购，照样生产)；`*Storage`→按标签匹配的产品；线路→`stationType`站点(一个站都匹配不到就不生成)；
    火车站/机场站点→带`stationMod`的楼(公交站是路边站，不消费楼)；`BurgerAsset`→`productType`(商店不卖)。
  - **方向**：被生成在宿主里的一方声明(工坊消费房间、站点消费楼)，宿主不反过来声明(房间缺了工坊只是少条产线)。

  **没有列入的软引用**：`Ocean`、两个Roadnet、`TrainRoute`会按字符串比较`terrain_mountain`/`terrain_ocean`/`terrain_river`来绕开或穿越，对应地形不存在时只是比较不命中，
  连"少生成点东西"都算不上，所以不写。`milestoneNames`里的`asset_test`/`entity_event`/`job_*`等是`Resource/Story`里的脚本名，不是mod id。
  `Basic`里所有脚本都不指定`scriptModName`(没有ScriptMod，逻辑全在里程碑文件里)，所以不依赖任何脚本mod。小游戏和各App不引用其他mod，没有列依赖。
  **闭环**：`Basic`只依赖`Empty`的占位`room_empty`和`component_empty`，不引用`Sample`/`Wxdj`/`Yuanshen`/`Tutorial`里的任何id；`Empty`的23个占位mod里只有`room_empty`存在依赖`component_empty`，其余互不依赖。
- **每个mod单独一组`.h/.cpp/.md`，文件名=mod id**(如`building_residence_high.*`、`zone_residence.*`、`room_shop.*`)，放在对应domain目录下。只有占位mod用`<concept>_basic`(`script_basic`/`scheduler_basic`)。mod id不能等于`<concept>_factory`(如曾经的`component_factory`，后来改名`component_manufacture`/`organization_manufacture`，2026-12-08又按农场/牧场/汉堡厂拆成`component_farm`等)，否则`basic.cpp`里`#include "map/component_factory.h"`会优先命中同目录的这个mod头文件、而不是Dependence的Factory头文件。多个mod共用的辅助函数放`<concept>_common.h/.cpp`(`route_common`/`station_common`/`organization_common`/`service_common`)；各mod自己的`#define`测试配置不共用，各存一份(如`ZONE_KIT_*`在三个园区文件里各一份)，以后各自改。
- **creator是无捕获lambda**(转成裸函数指针)，deleter同理，见`Dependence/*/*_factory.md`的跨DLL约束。
- 新增一个默认mod要改这里三处：依赖表(如有)、`GetMod<Concepts>`列表、`RegisterMod<Concepts>`；还要在`config.json`对应的`<concept>_mods`数组里启用。载具的完整流程见`Forever_UE/Tools/Internal/VehicleRig/README.md`。
- **房间内饰**：除`room_villa`外每个房间mod都有`Layout()`，公共房间共用布局库`map/room_furnish.*`(不是mod)，尺寸表`map/room_furniture_catalog.h`由`Tools/Internal/Furniture`生成。新增11个房间：`room_station_lobby`/`room_ticket_hall`/`room_security`/`room_checkin`/`room_arrival`/`room_baggage`/`room_airport_office`/`room_port_hall`/`room_port`/`room_roof`/`room_terrace`，车站、机场、港口、办公楼不再用一堆`room_empty`占位；住宅(别墅除外)、办公、商业楼加了屋顶房间。
- **建筑外观**：建筑mod共用两个库(都不是mod)：`map/building_style.*`登记自制材质、成套外墙配色和室内默认材质，`map/building_yard.*`在室外空地摆花坛、长椅等(园区也用；机场、港口不摆)。`map/building_yard_paths.h`是室外摆件要避开的占地和通路表，由`Tools/Internal/Building/yard_paths.py`从一楼模板生成，不要手改。材质清单和模板标签规则见`Tools/Internal/Building/README.md`。

## 依赖关系

- 依赖：`Dependence`下所有`*_factory.h`、`Basic`下各mod自己的头文件(`<mod id>.h`)。
- 被谁依赖：`Core/common/loader`在运行时按符号名(`GetMod*`/`RegisterMod*`/`FinishMod*`/`GetModDependencies`)`GetProcAddress`调用它。

## 视频公司
`organization_video_company`(认领1~2个`component_office`，日薪250元，提供质量0.1/单价15元的`video`服务，产能=在岗人数x100份/天)+`job_video_maker`(`room_office`，每天上下班时间在9:00~11:00/18:00~22:00之间随机，脚本`Resource/Story/job_video_maker.script`)。见各自的.md。

## 党派与会议室
`polit/party_republican`(共和党：较高的税和福利、较低的移民目标比例)、`polit/party_democratic`(民主党：较低的税和福利、较高的移民目标比例)，共用工具`polit/party_common`；每个党12名党员、每月1号12:00~15:00党代会，提议目标值是文件顶部宏。`map/room_meeting`+`map/component_meeting`是党派会议室(双拼twin住宅楼1、2楼的single槽)。注册走`GetModParties/RegisterModParties/FinishModParties`。政治域设计见`Core/polit/polit.md`，config.json的`party_mods`启用。
