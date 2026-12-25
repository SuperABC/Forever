# Forever_Mod

外部Mod目录，每个子目录是一组独立的纯Win32 DLL mod，运行时由`Config`/`ModLoader`按`config.json`的`dll_paths`发现并加载。
每组根目录的`README.md`是给玩家看的说明(怎么配置、每个mod接受什么参数)，见下文"每组的README.md"；下面是给开发者的概览：

- `Sample/`——示例mod组(外部mod的完整例子，也是开发时的试玩剧情；根目录`Test.bat`编译并用ModTest自测)，详见`Sample/README.md`、`Sample/Cpp/Sample/script_sample.md`：
  - `Sample/Cpp/Sample/`(`Sample.dll`)：`SampleScript`(id `script_sample`)，把`Sample/Resource/sample.script`的`control`占位符换成控制随机市民。另有教堂`ChurchBuilding`(id `building_church`，见`Sample/Cpp/Sample/building_church.md`)：外部mod自带建筑+layout(`Sample/Resource/church_hall_fg.layout`)+UE资产(插件里的`/Sample/Model`)的例子；摩天轮`FerrisBuilding`(id `building_ferris`，见`building_ferris.md`)：整座是一个会动的Actor蓝图、自己定显示距离的例子。
  - `Sample/UE/Sample/`：迷你UE工程，用于制作载具蓝图等UE资产并打成pak(见下文)。
- `Yuanshen/`——原神角色剧情mod组，详见`Yuanshen/README.md`、`Yuanshen/Cpp/Yuanshen/building_yuanshen.md`：
  - `Yuanshen/Cpp/Yuanshen/`(`Yuanshen.dll`)：`YuanshenBuilding`(id `building_yuanshen`，中心lot里自适应贴角的6x6、14层)和空壳`YuanshenScript`(id `script_yuanshen`)，配`Yuanshen/Resource/ys.script`。
  - `Yuanshen/UE/Yuanshen/`：迷你UE工程，插件`Yuanshen`里是角色头像贴图(挂载成`/Yuanshen/<名字>`)，`pak.bat`打成`Plugins/Yuanshen_Pak/Yuanshen.pak`。
- `Wxdj/`——五行斗诀：`WxdjBuilding`(id `building_wxdj`，中心lot唯一的6x6三层楼)，没有ScriptMod(`main_story`用`script_empty`)，剧情全在`Wxdj/Resource/Wxdj.script`；另有`WxdjPuzzle`(id `puzzle_wxdj`，回合制战斗小游戏，战斗内核在`Wxdj/Cpp/Wxdj/battle/`，招式表`Wxdj/Cpp/act/xiaohua.txt`)，开局由脚本`start_puzzle`触发。详见`Wxdj/README.md`。
- `Tutorial/`——新手教学mod组，只放只在新手教学里用的mod，详见`Tutorial/README.md`：
  - `Tutorial/Cpp/Tutorial/`(`Tutorial.dll`)：`SmallTerrain`(id `terrain_small`)/`SmallRoadnet`(id `roadnet_small`)，由`Forever_UE/Tools/MapEmbed`把`Forever_UE/Resource/Mod/Basic/small.terrain`/`small.roadnet`内嵌进代码生成(勿手改，见各自`.md`)，效果同`terrain_file`/`roadnet_file --path=<small.*>`；`TutorialApp`(id `app_tutorial`)是手机上的"新手教程"App(按键表和各系统简介，见`app_tutorial.md`)；`TutorialGuideScheduler`(id `scheduler_tutorial_guide`，权重0)是向导林夏专用的Scheduler，只挂`tut_guide.script`(被玩家打伤/打死时指责、死后复活)，不带测试选项和受伤逃跑；`TutorialSparringScheduler`(id `scheduler_tutorial_sparring`，权重0)是练枪陪练周强/吴明专用的，只挂`tut_sparring.script`(打倒后4秒在停车场复活)。
  - `Tutorial/Resource/`：`config_tutorial.json`(菜单"读取配置"加载，只用`Basic`+`Empty`+`Tutorial`三个dll里的mod，`main_story`是`script_empty`)；主线`tutorial.script`(按章节串起来的里程碑链，正在等待的那步写`goal`/`description`，Tab暂停页显示；第一批写到第5章"走出大楼")；中继脚本`tut_asset`/`tut_weapon`/`tut_car`/`tut_bus`/`tut_train`/`tut_boat`/`tut_plane`，config里用`--script`挂到对应mod上，把只发给实体自己脚本的事件(使用/扔/拖拽物品、开火、上下车、进站)转成`global_message`发给主线。"走到某处"由主线每秒轮询`$$system.player.address`/`building`/`vehicle`。
- `Empty/Cpp/Empty/`——23个concept(24个里除Weapon外)各一个`Empty<Concept>`(id为`<concept>_empty`)，用来验证`config.json`按mod id配置的命令行式参数能一路传到mod：构造函数直接接收参数字符串，拼进`GetName()`，详见`Empty/README.md`、`Empty/Cpp/Empty/empty_mods.md`。

## 目录结构约定

每个mod组(`Sample`、`Yuanshen`、`Wxdj`、`Tutorial`、`Empty`)是`Cpp/`(每个具体mod一个`.vcxproj`,产出`DynamicLibrary`)+
`Resource/`(资源文件，没有资源的组如`Empty`可以没有)两部分，加上根目录给玩家看的`README.md`,一个`.sln`引用该组下所有`.vcxproj`。需要UE资产的mod组另带一个迷你UE工程(`Sample/UE/Sample`)。

## 每组的README.md

每个mod组的根目录(和`Cpp/`、`Resource/`并列)必须有一份`README.md`，**写给玩家看**：程序不读它，玩家不看代码也能知道这组mod怎么配、每个mod接受什么参数。
`Cpp/`下按代码文件写的`.md`是给开发者的，两者不混写。Basic不在这里，它的参数表在`Forever_UE/Source/Basic`各mod自己的`.md`里。

**结构**：
- 开头一段简介：玩家视角，这组mod是干什么的。
- `## 安装`：`dll_paths`/`resource_paths`加哪些目录、`story_scripts`/`main_story`怎么填、要不要UE插件/pak、示例配置在哪。
- `## 通用参数`：对这组mod有效的通用参数(`--seed`；有建筑/园区时加`--skip`)。
- 每个mod id一节，标题固定写成``## `mod_id` 中文简称``，写这几项：
  - 写在哪个`*_mods`列表；
  - 在游戏里做什么(玩家视角)；
  - 参数：有专有参数就列表格(参数、类型、默认值、范围、作用)，没有就写"无专有参数"和可用的通用参数；容易踩坑的组合要写明(比如只靠主动摆放的楼加`--skip`就不生成)；
  - 使用前提(要什么样的路网/地块、`map_size`等)；
  - 脚本接口(小游戏的`start_puzzle`参数和返回值、主线mod要求的占位符等)；
  - 用到的资源文件。
- `## 资源文件`：`Resource/`里每个文件是什么。

**不写dll里已经有的东西**，否则改了代码README就对不上：
- 依赖列表(`GetModDependencies`，菜单会联动启用、缺了报错)；
- `GetName()`/`GetDisplay()`的名字格式；
- getter返回的固定数值(占地、权重、优先级、地图颜色、楼层数、载具种类等)；
- 类名、源码文件、实现细节(写进`Cpp/`下的开发者文档)。

**和代码保持一致靠人工**：增删mod id、增改参数(`ModArgs`读的每个键)、改资源文件或配置要求时，同一次提交里改README。

## 每个mod `.vcxproj`必须遵守的约定

- `ConfigurationType`为`DynamicLibrary`,只配置`Debug|x64`/`Release|x64`两个配置(不像旧
  工程那样保留Win32配置)。
- `IncludePath`只指向`Forever_UE/Source/Dependence`及其`common`子目录,**不指向
  `Forever_UE/Source/Core`**——Mod只依赖Dependence接口层,这也是为什么
  `<Concept>Factory`必须和`<Concept>Mod`同放在Dependence(见
  `Forever_UE/Source/Core/README.md`),不能放在Core。
- `LibraryPath`指向`Forever_UE/x64/<Config>`,`.cpp`里`#pragma comment(lib, "Dependence.lib")`。
- **`RuntimeLibrary`必须和`Forever_UE/Source/Dependence/Dependence.vcxproj`一致**
  (`MultiThreadedDebugDLL`/`MultiThreadedDLL`)——CRT不匹配是"`LoadLibrary`成功但跨DLL调用
  崩溃"的典型原因。
- `OutDir`显式设为`$(ProjectDir)..\x64\$(Configuration)\`,即
  `Forever_Mod/<ModGroup>/Cpp/x64/<Config>/<ModName>.dll`——`Forever_UE/Resource/Config/
  config.json`的`dll_paths`按mod组根目录配置(相对config.json自身路径,如
  `"../../../Forever_Mod/Sample"`),由`Config::AddDllPath`递归扫描到这个子目录。

## 每个mod DLL必须导出的三个函数

以`Building`概念为例(其余概念符号名把`Buildings`换成对应复数,参见
`Forever_UE/Source/Dependence/common/mod.h`的24个concept符号表):

```cpp
extern "C" __declspec(dllexport) void* GetModBuildings();                    // 返回该dll提供的static id列表
extern "C" __declspec(dllexport) void RegisterModBuildings(BuildingFactory*); // 把自己注册进传入的Factory
extern "C" __declspec(dllexport) void FinishModBuildings(BuildingFactory*);   // 注册收尾(目前空实现,留作Hook)
```

`RegisterModBuildings`里注册的creator/deleter必须成对来自同一个mod DLL(如
`[](const std::string&) -> BuildingMod* { return new XxxBuilding(); }`配
`[](BuildingMod* b) { delete b; }`)——宿主的`Factory::Destroy<Concept>`会通过这对函数指针
释放对象,保证分配和释放发生在同一模块,不能宿主直接`delete`一个mod `new`出来的对象。

**参数直接交给creator,不经过任何"创建后"钩子**——`config.json`里`"building_mods"`数组
按id配置的命令行式参数(如`"building_xxx --density 1.0"`)由`BuildingFactory::CreateBuilding(id)`
在创建实例那一刻,作为参数直接传给注册的creator函数;`RegisterModBuildings`导出函数签名
不需要、也不会带参数——参数只在creator被调用时才出现。mod的creator决定怎么用这个参数
(最常见的做法是转发给具体子类的构造函数,如`[](const std::string& args) -> BuildingMod* {
return new XxxBuilding(args); }`),不用就直接忽略这个参数,详见
`Forever_UE/Source/Dependence/README.md`。**不要**改成创建实例之后再调`instance->ApplyArgs(args)`
这类钩子：构造函数已经跑完，`const`成员无法再赋值，参数到手太晚。

**creator lambda必须显式标注`-> BuildingMod*`返回类型**(不能让编译器推导成
`XxxBuilding*`)——`<Concept>Factory::CreateFunc`是裸函数指针类型
(`BuildingMod*(*)(const std::string&)`,不是`std::function`,原因见
`Forever_UE/Source/Core/README.md`),裸函数指针要求签名**完全一致**,没有
协变:一个返回`XxxBuilding*`的无捕获lambda只能转换成
`XxxBuilding*(*)(const std::string&)`,不能直接转换成
`BuildingMod*(*)(const std::string&)`,必须在lambda里显式写`-> BuildingMod*`让返回值在
lambda内部完成到基类指针的隐式转换。

除了每个concept的这三个函数，dll还要：

- 在入口cpp里`#include "common/mod.h"`并写一行`FOREVER_MOD_BIND_HOST`(导出`BindModHost`)。宿主靠它把随机流和日志输出交给你的dll：
  没有的话dll里的`GetRandom`不受种子控制，`debugf`打的日志也进不了游戏的`Forever.log`。见`Dependence/common/mod.md`"宿主绑定"。
  这个宏还导出`GetDependenceVersion`，返回编dll时的`FOREVER_DEPENDENCE_VERSION`：游戏只加载版本和自己一致的dll，
  Dependence一改(版本号+1)你的dll就必须重编，否则游戏不加载、日志里有一条Error(见`Dependence/common/mod.md`"Dependence版本")。
- 打日志用`debugf(DebugLevel::Warning, "...\n", ...)`(`common/utility.h`，级别`Log`/`Warning`/`Error`)：游戏里进`Forever.log`(类别`LogForeverCore`)，
  ModTest里打到标准错误。
- 声明依赖，分两种(区别见`Dependence/common/mod.md`"依赖的两种"，Basic的完整例子见`Forever_UE/Source/Basic/basic.cpp`)：
  - 导出`GetModDependencies`(必须，没有依赖就返回空表)：**存在依赖**——没有它，你的mod生成出来也是坏的。楼依赖它`AssignRoom`的房间和组件，
    组织依赖它生成的岗位，线路依赖它的载具。配置界面里缺了标红并拦截开局，启用了你的mod，它依赖的mod也必须启用。写法照`Empty/Cpp/Empty/mod_empty.cpp`。
  - 导出`GetModConsumptions`(可选，格式同上)：**消费依赖**——没有它，你的mod只是不会生成/少一种来源。只从别的mod里生成的(挂在楼上的站点、
    房间里的仓库和工坊)消费它的宿主；同一种工坊可以开在几种房间里，不要求都在。配置界面里缺了只标黄提示，不拦开局。
  - 脚本不需要C++逻辑时`scriptModName`留空即可(脚本不带ScriptMod)，不产生任何依赖。
  - **存在依赖不能成环**：A依赖B、B又依赖A，两个都启用后在配置界面里互相锁死，哪个都关不掉。消费依赖不锁定，不受这个限制。

## dll的生命周期

你的dll**只在一局游戏期间留在进程里**:开局时加载,一局结束、回到菜单时卸载;下一局重新加载。所以:

- **`static`状态每局都会重置**(命名计数器、缓存等),不要指望它跨局保留。需要跨局的数据走存档(`SaveState`/`LoadState`)。
- **不能留下会在卸载后被调用的东西**:不要开线程,不要向系统或别的库注册回调。
- 你`new`出来交给游戏的对象(比如脚本mod造的`Change`)归创建它的mod实例所有,随实例一起销毁,不要让它活过实例。

## 材质数据位、骨骼和插槽命名

主程序通过材质读的数据分两套，索引都从0开始：**ISM 逐实例数据**(材质节点 `PerInstanceCustomData`，每个实例一份，主程序按实例写)和**图元自定义数据**(`CustomPrimitiveData`，整个网格组件一份，蓝图用 `SetCustomPrimitiveDataFloat` 写)。只有材质里写了对应的节点/参数才会用到。

### ISM 的逐实例数据

| 用在哪 | 索引 | 含义 |
|---|---|---|
| 建筑外壳 cube/box：墙、地板、天花板、楼体空隙铺地；`BuildingMod`/`RoomMod` 的 `SetSurfaceMaterial`、建筑 `gapMaterial` 的材质都贴在这些实例上 | 0、1 | 建筑朝向的 cos、sin |
| | 2、3、4 | 楼体原点的世界 X、Y、Z（cm） |
| 窗(`BuildingMod::windowSpecs.mesh`)、`outdoor` 静态摆件、露台家具等走 `QueueShellProp` 的常驻整件模型 ISM | 0~4 | 占位默认值 `(1,0,0,0,0)`，**不是**楼体朝向和原点 |
| | 5 | 所在房间的灯亮度 0~1；没有房间的窗(走廊)恒为0 |
| | 6 | 房间随机种子(按房间地址哈希，固定不变；没有房间为1) |
| 道路单元的 ISM(`Road::GetMesh()` 的平铺路面/人行道，含 `GetSidewalkFreeMesh` 换用的无人行道段) | 0、1 | 沿路水平方向的单位向量 cos、sin |
| | 2 | 扭转系数 `s*kappa`(1/cm；s=坡度，kappa=带符号偏航曲率) |
| | 3、4 | 本段中心的世界 X、Y（cm） |
| | 5 | 偏航曲率 kappa（1/cm） |
| 房间灯(用 `RoomMod::AddFurniture` 摆的、继承 `ALampElement` 的蓝图里的静态网格) | 0 | 该房间的灯亮度 0~1 |
| 植被 ISM(静态网格的树、灌木) | 0 | 树根世界高度 Z（cm） |

- 内置材质的读法：`M_Building` 读 0~4，把贴图从楼体和一楼地面开始铺；`M_WindowGlass` 读 5、6，决定亮灯/窗帘/随机外观；`M_RoadUnit` 用 0、1 铺贴图，用 2~5 做弯道/坡道的 WorldPositionOffset 扭转；`M_RoomLamp` 用 0 算自发光；`M_Foliage`/`M_Tree` 用 0 算离根高度。生成脚本在 `Forever_UE/Tools/Internal/Building/import_building.py`、`Forever_UE/Tools/Internal/RoadUnit/import_road_units.py`、`Forever_UE/Tools/Internal/Props/import_props.py`、`Forever_UE/Tools/Internal/Furniture/import_furniture.py`。
- mod 给的建筑/房间面材质、建筑 `gapMaterial`、窗材质、路面材质、房间灯罩材质、树材质，想沿用同样的对齐/扭转/亮灯/风摆效果，就按上表相同的索引和单位读；换用自己的参数材质则完全不依赖这些数据。
- 上路只有 `BuildRoadInstances` 的平铺段写满 0~5；开口处换的无人行道段只写 0、1，其余为0(不扭转)。路口/开口的程序化网格、`pathRoadMaterial` 画的小路、园区围墙/内部道路的 ISM 都不写逐实例数据，材质节点取 `const default`(`M_RoadUnit` 的 0 位默认1、其余0，等于不旋转不扭转)。
- 园区地面 `gapMaterial` 也是程序化网格，没有逐实例数据；主程序给它设材质参数 `Frame`=(cos,sin,0,0)，按园区朝向铺贴图的材质读这个参数(见`Forever_UE/Source/Dependence/map/zone_mod.md`)。

### 图元自定义数据(载具、市民)

- **第0位=车灯亮度**：内置载具灯罩材质 `MI_VehicleLamp_*` 读这个位；载具蓝图在 `SetLightBrightness(brightness, bKinematic)` 事件里调灯罩的 `SetCustomPrimitiveDataFloat(0, brightness)`(内置载具和 Sample 坦克的写法，见`Forever_UE/Tools/Internal/VehicleRig/README.md`"车灯")。自己写的灯罩材质同样读第0位。
- **第1位=流式渐变进度**：`UStreamFadeComponent::kHiddenDataIndex=1`。载具(含停车替身)和市民流式生成/销毁时，主程序把网格材质临时换成渐变模板，并把隐藏进度(0=完全显示，1=完全透明)写到每个网格组件的图元自定义数据第1位。载具/市民头像的材质不要把第1位另作他用；停在车位上的替身也带这个组件。

### 骨骼和插槽名

主程序按名字找的骨骼/插槽：

| 对象 | 名字 | 谁按这个名字找 |
|---|---|---|
| 人物 avatar 骨骼网格 | 和内置人物骨架完全一致：骨骼数量、名字、父子关系相同(顺序、参考姿势可不同) | `AForeverCharacter::ApplyCustomBody` 逐根核对，不通过就退回默认身体并警告。内置动画/动画蓝图按默认骨架做 |
| 人物网格 | `head` | 第一人称相机、头像方块、水下判定优先用；没有则退回胶囊体 |
| | `pelvis` | 死亡镜头跟骨盆 |
| | `foot_l`、`foot_r`、`hand_l`、`hand_r` | 碰水时读四肢位置做脚步水声/水花；缺任一根就不按四肢算 |
| 载具骨骼网格 | `VehicleMovement.WheelSetups[i].BoneName` | 每个必须是真实存在的骨骼。[0]/[1]是前轮、[2]/[3]是后轮；主程序按它们的中点算前轴和后轴(`ComputeWheelbase`/`GetFrontAxleLocation`)，`maxSteerAngle`覆盖只写前两个。轮骨局部Y是车轴、Z是转向轴 |
| 载具蓝图 | `firstPersonSocket` | 车身网格上的插槽或骨骼名，留空=没有第一视角；`firstPersonOffset` 按车身坐标(+X前/+Y右/+Z上)偏移。内置模型用 `seat_driver`(坐垫上表面中心、人朝+X)；只给网格的线路车自动找 `seat_driver` |
| 飞机 (`APlaneElement`) | `propellerBoneName`，默认 `Propeller` | 名字等于它的骨骼和所有以 `<名字>_` 开头的骨骼一起转；内置双发用 `Propeller_L/R`。可在飞机蓝图里改名字、轴和转速 |
| 门原生动画(`DoorNativeAnimInstance`) | 名字以 `leaf` 开头的骨骼、名字为 `panel` 的骨骼 | 前者当平开门扇绕竖轴转(单开 `leaf`，双开 `leaf_l`/`leaf_r`)，后者当上掀门板；其它骨骼不动。用自绘动画蓝图(父类 `DoorAnimInstance`)时不看名字，自己用 `OpenProgress`/`OpenSide` |

不被主程序读取的名字：`seat_passenger_N`(内置载具模型/工具用的乘客定位骨)；武器网格的 `sight`/`muzzle`/`grip` 插槽和 `WeaponMod::gripSocketName`(武器挂点、枪口位置用 `Forever_UE/Source/Dependence/player/weapon_mod.md` 的偏移字段，视野用 `aimFov`)；`SendVehicleAction(action, socket)` 的 `socket` 由蓝图自己选(内置坦克用 `muzzle`)，找不到就退回车身组件的变换。

## mod id和提交前自测(ModTest)

**mod id的规则**：

- **全局唯一**：所有mod的id不能相同，不管属于哪个concept、在哪个dll里。不支持不同concept共用一个id。
- 非空，不含空白字符(`config.json`里每个条目是`"id 参数..."`，按第一个空格切开)。
- 除此之外可以是任意字符串。项目自己的mod习惯写成`<concept>_<name>`(如`building_residence_high`)，这只是弱约定，游戏不依赖id的格式；
  但带上自己独特的前缀能大大降低和别人重名的概率。

**提交前跑ModTest**(`Forever_UE/x64/Release/ModTest.exe`，源码在`Forever_UE/Source/Test/Mod`，说明见那里的`ModTest.md`)。
它只依赖Dependence，不需要游戏本体和UE：

```
rem 测自己的mod；引用/依赖了别的dll里的mod(比如Basic、Empty里的)就用--with带上
ModTest MyMod.dll --with Basic.dll --with Empty.dll
```

它会检查：dll导出是否齐全、id是否合法、每个mod能否创建、`UnitTest`是否通过、有没有漏包的随机、实例名是否唯一、各concept的字段是否合法、
字段里引用到的mod和声明依赖的mod是否存在、依赖有没有成环、加载进来的这批dll里有没有重名的id。全部通过(退出码0)再提交。
依赖声明写得全不全它不查，要你自己保证。

**重名只能由项目这边查全**：你手里没有别人的mod，ModTest只能查出你带进来的那些dll之间的重名。项目收集到新mod后会把全部mod一起再跑一遍
(`ModTest x64\Release ..\Forever_Mod`)，这一步发现和已有mod重名的话需要改id。

## 用mod提供载具(含蓝图)

**结论**：mod可以带自己的载具蓝图，父类留在主程序里即可。已验证：编辑器PIE下公交从`/Sample/Bus/Actor/BP_BusElement`正常生成、上车、驾驶；打包版2026-12-10实测通过：迷你工程里用脚本生成一个父类`AVehicleElement`、带事件图的蓝图，`pak.bat`打进`Sample.pak`，主程序打包出来的`Forever.exe`带配置文件启动后挂载这个pak，蓝图类能加载、Actor能生成。同一天坦克(`vehicle_tank`)做完后又在打包版里开过(当时的临时驾驶测试，已删)：蓝图事件图在打包版里正常执行(差速转向、炮塔跟镜头、开炮、排气烟和爆炸特效都在)。注意打包版必须走正常开局(带配置文件启动或菜单"开始游戏")才会挂载mod的pak；直接打开`/Game/Levels/World`不挂载，mod的资产全部加载失败。

**边界**(原因：安装版引擎只支持单体Game构建，见`Forever_UE/Source/Forever/Element/PlaneElement.md`与CONVENTIONS)：
- 能放进mod的：`<Name>Vehicle`(纯C++ `VehicleMod`，Dependence接口)、脚本、模型/材质/物理资产/骨架、**载具蓝图**(父类`AVehicleElement`或其蓝图子类在主程序里)。
- 必须留在主程序的：任何新的UE C++类(`AVehicleElement`、`ATransitVehicleElement`、`APlaneElement`、`UVehicleWheelAnimInstance`、键位、相机……)。新载具如果需要新行为(如飞机的飞行力学)，主程序里要先有对应的类，mod只是继承它做蓝图。

**我们自己的mod怎么做(以`Forever_Mod/Sample/UE/Sample`为例，2026-12-10起)**：mod的迷你UE工程**没有C++源码、不编译**，只放主工程编好的编辑器模块；需要主程序的类和工具才能做的资产，在**主工程的编辑器**里生成、直接存进mod的插件目录。
1. **迷你工程里的主程序模块**：`Binaries/Win64/UnrealEditor-Forever.dll`是从主工程`Forever_UE/Binaries/Win64`拷来的，外加只登记这一个模块的`UnrealEditor.modules`和蓝图接口版本号`ForeverBlueprintVersion.txt`。`Scripts/update_forever_binaries.ps1`负责拷贝和生成，`pak.bat`每次都会先跑它；主程序重编之后想在迷你工程的编辑器里看到新的类，也手动跑一次。`Binaries`不进git，刚克隆时先编主工程再跑这个脚本(或直接跑`pak.bat`)。
   规则：旁边有编好的主工程→拷它最新的；没有主工程→不拷，用`Binaries/Win64`里现有的(比如从SDK拷来的)；两边都没有→`pak.bat`报错停下。最后一种必须自己检查：没有这个dll时无人值守的cook会直接退出，日志里不写原因。
2. **`Sample.uproject`**：`"Modules": [{ "Name": "Forever", "Type": "Runtime", "LoadingPhase": "Default" }]`，`Plugins`里和主工程一致(`Water`、`Niagara`、`ChaosVehiclesPlugin`、`ChaosModularVehicleExamples`、`GeometryScripting`、`PythonScriptPlugin`)。**类型必须是`Runtime`**：父类在`Editor`类型模块里的蓝图cook时会被**静默丢弃**(不报错，pak里就是没有它；2026-12-10踩到)。
3. **`Config/DefaultEngine.ini`**要有主工程的`[/Script/Engine.CollisionProfile]`整段，否则cook报"碰撞描述文件设置不包括水体碰撞描述文件的条目"。渲染设置`[/Script/Engine.RendererSettings]`、平台设置`[/Script/WindowsTargetPlatform.WindowsTargetSettings]`也要和主工程一致：mod的材质和着色器是按这些设置cook的(2026-12-10对齐，之前Sample工程还开着主工程已经关掉的硬件光追)。主工程改了这几段要同步过来，`update_forever_binaries.ps1`发现不一致会打`WARNING`。
4. **在主工程的编辑器里生成资产**：脚本开头调`unreal.ForeverAssetTools.mount_content('/Sample/', <迷你工程>/Plugins/Sample/Content)`把mod的插件目录挂进主工程编辑器，之后创建的`/Sample/...`资产存盘就直接落在mod里，路径和引用从一开始就是对的。主工程有全部C++类和编辑器工具`ForeverTools`(`unreal.ForeverBlueprintTools`建蓝图节点图、`unreal.ForeverAssetTools`建物理资产和改资产内部参数，见`Forever_UE/Source/Editor/ForeverTools.md`)。不要先做在主工程的`/Game/...`下再移过去：移动会改路径，互相引用要跟着改。
   - 运行方式：`UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<脚本绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash`，主工程和迷你工程的编辑器都要关着。
   - 范例：`Scripts/check_blueprint_tools.py`(节点图工具自检)、`Scripts/make_tank_blueprints.py`、`Scripts/make_tank_physics.py`。
5. **迷你工程只做三件事**：用编辑器打开看/手工改资产、跑只用引擎自带接口的资产脚本(导入模型、处理贴图)、`pak.bat`(cook并打包)。
6. **历史**：2026-12-10之前(当天上午)迷你工程是把主工程`Source/Forever`全部源码硬链接进来自己编一遍(`sync_forever_links.ps1`+`TestEditor`目标)。能用，但要重复编译(中间文件5GB)、链接会被git和部分编辑器弄断，已经换掉。**不能用目录junction**代替：UBT不扫描junction。

**完整的例子：Sample 的坦克(`vehicle_tank`)**。模型、差速转向、炮塔跟镜头、履带动画、开炮、炮弹、爆炸、排气烟全部在 Sample 里，主程序没有任何坦克专用代码。mod 类只指定蓝图和脚本(`Sample/Cpp/Sample/vehicle_tank.md`)；蓝图和特效由`Sample/UE/Sample/Scripts/make_tank_blueprints.py`生成；用到的主程序通用能力是载具基类的操控事件(`ControlMove`/`ControlDrive`/`ControlBrake`/`ControlPrimary`)和驱动接口(`DriveWheelsAtSpeed`/`SetBoneTransform`/`SetBoneChainPhase`/`SendVehicleAction`，见`Forever_UE/Source/Forever/Element/VehicleElement.md`"统一操控")、蓝图直接执行Change(`UForeverChangeLibrary`)、`spawn_actor`/`spawn_effect`接受任意Actor类。要做新的载具，照着它改最快。

**把主工程里已有的载具蓝图搬进mod**(以公交为例)：
1. 把蓝图的依赖闭包拷进迷你工程`Content/`，路径和主工程`/Game/...`一致(公交：`3rdParty/PAZ_652`整个文件夹，加上父蓝图`Blueprint/Vehicle/BP_VehicleElement.uasset`)。依赖可以用`strings`式扫描uasset里的`/Game/...`得到。
2. 父蓝图(`BP_VehicleElement`)留在迷你工程`Content/`里就行，**不要**放进`Plugins/<Mod>/Content`：它不会进pak，运行时用的是主程序里的那份，子蓝图引用的仍是`/Game/Blueprint/Vehicle/BP_VehicleElement`。
3. 用迷你工程的`UnrealEditor-Cmd.exe Sample.uproject -ExecutePythonScript=move.py -unattended`把子蓝图和它的网格/材质/贴图一次性搬到`/<Mod>/<Name>/...`。**必须用`AssetToolsHelpers.get_asset_tools().rename_assets([AssetRenameData(asset, 新文件夹, 新名字), ...])`整批改名**；逐个调`EditorAssetLibrary.rename_asset`会让蓝图里网格引用丢成None(先搬蓝图再搬网格，蓝图已存盘的引用不会被改写)。搬完用Python加载蓝图，检查`CarMesh`的`skeletal_mesh`指向新路径、`WheelSetups`的骨骼名都在。
4. 主程序里`<Name>Vehicle::SetProperty`的`blueprintPath`改成`/<Mod>/<Name>/Actor/BP_xxx.BP_xxx_C`。编辑器PIE下`ForeverModSubsystem::MountModContent`直接挂载插件`Content`目录(不用cook)；打包版跑mod自己的`pak.bat`(CookAll，实测约7分钟，pak因为带了公交贴图从22MB涨到131MB)。

**无害的现象**：迷你工程的commandlet日志里有大量`CDO Constructor (...): Failed to find /Game/...`(主工程的IA_*、材质、网格不在迷你工程里)，只是类的默认对象里引用为空；蓝图只存与父类默认值的差异，所以不影响搬进来的蓝图。名字末尾带`_652`这类数字的资产，在uasset名字表里会被拆成`SKM_paz`+数字后缀，扫描依赖时别被误导。

**未做**：`BusVehicle`这个C++类本身没搬进`Forever_Mod`(它是纯C++ mod，搬法和`YuanshenBuilding`一样，没有技术障碍)；线路公交用的`transitMeshPath`、脚本也没搬。

## mod蓝图SDK(给拿不到主程序源码的mod作者)

上一节的做法要用主工程的编辑器和编好的dll，只适合我们自己。发布后mod作者拿不到主工程，用**SDK**：一个UE工程模板，里面是主程序`Forever`模块预编译好的编辑器版dll，不含源码，mod作者不用装Visual Studio、不编译任何C++。

- **原理**：蓝图只需要编辑器里有`/Script/Forever`这个包里的类；编辑器加载`Binaries/Win64/UnrealEditor-Forever.dll`就有了，不需要头文件和源码。安装版引擎的构建号是固定的，同一版UE 5.7编出来的dll别的机器能直接加载(2026-12-10在本机验证：工程里没有`Source`、没有`Intermediate`，只有dll和`UnrealEditor.modules`，蓝图能创建、编译、cook)。
- **仓库里的东西**(`Forever_UE/Tools/ModSDK/`，SDK是随主程序发布的，所以放在主工程的工具目录里，不在`Forever_Mod`下)：
  - `Template/`：模板里不随主程序变的文件(`pak.bat`、`Config/DefaultGame.ini`)。
  - `export_sdk.ps1`：**发布主程序时跑一次**，组装出完整的SDK(默认输出到`Forever_UE/Saved/ModSDK`，约10MB)：编`ForeverEditor`、拷dll、生成只登记`Forever`一个模块的`UnrealEditor.modules`、写蓝图接口版本号、从主工程`DefaultEngine.ini`抽出渲染/平台/碰撞预设几段生成模板的ini(渲染设置不一致cook出来的材质和游戏对不上)、按主工程的`uproject`生成模板的`Project.uproject`(引擎插件一致，`Forever`模块类型`Runtime`)。
  - `new_mod_project.ps1`：mod作者用它从模板新建工程(工程名=插件名=资产路径第一段)。
  - `README.md`：给mod作者看的说明，随SDK一起发。
- **不带`ForeverTools`**：那是我们自己用脚本生成资产的工具，mod作者用编辑器或自己的工具做蓝图，SDK里只有`Forever`一个dll。所以Sample的`make_tank_blueprints.py`这类脚本在SDK工程里跑不了，但它生成出来的蓝图资产在SDK工程里能正常打开、cook。
- **蓝图接口版本**：SDK里带着`ForeverBlueprintVersion.txt`，`pak.bat`把它打进pak，主程序挂载时不一致就拒绝，见`Forever_UE/Source/Forever/Mod/ForeverModSubsystem.md`"蓝图接口版本"。主程序改了蓝图可见的接口要加版本号并重新导出SDK(CONVENTIONS第3节)。
- **Sample迷你工程和SDK工程是同一种结构**(都是预编译的`Forever`模块，没有源码)，区别只是dll的来源：Sample的`pak.bat`每次从旁边的主工程拷最新的，SDK里是导出时的那一份。两边的`pak.bat`是两份文件，打包那几步要保持一致。
- **已知限制**：mod资产不能硬引用主程序的`/Game/...`资产(SDK里没有，cook时是空引用)；mod工程里不能运行游戏；只在本机验证过，没有在另一台只装了UE的机器上试过。
- **全新工程第一次cook会漏掉插件内容**(搜索路径里没有插件目录，也不报错，同一个工程第二次cook就正常)：SDK的`pak.bat`发现cook结果里没有插件内容会自动再cook一次，还没有就报失败。
- **验证(2026-12-10)**：导出SDK→用`new_mod_project.ps1`新建工程`Test`→拷入坦克的资产→`pak.bat`→主程序打包版加载这个pak，坦克驾驶测试全过；把版本号改成999或去掉版本文件重新打包，主程序拒绝挂载并报原因。

## 用mod提供界面蓝图(HUD、面板)

**结论**(2026-12-10)：mod可以在自己的UE插件里放界面蓝图(Widget Blueprint)，父类选主程序的`ModWidget`。主程序负责显示、关闭、鼠标和焦点，不认识任何具体的界面。完整说明见`Forever_UE/Source/Forever/UI/ModWidget.md`。

**四种打开方式**：
- **载具的HUD**：载具蓝图的类默认值里把`Hud Widget Class`填成你的界面蓝图。玩家开上这辆车时自动显示，下车自动关，不用写任何节点。
- **蓝图里打开**：任何蓝图调`Mod Widget Library`的`ShowWidget(owner, 界面类, bModal)`/`HideWidget(owner, 界面类)`。`owner`默认是调用的蓝图自己；`owner`销毁、或`owner`是载具而玩家下车时，界面自动关。
- **脚本里打开**：`.script`里用`open_widget`/`close_widget`两个Change(`Forever_UE/Source/Dependence/story/change.md`)，`widget`字段写界面蓝图的路径。
- **武器的HUD**：武器mod的C++里填`hudWidgetPath`，界面蓝图父类选`WeaponHudWidget`，见下一节"用mod提供武器(含HUD)"。

**界面蓝图里能用的**(父类`ModWidget`提供)：`GetOwnerActor()`拿到打开它的Actor(HUD里就是那辆车，可以读它的速度等)；`ApplyChange(json)`直接执行任意Change；`EvaluateNumber`/`EvaluateString`/`EvaluateBool(表达式)`读脚本变量(如`$$self.hp / $$self.max_hp`，在`Tick`里调来更新进度条和文字)；`CloseSelf()`关掉自己；类默认值`Initial Focus`填一个控件名，独占方式打开时键盘焦点给它。

**独占不独占**：`bModal`(脚本里是`modal`字段，默认true)为真时显示鼠标、焦点给界面；为假时只是叠在画面上(HUD、准星)。独占界面开着时游戏输入不屏蔽，键盘照样能开车。

**例子**(Sample的坦克，都由`Sample/UE/Sample/Scripts/make_tank_blueprints.py`的`make_widgets`生成)：
- `/Sample/T-34-85/UI/WBP_TankHud`：右上角显示车速，填在`BP_TankElement`的`Hud Widget Class`里。
- `/Sample/T-34-85/UI/WBP_TankCrosshair`：准星。坦克蓝图在右键按下时`ShowWidget`、松开时`HideWidget`。

**限制**：界面蓝图不能硬引用主程序的`/Game/...`资产(字体、贴图要用引擎自带的或自己带)；脚本打开的界面没有所有者Actor；界面不进存档。

## 用mod提供武器(含HUD)

**结论**(2026-12-11，Sample的火箭筒验证过)：外部mod可以注册武器(`GetModWeapons`/`RegisterModWeapons`/`FinishModWeapons`)和肩上激活它的武器资产、弹药资产(`GetModAssets`/`RegisterModAssets`/`FinishModAssets`)，写法同Basic；武器不用做成蓝图，模型、HUD、弹射物都按路径引用自己插件里的资产。完整例子是`Sample/Cpp/Sample/weapon_rpg.*`、`asset_rpg.*`、`asset_ammo_rpg.*`。

- **依赖**：武器存在依赖它的弹药资产(换弹要扣)，武器资产存在依赖它装备的武器(`AssetMod::weaponType`)。
- **开火**：`WeaponMod`的`milestoneNames`挂一份脚本，开火时收到`weapon_fire`事件(枪口位置、方向、瞄准点)。要发射东西就`spawn_actor`一个普通Actor蓝图(弹射物)，蓝图撞到东西时调`ForeverChangeLibrary`的`SetLocalVector`登记位置/法线、再`ApplyChange`执行特效/音效/范围伤害，`$$self`就是放出它的武器脚本(凶手、武器种类可以开火时记在脚本变量里)。例子：`Sample/Resource/weapon_rpg.script`和`/Sample/RPG7/Actor/BP_RPG7Rocket`(`Sample/UE/Sample/Scripts/make_rpg_blueprints.py`生成)。
- **HUD**：`WeaponMod::hudWidgetPath`填界面蓝图路径，父类选主程序的`WeaponHudWidget`(`Forever_UE/Source/Forever/UI/WeaponHudWidget.md`)。玩家装备这把武器时显示，卸下、切换、上车时关掉。准星、弹药、换弹进度都是蓝图自己画，父类提供`IsAiming`、`GetCurrentAmmo`、`GetMagazineCapacity`、`GetReserveAmmo`、`IsReloading`、`GetReloadProgress`，以及可以重写的开火回调`OnFire`(每次开火调一次，在射线/截屏之前同一帧里；相机用它隐藏模型、快门闪白)。约定：弹药放右上角(右下角是手机)，准星只在瞄准时显示。例子：`/Sample/RPG7/UI/WBP_RpgHud`(`Sample/UE/Sample/Scripts/make_rpg_hud.py`，复用主工程`Forever_UE/Tools/Internal/make_weapon_huds.py`)。
- **瞄准放大**：`WeaponMod::aimFov`填瞄准时的视野角(度，0=不变)，转视角灵敏度会同比变慢。
- **注意**：资产要放在mod插件里(`/Sample/...`)，`resource_paths`里要有插件目录和脚本目录；不能引用主工程`/Game/...`下只有主工程才有的东西(爆炸特效等要自己带一份，火箭筒复用的是同一个mod里坦克的`BP_ShellExplosion`)。

## 用mod提供特效蓝图

> **2026-11-17更新**：手雷爆炸和枪击特效的蓝图已搬回主工程(`/Game/Asset/Effects/Weapon/BP_GrenadeExplosion`、`BP_BulletImpact`，由`Forever_UE/Tools/Internal/make_effect_blueprints.py`生成)，
> Sample迷你工程里的`BP_GrenadeExplosion`已删除。下面的做法仍然成立：mod自己的特效/弹射物蓝图继承主程序里的C++类(`AForeverExplosionEffect`特效、
> 弹射物命中桥`UForeverProjectileBridgeComponent`已在2026-12-10删除，蓝图改用`UForeverChangeLibrary`直接执行Change或给脚本发事件，见`Forever_UE/Source/Forever/Mod/ForeverChangeLibrary.md`)，迷你工程里的`Scripts/make_grenade_effect.py`保留当作建蓝图的范例。

**结论**：爆炸这类特效是主程序里的C++类`AForeverExplosionEffect`(`Forever_UE/Source/Forever/Player/ForeverExplosionEffect.*`，参数都是`UPROPERTY(EditAnywhere)`)。mod不能带新的UE C++类，但可以带**父类为它、只覆盖参数的蓝图**：`Sample`迷你工程的plugin里的`/Sample/Effect/BP_GrenadeExplosion`(手雷爆炸，半径/时长/烟比枪击大)。脚本里用`spawn_effect`的`effect`字段按路径引用它(`Forever_UE/Resource/Story/asset_grenade.script`)，没有这个蓝图/没装Sample plugin时不生成特效，日志里有一条Warning“特效蓝图加载失败”。

**迷你工程里的Forever模块**：蓝图要在迷你工程的编辑器里选到父类、保存、cook，就必须有一个叫`Forever`的模块里有这个类。迷你工程放的是主工程编好的`UnrealEditor-Forever.dll`(见上面"用mod提供载具"一节)，所以主程序里任何蓝图可见的类(`AForeverExplosionEffect`、`AVehicleElement`、`UForeverChangeLibrary`……)都能在迷你工程里当父类或被调用。游戏运行时用的永远是主程序exe里的同名类；保持"类名/`UPROPERTY`/`UFUNCTION`名一经发布就是兼容接口"，改了要加蓝图接口版本号。

**重建/生成蓝图**(迷你工程根目录`Forever_Mod/Sample/UE/Sample`)：
1. 关掉打开着的迷你工程编辑器。迷你工程不用编译；主工程重编过的话跑一次`Scripts/update_forever_binaries.ps1`。
2. 生成蓝图(已生成过就不用)：`UnrealEditor-Cmd.exe Sample.uproject -ExecutePythonScript=make_grenade_effect.py -unattended`，脚本在`Forever_Mod/Sample/UE/Sample/Scripts/`，创建`BP_GrenadeExplosion`并写入手雷用的参数后存盘。之后用编辑器打开`Plugins/Sample/Content/Effect/BP_GrenadeExplosion`调参(Class Defaults里的`Explosion`分类)。
3. 打包：`pak.bat`(先从主工程拷最新的预编译模块，再cook整个迷你工程，pak输出`Plugins/Sample_Pak/Sample.pak`)。
4. 编辑器/PIE下主程序直接挂载plugin的`Content`目录，要让`Config`发现这个plugin，`config.json`的`resource_paths`里要有`Forever_Mod/Sample/UE/Sample`(见`Forever_UE/Source/Core/common/config.md`"GetPlugins")。

**手雷用的参数**(目测起点，PIE里调)：`fireballRadius`150、`ringRadius`500、`totalDuration`2.2、`flashIntensity`加大、`smokeRadius`70(默认60/220/1.4/150000/35)。

## mod 的 Actor 自己定显示距离

摆在场景里的 Actor 蓝图按距离生成和销毁，默认距离是主程序定的(建筑装饰跟所在建筑的近处加载 160/320 米，建筑外的 200/230 米)。大东西在这个距离上凭空出现很显眼，让蓝图的**父类选主程序的 `SceneElement`**，就能在类默认值里自己定(单位厘米)：

| `loadDistance` | 效果 |
|---|---|
| 0(默认) | 按原来的规则 |
| 正数 | 相机近到这个距离就加载，远过 `unloadDistance` 销毁 |
| 负数 | 常驻：世界生成完就加载，不销毁 |

`unloadDistance` 不大于加载距离(包括没填)时取加载距离的 1.15 倍。

- **哪里生效**：摆在建筑装饰(`BuildingMod::AddDecoration`)、园区装饰、绿化区装饰里，或者当树、站牌用时。**房间家具里的不生效**(仍跟楼走)。物品、手持武器、脚本 `spawn_actor` 也不按它流式。
- **距离从 Actor 原点量**(到相机的直线距离)：大东西要把自身半径算进去，原点在远处、近的一头就在眼前时也要算在范围里。
- 走远销毁后回来是**新的一个**，状态不保留(要记住的放脚本变量)。常驻的每个实例一直占着开销，只给少量、确实要远看的东西用。
- 建蓝图要用到父类：迷你工程里的 `Forever` 模块得是带 `SceneElement` 的主工程编出来的(`Scripts/update_forever_binaries.ps1`)，或者像摩天轮那样在主工程编辑器里生成蓝图。

例子：Sample 的摩天轮(`/Sample/Ferris/Actor/BP_FerrisWheel`，`loadDistance`=150000 即 1500 米，当建筑装饰摆出来，见 `Sample/Cpp/Sample/building_ferris.md`)。门蓝图的父类 `DoorElement` 本身继承 `SceneElement`，不过门只认比默认更大的加载距离(见 `Forever_UE/Source/Forever/Framework/ForeverDoorFrameworkComponent.md`)。

## mod里的树(随风摆)

例子：Sample的柳树(`/Sample/Model/Mesh/SM_Tree_Willow`，种在教堂地块四角，`Sample/Cpp/Sample/building_church.cpp`的`LayoutTrees`)。

种树本身不依赖主工程的任何资产：mod在`LayoutTrees`里调`AddTreeSingle/Line/Area`、给自己插件里的网格路径就行，主程序的植被系统按网格合批，高于3米的按树处理(一直可见、远处不摆、树干碰撞)。要让它**随风摆**，树的材质得读到主程序的风，这就有了下面这些依赖：

| 依赖主工程的什么 | 怎么带到mod里 | 为什么 |
|---|---|---|
| 风参数表`/Game/Asset/Vegetation/Material/MPC_Wind`(材质参数集：`WindPhase`、`WindStrength`、`WindDirection`，主程序的植被系统每帧写) | **原文件**拷到mod工程的`Content/Asset/Vegetation/Material/MPC_Wind.uasset`(和主工程同一个`/Game`路径)。**不放进插件目录**，所以不进pak，运行时用的是主程序里的那份 | 材质引用参数集是硬引用，mod工程里没有这个资产就cook成空引用，树不会动。必须是主工程的原文件(同一个资产身份)，自己新建一个同名的不行。Sample的`pak.bat`每次打包前从旁边的主工程同步这个文件(`Scripts/update_forever_binaries.ps1`)；SDK由`export_sdk.ps1`带上 |
| 树的主材质`M_Tree`(三层风摆的节点图) | 在插件里**另放一份**：`/Sample/Model/Material/M_Tree`，由主工程的导入脚本生成(`PROPS_PROJECT=sample`跑`Forever_UE/Tools/Internal/Props/import_props.py`)，它引用的风参数表仍是上面那个`/Game`路径 | mod资产不能硬引用主程序的`/Game`材质(同家具主材质`M_Furniture`、玻璃`M_Glass`的做法) |
| 贴图(树皮、叶片) | 插件里另放一份(`/Sample/Model/Texture/T_BarkFurrow_*`、`T_Leaf_*`)，导入脚本自动带 | 同上 |
| 逐实例数据0=树根的世界高度 | 不用带：植被系统对所有树的实例都写 | 材质用它算"离根多高" |
| 顶点上的风摆数据：顶点色G=枝权重、B=垂条权重、A=枝相位，第二套UV=(叶权重, 叶相位) | 模型用主工程的工具生成就自带(`Forever_UE/Tools/Internal/Props/treelib.py`，柳树在`fam_willow.py`，类别`sample_tree`) | `M_Tree`按它们分层摆。自己拿来的树模型没有这些数据：只有"整树弯"这一层，大枝不会各自摆、叶片不抖(顶点色G/B/A要是有别的内容还会乱摆，得清成0) |

**重新生成柳树**(主工程的编辑器关着)：`make_props.py <输出目录> --family fam_willow` → `PROPS_PROJECT=sample`、`PROPS_DIR=<输出目录>`跑`import_props.py` → Sample的`pak.bat`。

**验证到哪**(2026-12-19)：主工程编辑器里挂载`/Sample`后柳树正常显示；Sample迷你工程里`pak.bat`通过，`M_Tree`在迷你工程里正常编译、没有找不到`MPC_Wind`的报错。**主程序打包版加载这个pak后柳树会不会摆还没实测**(判断是会：材质里记的是参数集这个资产的身份，运行时主程序里是同一个文件)；不动的话退路是不用参数集，改成植被系统把风的几个数写到每个树组件上。

## 图片资源约定

mod自带的图片放在`<ModGroup>/Resource/`(内置Basic放`Forever_UE/Resource/Mod/Basic/`)，**文件名必须以所属puzzle的id加下划线开头**(如`puzzle_anykey_icon.png`、`puzzle_dodge_bg.png`)——图片靠`Canvas`的`LoadModImage(request, 文件名, bitmap)`按文件名在`config.json`的`resource_paths`里递归查找，前缀保证全局唯一。支持PNG/JPEG/BMP/GIF/TGA等常见格式(stb_image)，详见`Forever_UE/Source/Dependence/player/canvas.md`。
