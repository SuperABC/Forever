# Registry

## 职责

持有全部 24 个 concept（对照表见 `common/loader.md`）的 `ModLoader` 和 24 个 Factory，统一管理 mod DLL 的加载、注册、启用参数和卸载。`Registry`/Factory 是进程内单例；各域持有者（`Map`/`Populace`/`Society`/`Story`/`Industry`/`Traffic`/`Player`/`Polit` 等）只在开局期间创建对象并持有 Factory 的引用，每局重新生成。

## 关键设计

- 用函数内 static 实现懒汉单例（`Get()`，首次调用时构造）：Core 必须保持 engine-agnostic，不挂在 UE Subsystem 生命周期上。`Registry` 是 `Core.lib` 静态链接进宿主模块后的进程级对象，活得比任何一局长；这不意味着 mod DLL 也一直加载着。
- 构造函数依次 `CheckConceptList()`、按 `Config::GetMods()` 调 `RegisterMods`、再 `ReloadModArgs()` 兜底，保证第一次拿到单例时 Factory 已有参数可用。
- **DLL 只在一局期间加载**：`RefreshMods()` 对 `loadedDllPaths` 里没有的配置路径补做 `RegisterConcept`，然后 `ReloadModArgs()`；已经加载的路径不重复注册。一局结束时 `UnloadMods()` 注销并 `FreeLibrary`。所以正常情况下退出回菜单后 `RefreshMods()` 会把配置里的 DLL 全部重新加载；只有因泄漏被留下的 DLL 会跳过。加载失败的路径不记进 `loadedDllPaths`，下一局会重试。
- **`ReloadModArgs()` 只刷新参数，不扫描 DLL**：先 `RandomRegistry::Reset()`，登记顶层 `seed`，再把每个 `<concept>_mods` 条目用 `RandomRegistry::ExtractSeed` 剥掉 `--seed N`（mod 构造函数收到的参数里没有它）并登记给对应 mod id，最后把参数表交给各 Factory。它不重新加载 DLL；换配置后用 `RefreshMods()`，只换参数才用 `ReloadModArgs()`。`SaveGame` 的配置切换/恢复也走 `RefreshMods()` / `ReloadModArgs()`。
- `modLoader` 与 24 个 Factory 都是 `Registry` 的成员，但成员对象活着不代表注册项可用：Factory 存的 creator/deleter 和静态查询函数指针指向 DLL 代码段。`UnloadMods()` 必须先 `UnregisterExcept(keepIds)` 再 `FreeLibrary`；留下未卸载的 DLL 时它的注册项也一并留下。

## 24 个 concept 的清单：`ForEachConcept`

- `ForEachConcept(fn)` 对每个 concept 调一次 `fn(conceptKey, factory, &Factory::CreateXxx, &Factory::DestroyXxx)`。`RegisterMods`、`ReloadModArgs`、`CheckModRegistered`、`GetLiveInstanceCounts`/`UnloadMods` 和 `save.cpp` 的 `GetConceptOps` 都从它遍历，不各自维护一份清单。
- 导出函数名从 `Dependence/common/mod.h` 的 `GetModConceptDescriptors()` 查；`ReloadModArgs` 的 JSON key 用 `ModConceptJsonKey(conceptKey)` 算，不在 `registry.h` 重复写。
- 构造时的 `CheckConceptList()` 核对清单与 `GetModConceptDescriptors()` 一一对应（不缺、不多、不重复），不一致抛 `InternalException`。
- 新增 concept 要改：① `Dependence/common/mod.cpp` 的导出符号表加一行；② `registry.h` 的 `ForEachConcept`、getter 和成员各加一项；③ `Test/Mod/mod_checks.cpp` 的 `AllFactories` 和 `ModTestHost` 各加一行（ModTest 启动时也会核对）。不用宏生成 getter，是为了保留成员函数名在编辑器里的直接跳转和搜索。

## 卸载：mod DLL 只在一局期间留在进程里

目标：菜单界面（刚打开程序或打完一局退回来）进程里没有 mod DLL，可以随意添加、去掉、替换；编辑器和打包版一样。

- `UnloadMods()` 在一局结束、各域都销毁、`Script::ClearCache()` 之后调用（UE 是 `AForeverFrameworkActor::EndPlay`）：
  1. `GetLiveInstanceCounts()` 数 24 个 Factory 里还活着的 mod 实例（正常应为空）。
  2. 有活实例的 DLL 留下，连同它提供的全部 mod id 的注册项（销毁那个实例还要用这个 DLL 注册的 deleter），其余 DLL 进“要卸载”名单。DLL 和 mod id 的对应关系是加载时从 `Config::GetModIdsForDll` 抄的 `dllModIds`。
  3. 每个 Factory `UnregisterExcept(keepIds)`：必须先注销，再卸载 DLL。
  4. `ModLoader::Unload` 逐个 `FreeLibrary`，从 `loadedDllPaths` 里去掉。
  5. 有泄漏就写 Warning（哪个 id、几个实例、留下了哪个 DLL），并返回 `UnloadReport`（`unloadedDlls`/`keptDlls`/`liveInstances`）。
- 只留有活实例的 DLL 是安全的：mod 之间不互相调用代码（每个 DLL 只链接 Dependence，彼此只通过 id 字符串打交道）。泄漏的 Core 对象如果还抓着别的 DLL 的实例，那些实例同样在存活名单里，对应 DLL 也会留下。
- “卸载时还有活实例”是 bug（某个对象没跟着一局结束销毁），这条保护只是让它不至于崩溃。它只看得见 mod 实例，别处存下的函数指针/字符串指针发现不了——UE 侧要守的规则见 `CONVENTIONS.md` 第 13 节。
- **平时 DLL 是卸载的**，所以要用 Factory 的地方得先 `RefreshMods()`（不是 `ReloadModArgs()`）：开局、`SaveGame::ApplyManifestConfig`/`RestoreConfig`（读档前核对 mod 状态版本）。菜单里校验失败不进游戏时，UE 再调一次 `UnloadMods()` 卸回去；游戏进行中不能调。
- **mod 的 static 状态每局重置**是卸载的副产品（DLL 重新 `LoadLibrary`）。`SaveGame::ResetInstanceCounters` 仍在新开局调用，用于复位因泄漏而留驻、没有重新加载的 DLL 的计数器。
- **Core 自己的进程级 static 不受 DLL 重载影响**，需要每局显式复位：例如 `Map::InitTerrains` 开头的 `Node::SetCount(0)`，否则同一进程第二局的节点 id 会接着上一局往后编，同种子的世界和第一局不同。
- **做不到的**：mod 的 UE 内容（pak/挂载的 Content 目录）不卸载，见 `Forever/Mod/ForeverModSubsystem.md`。

## `CheckModRegistered(id)`：主线剧情 `.script` 的 `mod_dependences` 校验用

对全部 24 个 Factory 各查一次 `CheckRegistered(id)`，只要有任意一个认得这个 id 就返回 `true`——不看 id 的格式（`<concept>_<name>` 只是弱约定）。id 按约定全局唯一（`CONVENTIONS.md` 第 5 节），所以不存在靠 concept 区分的同名 id。供 `AForeverFrameworkActor::ValidateMainStoryDependencies()` 做全局 OR 匹配，见 `Core/story/script.md`。

## “注册”和“启用”

- Factory 的 `registries` 记录 DLL 声明的 id，`configuredArgs` 记录 `config.json` 对应 `<concept>_mods` 里列出的 id。**没在配置里列出的 id 视为未启用**：全部 24 个 Factory 的 `CreateXxx`/`CheckRegistered`/`GetRegisteredIds` 都同时要求两张表都认；`OrganizationFactory`/`SchedulerFactory`/`ZoneFactory`/`BuildingFactory` 的 `GetPower`/`Assign`/`RandomAcreage`/`GetAcreageMin`/`GetAcreageMax` 等静态查询也接入这个判断。每个 Factory 用私有的 `IsEnabled(id)` 做这件事。
- `config.json` 里所有在用的 `Basic.dll` 默认实现 id 必须列在对应 `<concept>_mods` 里，否则“消失”；`Populace::InitNames()` 用到的 `name_chinese` 不列会直接抛异常导致进不去，见 `populace.md` 的 `InitNames`。
- `RoadnetFactory`/`NameFactory` 与其余 Factory 用同一套“启用即认领”语义；它们的特别之处只是 `Config` 层的**单选**——一次只启用一个路网布局/取名算法，“用哪一个”由 `Map::InitRoadnet()`/`Populace::InitNames()` 问 `Config::GetUniqueConceptMod`。`Config::NormalizeUniqueConcepts()` 保证这两个 `<concept>_mods` 数组至多一项（保留第一个已发现的，见 `config.md`）。

## 权重上限：`ClampModWeight`

mod 自定义的抽签权重一律限制在 [0,1]，防止 mod 作者写很大的权重让自己的东西出现得过多。范围包括：建筑 `GetPower(area)`、绿化 `GetPowerFree`/`GetPowerLinked`、日程/组织 `GetPower`、房间 tag 权重（`GetTags`）。

- **运行时**：Core 用这些权重的地方（`Map::PickRandomBuildingId`、建筑候选登记 `AddCandidate`、绿化区选 mod、`Populace::AssignSchedulers`、`Society` 选组织、`Building::PickTaggedRoom`）都先过 `ClampModWeight(weight, kind, id, detail)`：超出 [0,1] 夹紧（负数和 NaN 按 0）并写 Warning。同一 `(kind, id, detail, 原值)` 只警告一次（进程内静态表）；DLL 每局重新加载，改了值会重新提示。Dependence 的 Factory 照旧返回 mod 原值。
- **测试**：ModTest 的 `ValidateConcept`（`Test/Mod/mod_checks.cpp` 的 `CheckWeight`）对每个建筑（除 `AREA_PLACEHOLDER` 外每个分区）、绿化、日程、组织、房间 tag 检查原值是否在 [0,1]，超出算失败。概率类字段（`stateOwnedChance`）不是权重，不在这条规则里。

## 依赖关系

- 依赖：`common/loader.h`（`ModLoader`）、`common/config.h`、`common/random.h`、24 个 `*_factory.h`（`Source/Dependence` 下 map/player/populace/society/story/industry/traffic/polit 八个子目录的 factory 头）。
- 被谁依赖：Core 各域持有者的构造函数取 Factory 引用；`SaveGame`（读档时切换配置/参数）；`Source/Forever/Framework/ForeverFrameworkActor.cpp`（`BeginPlay` 调 `RefreshMods()`，`EndPlay` 调 `UnloadMods()`）。

## 种子（`--seed`）

`ReloadModArgs` 先 `RandomRegistry::Reset()`，再读 config 顶层 `seed` 登记全局种子，并对每个 `<concept>_mods` 条目用 `RandomRegistry::ExtractSeed` 剥掉 `--seed N`、把种子登记给该 mod id，所以 24 个 concept 都支持 `--seed`。`ModLoader::LoadHandle` 加载 DLL 后调用它导出的 `BindModHost`（见 `FOREVER_MOD_BIND_HOST`，`Dependence/common/mod.md`），把 Core 的随机 host 和 `debugf` 输出函数交给 DLL 自己那份 Dependence。详见 `Dependence/common/random.md`。
