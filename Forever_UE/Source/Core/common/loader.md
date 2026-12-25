# ModLoader (loader.h / loader.cpp)

## 职责

给定一批已经被`Config::AddDllPath`确认过"实现了某个Mod接口"的dll绝对路径,针对某个具体
concept,真正`LoadLibraryW`并常驻句柄(路径是UTF-8，经`Utf8ToPath`转宽字符)、解析`RegisterMod<Concept>`/`FinishMod<Concept>`符号
并调用,把dll里的mod注册进调用方传入的具体`<Concept>Factory*`实例。

## 关键设计

- **和`Config`拆成两个类,而不是合并**——`Config`只回答"config.json配置的目录下,有哪些
  dll是合法mod"(探测完即释放句柄,详见`config.md`);`ModLoader`回答"把这些合法dll接入
  某个具体系统的Factory"(常驻句柄,按需调用注册/收尾)。这是两件调用频率不同的事:探测在
  `ReadConfig`时做一次,注册要按每个系统(Building/Script/……)各自的Factory分别做。
- **`GetModConceptDescriptors()`是全部24个concept的DLL导出符号名唯一权威列表**(表本身在`Dependence/common/mod.h/.cpp`，
  不依赖Core的ModTest也要用它；`loader.h`只是转include)——
  `conceptKey`只是内部使用的可读标签(`"Buildings"`/`"Scripts"`等),真正决定探测/注册
  行为的是`getModSymbol`/`registerModSymbol`/`finishModSymbol`三个字符串。
  `Config::AddDllPath`复用这份列表的`getModSymbol`做探测,避免两处维护同一份符号表。
- **头文件不`#include <windows.h>`**——`HMODULE`/`FARPROC`只在`loader.cpp`里出现,句柄
  对外一律是`void*`。这是因为`loader.h`会经`registry.h`被`Source/Forever`下的UE代码
  间接引用,而UE的`CoreMinimal.h`已经拉了一套宏安全的Windows类型子集,再让这个头文件自己
  `#include <windows.h>`有和UE宏冲突的风险,隔离在.cpp里彻底避免这类问题。
- **`RegisterConcept`是模板方法**——直接用`FactoryT*`承接调用方传入的具体Factory类型
  (`BuildingFactory`/`ScriptFactory`等),`reinterpret_cast`成`void(*)(FactoryT*)`函数指针
  调用,不需要为每个concept写一份几乎相同的非模板重载。
- **参数不经过`ModLoader`**——`RegisterMod<Concept>`导出函数签名维持`(factory)`单参数,
  参数完全在`Config`(`GetConceptMods`解析`<concept>_mods`)和`<Concept>Factory`
  (`SetModArgs`把参数表交给Factory,`Create<Concept>(id)`创建实例时直接传给creator函数,
  见`Source/Dependence/README.md`)之间流转,`ModLoader`对参数机制完全无感知。**不要**
  改成"按dll根目录配一份共用参数、经导出函数多带一个`args`参数传下去"的方案——
  `ModLoader`按dll路径工作,根本不知道一次`RegisterMod<Concept>`调用会注册哪些id,没法把
  "哪个id对应哪份参数"这件事做对,已验证过和"按mod id配参数"的真实需求对不上。
- **跨DLL new/delete安全体现在这里**:`RegisterModBuildings`等导出函数把
  `[](const std::string& args) { return new ResidenceHighBuilding(); }`和`[](BuildingMod* b) { delete b; }`成对注册进
  Factory(见`Forever_Mod/README.md`),两者都在mod自己的DLL里,`Factory::Destroy<Concept>`
  调用的正是这对函数指针里的deleter,而不是Factory自己`delete`——保证分配和释放发生在同一
  模块。`ModLoader`本身不直接涉及对象生命周期,只负责把这对函数指针"运进"Factory。
- **同一个mod id由两个dll提供时不拦，只警告**——Debug版dll扫描时已经跳过(见`config.md`)，剩下的情况是
  同一个mod的Release构建产物在两个目录里各有一份：`Config::GetMods()`按绝对路径去重后仍是两条路径，
  `RegisterConcept`会对同一个mod id重复调用`RegisterMod<Concept>`，后一次覆盖前一次，用哪份取决于注册顺序。
  `Config::AddDllPath`发现时打一条Warning(两个dll的路径都写上，2026-11-29)，处理办法是只保留一份构建产物。

### concept与domain对照

| domain | concept |
|---|---|
| map | Terrains / Roadnets / Zones / Buildings / Greens / Components / Rooms |
| populace | Names / Schedulers |
| society | Jobs / Organizations / Services |
| story | Scripts |
| industry | Products / Storages / Manufactures |
| traffic | Vehicles / Stations / Routes |
| player | Assets / Puzzles / Apps / Weapons |
| polit | Parties |

`GetModConceptDescriptors()`里的顺序是Mod screen按钮的显示顺序(`ModPanelWidget`按它遍历)，人为分组，不是字母序。

### `GetModDependencies`导出符号

`kModDependenciesSymbol`整个DLL只有一份，不属于任何concept，由`Config::AddDllPath`在探测concept符号的同一次
`LoadLibrary`里顺带读取，不在描述符表里(表的行是3个per-concept符号)。返回内容是这个DLL里**每个mod id各自**的
依赖列表配对表(`vector<pair<modId, vector<depId>>>`，静态对象指针，调用方只读不释放，和`GetMod<Concept>`
同一套约定)，一个DLL注册的多个互不相关的mod可以各自声明不同依赖；依赖表只按modId做键(要求id跨concept不重名，见CONVENTIONS §5)，
不带concept。给游戏启动配置界面的依赖校验用，见`config.md`。这是存在依赖；同格式的可选导出`kModConsumptionsSymbol`
(`GetModConsumptions`)是消费依赖，只给配置界面标黄，见`Dependence/common/mod.md`"依赖的两种"。

## 依赖关系

- 依赖:无引擎依赖,纯C++(`<windows.h>`只在`.cpp`里)。
- 被谁依赖:`Source/Core/common/config.cpp`(用`GetModConceptDescriptors()`做探测)、
  `Source/Core/common/registry.cpp`(持有全部24个concept唯一的`ModLoader`实例，`RegisterMods`里
  经`ForEachConcept`对每个concept各调一次`RegisterConcept`，导出函数名从`Dependence/common/mod.h`的concept描述表里查，见`registry.md`)。

## 补充说明
- `LoadHandle`(2026-12-05)：`LoadLibrary`后、`BindModHost`之前先比dll的`GetDependenceVersion()`和`FOREVER_DEPENDENCE_VERSION`，
  不一致就打Error、`FreeLibrary`、返回nullptr(`RegisterConcept`跳过这个dll)。发现阶段`Config::AddDllPath`已经筛过一次，这里防发现之后dll被换掉。
  见`Dependence/common/mod.md`"Dependence版本"。
- `Unload(dllPath)`(2026-11-25)：卸载单个dll。调用前必须已经把它的注册项从各Factory注销，由`Registry::UnloadMods`统一做，见`registry.md`"卸载"。
