# mod.h / mod.cpp

## 职责

所有concept的mod共用的公共设施，按下面四节分：单元测试(`TestPrintFn`、`CheckModIdentity`、`FOREVER_MOD_GENERIC_UNIT_TEST`)、
存档状态(`StateWriter`/`StateReader`)、启动参数(mod args解析)、concept描述与宿主绑定(`ModConceptDescriptor`、`FOREVER_MOD_BIND_HOST`、`ProbeModDll`)。
每个`*_mod.h`都include它。

## 单元测试

### 职责
24个concept的mod基类各有一个纯虚`bool UnitTest(TestPrintFn print)`，ModTest(`Source/Test/Mod`，给mod作者用的自测程序)对每个被测的mod创建实例并调用它，返回false即该mod测试失败。

### 关键设计
- `TestPrintFn`是裸函数指针`void(*)(const char*)`：函数体在宿主一侧，参数只有`const char*`，不跨DLL传std容器/std::string(见CONVENTIONS第4节)。
- `FOREVER_MOD_GENERIC_UNIT_TEST("<concept>")`放在具体mod类体里，展开成通用身份检查(`CheckModIdentity`：type非空、name非空；不检查id/type的格式，mod id可以是任意字符串)。要写深度测试的mod，把这一行换成自己的`UnitTest`实现。
- 宿主调`UnitTest`前要和Core包装类调其他虚函数一样包`RandomScope(RandomRegistry::GetInstanceStream(mod))`，测试里的`GetRandom`才受种子控制。
- 基类纯虚会改变vtable：Basic、所有外部mod DLL必须一起重编(`build.bat`已覆盖)。

### 依赖关系
- 依赖：无。被24个`<concept>_mod.h`包含，被Basic/外部mod的类体使用。
- 测试管线：`Source/Test/Mod`(ModTest，见`ModTest.md`)。

## 存档状态

### 职责

mod 把自己的私有数据写进存档、读档时读回来的接口：`StateWriter` / `StateReader`。宿主（Core 的
`JsonStateWriter` / `JsonStateReader`，见 `Source/Core/common/save.h`）实现，mod 在 `SaveState` / `LoadState`
里调用。存档系统总说明见 `Source/Core/common/save.md`。

### 24 个 mod 基类末尾追加的存档虚函数

| 函数 | 默认 | 作用 |
|---|---|---|
| `SaveState(StateWriter&) const` | 不写 | mod 私有数据存档 |
| `LoadState(StateReader&)` | 不读 | mod 私有数据读档 |
| `GetStateVersion() const` | 0 | `SaveState` 输出格式的版本，改了格式就加一 |
| `GetInstanceCounter() const` | -1 | 这个 mod 类生成唯一实例名用的静态计数器 |
| `SetInstanceCounter(int)` | 不做事 | 读档后恢复计数器 |

这是存档需求（"每个 mod 可以有专属序列化函数"）明确要求的 mod 类签名改动；改动后 Basic 和
`Forever_Mod/` 下各外部mod组(`Empty`/`Sample`/`Tutorial`/`Wxdj`/`Yuanshen`)都要重编。

### 关键设计

- **全部 virtual，跨 DLL 安全**：mod DLL 调用时执行的是宿主编译的那份实现，存储容器始终在宿主一侧分配和释放；
  字符串以 `const char*` 返回（指向宿主内存，只在下一次调用 Reader 前有效，mod 自己拷贝）。符合 CONVENTIONS.md §4。
- **键值式 + 嵌套**：在当前层级按 key 写/读，`BeginObject/BeginArray` 进入子层级；数组里的元素 key 传空串，
  读的时候按下标（`GetArraySize` / `EnterArrayElement` / `Get*At`）。
- **基类公共字段不走这里**：`BuildingMod::floors/footprint/decorations...` 这类基类上的公共声明字段由 Core 在
  包装类里直接快照；`SaveState` 只放 mod 自己的私有数据。
- **mod 状态版本**：写存档时宿主自动记下 `GetStateVersion()`，mod 不用自己写版本；读档时
  `StateReader::GetSavedVersion()` 给出当时的版本，mod 自己决定旧格式怎么读。存档里的版本比当前 mod 新时，
  加载前校验就拒绝（`SaveGame::ValidateModStateVersions`）。
- **命名计数器**：每个带 `static int count` 的 mod 类都实现 `Get/SetInstanceCounter` 直接读写自己的 `count`
  （Basic 和 `Forever_Mod/` 下各外部mod都已实现）。存档按 `(concept, id)` 记下存活实例的计数器最大值；读档重建完全部实例
  后由 `SaveGame::RestoreInstanceCounters` 恢复（临时建一个实例 → Set → 销毁），这样读档后新建的实例不会和
  恢复出来的名字撞车。没实现这两个函数的第三方 mod 返回 -1、不恢复，万一撞名由
  `Map::AddZone/AddBuilding` 的重名检查兜底并打警告。

### 依赖关系

- 依赖：只有标准库（`<cstdint>`）。
- 被谁依赖：24 个 `*_mod.h` 基类；`Source/Core/common/save.*`。

## 启动参数

### 职责
所有mod共用的参数串解析器`ModArgs`。`config.json`里`"<concept>_mods"`的条目写成`"id --key value --flag --key=value"`，工厂把`id`之后的参数串原样交给mod的creator(见仓库根`CONVENTIONS.md`"Mod参数传递")；mod在构造函数里`ModArgs args(argString);`，再`args.GetInt("length", 10)`之类按key取值。mod里不要再自己`istringstream`/`find("--xxx")`解析。

### 语法
- `--key value`、`--key=value`、`--flag`(没有值)三种写法。key不带`--`取。同key多次出现取最后一次。
- **值可以是多个token**：`--path C:/my maps/a.terrain`里的空格不用加引号，值一直吃到下一个`--key`(用单个空格拼起来)。也可以用`"..."`/`'...'`包住(`--path="C:/a b/x.terrain"`)，引号里的`--`不算key。
- 单个`-`开头的(`-5`、`-0.3`)是普通值，只有`--`后面至少一个字符才是key。
- 出现在第一个`--key`之前的散装token进`Positionals()`。
- `--seed N`不会到mod手里：Core在构造前用`ModArgs::Remove`剥掉了(`RandomRegistry::ExtractSeed`)，mod自己的参数里读不到。

### 取值规则
- `GetString/GetInt/GetFloat/GetDouble/GetBool(key, def)`：没写返回def。
- 数字必须整个值都能解析(`"12abc"`不行)，否则当没写返回def；带`min,max`的重载把结果夹到范围里(不需要自己再`max(…min(…))`)。
- `GetBool`：`false/0/no/off`(不分大小写)是false；`--flag`没有值或其它值是true。
- `GetList(key)`：逗号分隔的列表，按`,`切开、每项去首尾空白、丢空项；没写或`--flag`没有值返回空表。
- 错误参数一律静默退回默认值，不抛异常、不崩——参数是配置不是脚本，写错了该让mod按默认跑起来。

### 关键设计
- **静态库、各DLL各一份**：和`random`一样，Dependence静态链接进每个mod DLL，`ModArgs`对象只在mod自己的构造函数里局部使用，不跨DLL边界传递(里面是`std::string/vector`，跨DLL传会踩分配器)。
- `Remove(args, key, found, value)`：去掉`--key`及其值，其余token保持原样(含引号)、用单个空格拼接；没找到原串原样返回。只给Core剥`--seed`用。

### 依赖关系
只依赖标准库。使用方：`Basic`里的`roadnet_jing/checkboard/file`、`terrain_file/mountain/ocean/river`，`Core/common/registry.cpp`(经`RandomRegistry::ExtractSeed`)。

### 补充说明
- 新mod要加参数，直接在构造函数里用`ModArgs`读，并在mod自己的`.md`里写参数表；`Forever_Mod`下的外部mod写在所在组根目录`README.md`里该mod那一节(见`Forever_Mod/README.md`"每组的README.md")。

### 保留参数

- `--seed N`：Core剥掉，mod读不到。
- `--skip`(zone/building mod)：`ZoneFactory/BuildingFactory::Assign`在工厂层读，mod本体不用处理。

### 约定参数(mod自己处理)

- `--script a,b`：给这个mod挂额外的剧情脚本(脚本文件名，不带扩展名，按`resource_paths`查找)。**不是保留参数**，工厂和Core都不读它；支持它的mod在构造函数里`extraScripts = ModArgs(args).GetList("script")`，在设置`milestoneNames`的地方把`extraScripts`追加到后面，脚本照常由Core的`MakeScript`/`MakeEntityScript`创建。哪些mod支持写在各自的`.md`里(目前是`Basic`里的`asset_burger`/`asset_grenade`/`weapon_pistol`/`weapon_camera`/`vehicle_sedan`/`vehicle_hatchback`/`vehicle_suv`/`vehicle_bus`/`vehicle_train`/`vehicle_boat`/`vehicle_plane`)，不支持的mod写了也被忽略。用途：比如新手教学给物品挂一个把`use_asset`转成`global_message`发给主线的中继脚本。

## concept描述与宿主绑定

### 职责

宿主和mod dll之间的**导出符号约定**：24个concept各自的三个导出函数名(`GetMod<Concepts>`/`RegisterMod<Concepts>`/
`FinishMod<Concepts>`)、每个dll一份的依赖声明符号`GetModDependencies`，以及concept名到`config.json`里key的换算
(`ModConceptJsonKey`：`"Terrains"`->`"terrain_mods"`)。另外提供`ProbeModDll(path)`（`path` 是 UTF-8，内部用 `Utf8ToPath` 开文件）：不加载、不执行，只读文件判断
一个dll是不是mod dll、是不是调试版；以及宿主把自己的东西交给mod dll的**宿主绑定**(`ModHostBinding`、`BindModHost`、
入口宏`FOREVER_MOD_BIND_HOST`)。

### 关键设计

- **放在Dependence而不是Core**：这张表是"mod dll必须导出什么"的约定本身，所有加载mod的宿主都要用——游戏里是Core的
  `ModLoader`/`Config`，mod作者手里是只链接`Dependence.lib`的`ModTest`(`Source/Test/Mod`)。放在Core的话，没有Core的
  ModTest就得自己再抄一份。
- **`GetModConceptDescriptors()`是这份约定唯一的权威列表**，顺序即配置界面Mod screen按钮的显示顺序。新增concept时
  在这里加一行，再改`Core/common/registry.h`的`ForEachConcept`(Core里唯一的一份concept清单，见`registry.md`)和
  `Test/Mod/mod_checks.cpp`。两边启动时都会核对自己的清单和这张表对不对得上。`FindModConceptDescriptor(conceptKey)`按名字查一行。
- **探测(`ProbeModDll`，2026-11-25)**：扫描目录找mod时，"是不是mod"这个问题不需要执行dll就能回答。它用`ifstream`读文件、
  手工解析PE：导出表里有任何一个`GetMod<Concepts>`就是mod(`isMod`)；导入表里有调试版CRT就是调试版(`isDebug`)。
  全程只是读字节，无关dll的`DllMain`/全局构造一行都不会跑。调用方(`Config::AddDllPath`、ModTest)只对`isMod && !isDebug`
  的dll才`LoadLibrary`。
  - 只认64位(x64的PE32+)，其它一律`readable=false`。
  - 导出名字表是按名字升序排的(链接器保证)，我们的符号都以`GetMod`开头，所以二分定位再看相邻的几个，
    导出几万个符号的大dll也只读十几次文件。
  - 不用`<windows.h>`(Dependence不引入平台头)，字段偏移直接按PE格式写。
  - 看不出来的：静态链接调试CRT(`/MTd`)的dll、延迟加载(delay-load)的导入。
- **宿主绑定(2026-11-25)**：每个mod dll静态链接各自一份Dependence，随机流的host(`RandomHost`)和`debugf`的输出函数在dll里
  都是它自己的那份。宿主加载dll后调它导出的`BindModHost(const ModHostBinding*)`，把`{随机host, 输出函数}`交过去——
  `GetRandom`才受种子控制，`debugf`才进宿主的日志。
  - mod这边：入口cpp写一行`FOREVER_MOD_BIND_HOST`。原来的宏叫`FOREVER_MOD_BIND_RANDOM`、导出`BindRandomHost`，只绑随机，
    已经删掉。
  - 宿主这边：`CurrentModHostBinding()`取调用方模块当前的host和输出函数，`GetProcAddress(kBindModHostSymbol)`后传进去
    (`Core/common/loader.cpp`、ModTest)。没导出的dll退回不可控随机+写标准错误，不崩；ModTest和CoreTest的random套件会查。
  - 以后宿主还有别的东西要交给mod，往`ModHostBinding`末尾加字段，不用再加导出函数。
  - 绑定只在加载时做一次：宿主之后再换输出函数，已经加载的dll拿到的还是旧的。
- 表里只有符号名字符串，不涉及任何`<Concept>Factory`类型——调用方自己把`GetProcAddress`拿到的指针转成
  `void(*)(<Concept>Factory*)`。

### 依赖的两种(2026-12-05)

每个dll按mod id声明自己依赖哪些mod id，分两个导出符号，格式都是`std::vector<std::pair<modId, std::vector<depId>>>*`(静态对象，调用方只读不释放)：

| | 存在依赖 `GetModDependencies` | 消费依赖 `GetModConsumptions` |
|---|---|---|
| 含义 | 缺了它，这个mod即使生成出来也是坏的、没法用 | 缺了它，这个mod只是不会生成/少一种来源/少点东西 |
| 例子 | 楼`AssignRoom`点名的房间/组件(缺了是空楼)；组织要生成的岗位(空壳组织)；线路的车辆(有轨道没车)；武器资产的武器(用不了) | 工坊只从`manufactureTypes`点名它的房间里生成(汉堡工坊可以在A类或B类食品厂房间，不要求都在)；站点只从带`stationMod`的楼生成；组织只在要求的组件都有的楼里成立 |
| 导出 | 必须导出(没有依赖就返回空表) | 可选，没有就不导出 |
| 配置界面 | 被已启用mod依赖而没勾选的标红；勾上后锁定不能取消 | 被已启用mod消费而没勾选的标黄，不锁定 |
| 开局校验(`ValidateAndStartGame`)、读档校验(`SaveGame`)、剧情脚本的`mod_dependences` | 校验，缺了拦截/报错 | 不校验 |
| ModTest | 被依赖的id必须由加载进来的dll提供；不能成环 | 声明方必须是自己的id；被消费的id没加载只记一条提示；不参与成环检查(不锁定) |

**怎么判断写哪种**：问"它不在的时候，我这个mod会怎样"。生成出来是坏的、没法用(空楼、空壳组织、没车的线路、用不了的资产) → 存在依赖；
根本不会被生成、或只是少一种来源/少点东西 → 消费依赖；连这都算不上(字符串比较不命中而已) → 都不写。同一对mod只写一种。
注意Core对缺失的mod一律宽容(Factory返回nullptr、调用方跳过或打一条警告)，**几乎不会因为缺mod抛异常**，所以不能拿"会不会崩"来判断
(唯一会抛的是点名了一个没启用的`scriptModName`，`Script`构造时`DataException`)。

### 跨DLL的内存(2026-12-19)

宿主(UE模块里的Core)和每个mod dll用的是不同的堆：UE模块把`operator new`换成了`FMemory`，mod dll用CRT。所以**谁分配的就得谁释放**：
- Core**不能直接改**mod对象里的`std::string`/`std::vector`/`std::map`成员(赋值、`push_back`、`clear`都不行)：内存会在Core的堆上分配，
  之后由mod的析构在CRT堆上释放。字符串不超过15字节时有小串优化，看不出问题，长了才崩。
- 要往mod的容器里写，基类提供**虚函数、实现写在头文件里**：Core发起的虚调用落到mod dll里编译的那份代码，分配释放都在mod堆上。
  非虚函数和直接赋值会静态绑定到Core自己那份Dependence，等于没改。现有的：`OrganizationMod::LoadVacancies`、
  `JobMod::SetOccupantName`、`SchedulerMod::SetOccupantName`、`RouteMod::AddExtern/AddLink/AddLine`(读档填回几何)。
- 反方向同理：mod只读Core给的容器(`const`引用/指针)，要传字符串用`const char*`或`const std::string&`参数。
- 加这类函数属于改Dependence，要把`FOREVER_DEPENDENCE_VERSION`+1并重编所有mod。见`cross_dll_allocator_crash`、仓库根目录`CONVENTIONS.md`第4节。

### Dependence版本(2026-12-05)

- **问题**：mod dll静态链接了编译那一刻的Dependence。Dependence改了而mod没重编，两边的虚表、结构体、`std`容器布局可能对不上，
  跨dll调用会读越界或崩溃(见`cross_dll_allocator_crash`)。以前靠"dll文件比Dependence头文件新"判断，时间戳不可靠
  (拷贝、git checkout、改了实现没改头文件都会骗过它)，已删掉。
- **`FOREVER_DEPENDENCE_VERSION`**(`mod.h`)：一个整数。**Dependence有任何改动都手动+1**，在同一次提交里。
- **mod这边**：`FOREVER_MOD_BIND_HOST`除了`BindModHost`，还导出`int GetDependenceVersion()`(`kDependenceVersionSymbol`)，
  返回编这个dll时的`FOREVER_DEPENDENCE_VERSION`。mod作者不用另写代码，重编就带上新版本号。没导出的(这个机制之前编的dll)按0算。
- **宿主这边**：`LoadLibrary`之后、调这个dll的任何其它导出函数之前，先比`GetDependenceVersion()`和宿主自己编进去的
  `FOREVER_DEPENDENCE_VERSION`，不相等就`FreeLibrary`、当这个dll不存在：
  - `Core/common/config.cpp`的`Config::AddDllPath`(发现阶段)：打一条Error日志，原因记进`Config::GetIncompatibleMods()`，
    它提供的mod一个都不会被发现(配置界面看不到，已启用的按"没有这个mod"处理)。CoreTest的lint套件把这个列表报成失败。
  - `Core/common/loader.cpp`的`ModLoader::LoadHandle`(开局注册)：再查一次，防发现之后dll被换掉；不一致按加载失败处理。
  - ModTest：报失败"dll is built with the current Dependence version"，不再测这个dll。
  - `Tools/ModHost`：`LoadDll`返回错误。
- 必须**先比版本再调别的**：读id列表、依赖列表返回的是`std::vector<std::string>`，布局不一致时连这一步都可能越界。
  `GetDependenceVersion`只返回`int`，不受布局影响。

### 资产路径规则(2026-12-20)

mod 和脚本里填的 UE 资源路径，看字段名就知道能填什么：

| 字段 | 能填什么 | 用在哪 |
|---|---|---|
| `assetPath` + `animPath` | 静态网格、骨骼网格、任意 Actor 蓝图 | 自由摆放的：装饰、家具、固定物品、物品、树、站牌(`signAssetPath`/`signAnimPath`)、手持武器、脚本 `spawn_actor` |
| `blueprintPath` | 必须继承指定父类的蓝图 | 路灯和房间灯 `ALampElement`(房间灯当家具摆，填在 `assetPath`，见 `room_mod.md`"灯")、门 `ADoorElement`、载具 `AVehicleElement` |
| `mesh` / `...MeshPath` | 只能是静态网格(线路车的车身 `transitMeshPath` 也认骨骼网格) | 重复铺或拉伸的：路、铁轨、围墙、园区路、桥墩、楼梯、坡道、轿厢、窗 |

- **写法**：可以只写包路径(`/MyMod/Tree/SM_Tree`)，`.名字` 和 `_C` 都能省，写全了也行。主程序按加载出来的实际类型处理，不看后缀。
- **`animPath`** 只对骨骼网格有用：动画序列=循环播放(起始时间随机，动画要原地、没有根运动)，动画蓝图=跑动画蓝图，空=静止。
- **填错了**(路径不存在、类型不对、没继承父类)：日志里一条 Warning 写明用途、路径和原因，同一条只报一次；这一件不摆，或用占位模型(物品用球体、楼梯用默认楼梯)。
- **Actor 的限制**：不存状态，走远会销毁、回来重新生成，要记住的状态放脚本变量；不能合并渲染，家具这种成百上千的别用 Actor；当物品或投掷物用时只当模型(碰撞和物理由主程序的方块负责)，瞄准预览也会生成一个。
- **Actor 的显示距离**：mod 的 Actor 蓝图父类选主程序的 `SceneElement`，就能在类默认值里自己定：`loadDistance`(厘米)=0 按那一类原来的规则，正数=近到这个距离就加载，负数=常驻(世界生成完就加载，不销毁)；`unloadDistance` 不大于加载距离(含没填)时取加载距离的 1.15 倍。不继承它的照旧。门蓝图(父类 `DoorElement`)本身就继承它，也有这两个属性。哪些摆法生效见 `Forever_Mod/README.md`"mod 的 Actor 自己定显示距离"和 `Source/Forever/Element/SceneElement.md`。
- 加载入口是 `Source/Forever/Mod/ModAssetSubsystem.md`，怎么摆见 `Source/Forever/Element/ModProp.md`。材质、贴图、声音、界面的路径不归这条管。

### 依赖关系

- 依赖：`common/random.h`(`RandomHost`)、`common/utility.h`(`DebugSink`)，其余只用标准库。
- 被谁依赖：`Core/common/loader.h`(转include，`ModLoader`和`Config`沿用原来的名字)、`Core/common/config.cpp`
  (`ConceptKeyToJsonKey`转调`ModConceptJsonKey`，`AddDllPath`用`ProbeModDll`预筛)、`Test/Mod`(ModTest自己的dll加载，同样先预筛)。
