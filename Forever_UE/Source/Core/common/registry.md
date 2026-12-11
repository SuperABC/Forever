# Registry

## 职责

持有全部24个concept(对照表见`common/loader.md`)的`ModLoader`+24个Factory，把"mod dll的发现/注册"和
"每个持有者(`Map`/`Populace`/`Society`/`Story`/`Industry`/`Traffic`/`Player`)每次开局实际生成一遍对象、
结束时释放、下次开局重新生成"这两件事在生命周期上彻底分开：dll只加载一次，持有者只持有Factory的引用。
`common/`是Core里各域都可以依赖的顶层位置(和`implement.h`的`RequestHandle`实现同款定位)。

## 关键设计

- 用函数内static实现懒汉单例(`Get()`，首次调用时构造并对当时`Config::GetMods()`的dll跑一遍
  `RegisterMods`)，不挂在任何UE Subsystem的生命周期上——Core必须保持engine-agnostic(见CONVENTIONS.md)，
  纯C++单例足够满足"全局只注册一次"：`Core.lib`静态链接进`UnrealEditor-Forever.dll`，只要这个dll不被
  卸载/热重载，函数内static对象活得比任何一次PIE开的持有者都长。(这里说的是UE模块自己的dll；mod dll每局结束会卸载，见"卸载"。)
- 24个Factory对"已注册mod id列表"之外没有跨局累积的状态——`CreateXxx`/`DestroyXxx`只是按注册时存的
  creator/deleter函数指针创建/销毁一个实例，所以多局共用同一个Factory实例是安全的，不需要每局重新注册。
- 各持有者(`Map`/`Populace`/`Society`/`Story`/`Industry`/`Traffic`/`Player`及`Asset`/`Phone`等)不自己持有
  Factory和`ModLoader`，在构造函数初始化列表里把引用成员绑定到这个单例对应的Factory。引用成员的声明顺序
  必须和初始化列表顺序一致(C++按声明顺序初始化)。
- **`modLoader`必须活得比24个Factory一样长**：Factory存的creator/deleter函数指针指向mod dll的代码段，
  句柄一旦被`FreeLibrary`这些指针就悬空；它们都是这个单例的成员，生命周期天然一致。
- **注册(`RegisterConcept`)和参数(`SetModArgs`)是两个不同调用频率的操作**：前者只要mod dll没变就只需要
  跑一次；后者把`config.json`的`"<concept>_mods"`数组解析出的id->参数字符串表交给Factory，不同局可能指向
  不同的config文件，每次都可能不一样。所以`SetModArgs`单独暴露成`ReloadModArgs()`(不触发任何dll重新扫描)；
  构造函数末尾也调一次兜底，保证`Get()`刚拿到实例时Factory就有参数可用。读档恢复/换config之后
  (`SaveGame`)也会单独调`ReloadModArgs()`。
- **`RefreshMods()`：增量加载新增的dll**。每次真正开局(`AForeverFrameworkActor::BeginPlay`)调用：只对
  `loadedDllPaths`里没有的路径补做24个concept的`RegisterConcept`(`ModLoader`按路径缓存句柄)，然后
  `ReloadModArgs()`。这样退出游戏回菜单、在配置界面新增dll路径之后再开局，新dll的mod也能用。
  - 一局结束时dll已经被`UnloadMods`卸掉了(见下面"卸载")，所以正常情况下这里是把配置里的dll**全部重新加载**一遍；
    只有因为泄漏被留下的dll才会跳过。
  - 加载失败的路径(`IsLoaded`为false)不记进`loadedDllPaths`，下一局会重试。

## 24个concept的清单只有一份：`ForEachConcept`(2026-11-25)

- **`ForEachConcept(fn)`**(`registry.h`，公开的模板)对每个concept调一次`fn(conceptKey, factory, &Factory::CreateXxx, &Factory::DestroyXxx)`。
  Core里凡是"对24个concept各做一遍"的事都从它遍历：`RegisterMods`(注册)、`ReloadModArgs`(灌参数)、`CheckModRegistered`(查询)、
  `GetLiveInstanceCounts`/`UnloadMods`(数活实例、注销)，以及`save.cpp`的`GetConceptOps`(存档的逐concept操作)。
  以前这些地方各列一遍23行，加一个concept要改六七处，漏一处编译不报错、运行时悄悄不对。
- **导出函数名和json key不在这里重复写**：`RegisterMods`用`FindModConceptDescriptor(conceptKey)`从Dependence`common/mod.h`的concept描述表里查
  `RegisterMod<Concepts>`/`FinishMod<Concepts>`，`ReloadModArgs`用`ModConceptJsonKey(conceptKey)`算`"<concept>_mods"`。
- **自检**：`Registry`构造时`CheckConceptList()`核对这份清单和`GetModConceptDescriptors()`一一对上(不多、不少、不重复)，
  对不上抛`InternalException`。CoreTest的mods套件另有一条看得见的检查。
- **新增concept要改的地方**：①`Dependence/common/mod.cpp`的导出符号表加一行；②`registry.h`的`ForEachConcept`加一行、
  加getter和成员(这三处挨在一起)；③`Test/Mod/mod_checks.cpp`的`AllFactories`和`ModTestHost`各加一行(ModTest启动时也会核对)。
  ②里漏了`ForEachConcept`那一行，自检会报错；别的地方不用再动。
- 为什么不用宏从一张表生成成员和getter：那样能只剩一份，但`GetTerrainFactory`这类名字由宏拼出来，编辑器里跳转和搜索都不好用。

## 卸载：mod dll只在一局期间留在进程里(2026-11-25)

目标：菜单界面上(刚打开程序，或者打完一局退回来)进程里没有任何mod dll，可以随意添加、去掉、替换；编辑器和打包版一样。

- **`UnloadMods()`**：一局结束、七个域都销毁、`Script::ClearCache()`之后调(UE是`AForeverFrameworkActor::EndPlay`)。步骤：
  1. `GetLiveInstanceCounts()`数24个Factory里还活着的mod实例(正常是0)。
  2. 有活实例的dll留下，连同它提供的全部mod id的注册项(销毁那个实例还要用注册时的deleter)；其余dll进"要卸载"名单。
     dll和mod id的对应关系是加载时从`Config::GetModIdsForDll`抄的(`dllModIds`)。
  3. 每个Factory`UnregisterExcept(keepIds)`：注册项里的函数指针指向dll代码，**必须先注销再卸载**。
  4. `ModLoader::Unload`逐个`FreeLibrary`，从`loadedDllPaths`里去掉。
  5. 有泄漏就`debugf`警告(哪个id、几个实例、留下了哪个dll)，返回`UnloadReport`。
- **为什么可以只留有活实例的dll**：mod之间不互相调用代码(每个dll只链接Dependence，彼此只通过id字符串打交道)，
  一个活着的实例只需要它自己那个dll。泄漏的Core对象如果还抓着别的dll的实例，那些实例同样在"活着"的名单里。
- **"卸载时还有活实例"是bug**(某个对象没跟着一局结束销毁)，这条保护只是让它不至于崩溃。它只看得见mod实例，
  别处存下的函数指针/字符串指针发现不了——UE侧要守的规则在`CONVENTIONS.md`第13节。
- **平时dll是卸载的**，所以任何要用Factory的地方都得先`RefreshMods()`(不是`ReloadModArgs()`)：开局、
  `SaveGame::ApplyManifestConfig`/`RestoreConfig`(读档前核对mod状态版本)。菜单里校验失败不进游戏时，UE再调一次
  `UnloadMods()`卸回去；游戏进行中不能调。
- **mod的static状态每局重置**是卸载的副产品(dll是重新`LoadLibrary`的)。`SaveGame::ResetInstanceCounters`仍然保留：
  因为泄漏被留下的dll不会重置。
- **Core自己的进程级static要自己复位**：卸载管不到Core。节点id计数器`Node::count`原来不复位，同一进程第二局的节点id
  接着上一局往后编，同种子的世界和第一局不一样；现在`Map::InitTerrains`开头`Node::SetCount(0)`。这是`unload`套件查出来的。
- **测试**：CoreTest的`unload`套件(`Source/Test/Core/suite_unload.cpp`)。
- **做不到的**：mod的UE内容(pak/挂载的Content目录)不卸载，见`Forever/Mod/ForeverModSubsystem.md`。

## `CheckModRegistered(id)`：主线剧情`.script`的`mod_dependences`校验用

对全部24个Factory各查一次`CheckRegistered(id)`，只要有任意一个认得这个id就返回`true`——不看id的
格式(mod id可以是任意字符串，`<concept>_<name>`只是弱约定，Core不依赖它)，直接全局OR匹配，供`AForeverFrameworkActor::ValidateMainStoryDependencies()`校验用，见`Core/story/script.md`。

**"注册"和"启用"是两件不同的事**：`configuredArgs`(`SetModArgs`存的"id->参数字符串"表，来自`config.json`
每个`"<concept>_mods"`数组)不只是提供参数字符串——22个Factory(除`RoadnetFactory`/`NameFactory`，见下)的
`CreateXxx`/`CheckRegistered`/`GetRegisteredIds`同时认`registries`(DLL有没有声明这个id)和`configuredArgs`
(`config.json`对应数组里有没有列出这个id)两张表：**没在`config.json`列出的id视为未启用**，`CreateXxx`拒绝
创建，`GetRegisteredIds()`也不会枚举到它。每个Factory有一个私有`IsEnabled(id)`helper统一判断，
`OrganizationFactory`/`SchedulerFactory`/`ZoneFactory`/`BuildingFactory`额外的`GetPower`/`Assign`/
`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax`这类"不需要实例的静态查询"方法同样接入这个判断。

**`config.json`里所有在用的`Basic.dll`默认实现id必须列在对应的`"<concept>_mods"`数组里**，否则会被视为
未启用而"消失"——`Populace::InitNames()`用到的`"name_chinese"`最严重，不列的话会直接`THROW_EXCEPTION`导致
游戏进不去，见`populace.md`"InitNames"一节。

**`RoadnetFactory`/`NameFactory`不再是例外**(2026-11-25)：它们和其它22个Factory用同一套"启用即认领"语义，
`CreateXxx`/`CheckRegistered`/`GetRegisteredIds`都看`configuredArgs`。这两个concept的特别之处只是"单选"——一次只应该有一个路网
布局/取名算法生效(不是Terrain那种按`GetPriority()`多mod叠加)，"用哪一个"由调用方(`Map::InitRoadnet()`/
`Populace::InitNames()`)问`Config::GetUniqueConceptMod`；`Config`层面另有
`NormalizeUniqueConcepts()`保证这两个`"<concept>_mods"`数组里至多一项，见`config.md`。

## 权重上限：`ClampModWeight`(2026-12-11)

mod自定义的抽签权重一律限制在[0,1]，防止mod作者写很大的权重让自己的东西出现得多。范围包括：建筑`GetPower(area)`、绿化`GetPowerFree`/`GetPowerLinked`、日程`GetPower`、组织`GetPower`、房间tag权重(`GetTags`)。

- **游戏运行时**：Core里所有用这些权重的地方(`Map::PickRandomBuildingId`、建筑候选登记`AddCandidate`、绿化区选mod、`Populace::AssignSchedulers`、`Society`选组织、`Building::PickTaggedRoom`)都先过`ClampModWeight(weight, kind, id, detail)`：超出[0,1]夹紧(NaN按0)并`debugf`一条Warning。同一(kind, id, detail, 原值)只警告一次(进程内静态表，带原值是因为mod dll每局重新加载，改了值还会再提示)。Dependence的Factory照旧返回mod的原值，ModTest要看原值。
- **测试**：ModTest的`ValidateConcept`(`Test/Mod/mod_checks.cpp`的`CheckWeight`)对每个建筑(除`AREA_PLACEHOLDER`外每个分区)、绿化、日程、组织、房间tag检查原值在[0,1]，超出算失败。
- 概率类字段(`stateOwnedChance`)不算权重，本来就要求在[0,1]，不在这条规则里。

## 依赖关系

- 依赖：`common/loader.h`(`ModLoader`)、`common/config.h`(`Config::GetMods`/`GetConceptMods`)、24个
  `*_factory.h`(均为`Source/Dependence`头文件，`map`/`player`/`populace`/`society`/`story`/`industry`/
  `traffic`/`polit`八个子目录各自的factory头)。
- 被谁依赖：Core各域持有者的构造函数(`Map`/`Populace`/`Society`/`Story`/`Industry`/`Traffic`/`Player`/
  `Asset`/`Phone`)取Factory引用；`SaveGame`(`save.cpp`，读档时`ReloadModArgs`)；
  `Source/Forever/Framework/ForeverFrameworkActor.cpp`(`BeginPlay()`里调`RefreshMods()`)。

## 种子(`--seed`)
`ReloadModArgs`先`RandomRegistry::Reset()`，再读config顶层`seed`登记全局种子，并对每个`<concept>_mods`条目用`RandomRegistry::ExtractSeed`剥掉`--seed N`(mod构造函数收到的参数里没有它)、把种子登记给该mod id。23个concept因此都自动支持`--seed`。`ModLoader::LoadHandle`加载DLL后调用它导出的`BindModHost`(见`FOREVER_MOD_BIND_HOST`，`Dependence/common/mod.md`)，把Core的随机host和`debugf`输出函数交给DLL自己那份Dependence。详见`Dependence/common/random.md`。
