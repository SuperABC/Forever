# Core 概览

## 职责

`Source/Core` 是和 UE 无关的纯 C++ 静态库，持有一局游戏里全部 domain 的领域系统类（世界数据 + 规则），消费 `Source/Dependence` 提供的 `<Concept>Mod`/`<Concept>Factory` 可扩展点。**Core 只处理所有 mod 的共性**：它通过 `<Concept>Mod` 基类的字段/虚方法和 Factory 注册的静态函数指针与 mod 打交道，不认识任何具体 mod 的 id、类型名或业务含义。

## 目录

| 目录 | 内容 | 入口文档 |
|---|---|---|
| `common/` | `config`（读写 `config.json`、扫描 mod DLL/资源目录、启用状态与参数）、`loader`（`ModLoader`：加载/卸载 mod DLL 并调用导出注册符号）、`registry`（`Registry` 单例：持有 24 个 concept 的 Factory，管理 DLL 生命周期与启用参数）、`implement`（`RequestImplement`/`RequestRoutes`：mod 和脚本通过 `RequestHandle` 查询 Core 的实现）、`step`（世界按时间推进一步的唯一实现）、`save`（存档编排与跨域引用编码 `SaveRefs`）、`class`（共享前向声明）、`daylight`（由日期和纬度算日出日落、亮灯时段） | `common/*.md` |
| `map/` | `Map`（地形网格、导航图、占位/落地流程）、`Terrain`、`Roadnet`、`Zone`、`Green`、`Building`/`Component`/`Room`/`RoomLights`、`Door`/`ElevatorFront`、`ElevatorCabin`、`Vegetation`、`Lamps`、`Pier`、`Surface`（六面标签和材质）、导航/地形覆盖图烘焙、存档 `MapSaveCodec`（在 `map` 里） | `map/map.md` |
| `populace/` | `Populace`、`Citizen`、`Household`、`Name`、`Scheduler`、学历/班级（`experience`/`school`）、人口推进（`demography`）、亲缘（`kinship`）、存档 | `populace/populace.md` |
| `society/` | `Society`、`Organization`、`Job`、账本（`ledger`）、经济日结/月结（`economy`）、结算（`settlement`）、股市（`market`）、投资（`investor`）、国库（`treasury`）、迁入/离城（`immigration`/`emigration`）、公共服务（`service`）、存档 | `society/society.md` |
| `polit/` | `Polit`、`Party`、可调政策（`policy`）、权力词汇（`power`）、选举、党代会、政治日志、存档 | `polit/polit.md` |
| `story/` | `Story`、`Script`、`Milestone`、`DialogHistory`、主线读取与计时器、脚本/计时器/对话历史存档 | `story/story.md`、`story/script.md` |
| `industry/` | `Industry`、`Product`、`Storage`、`Manufacture`、存档 | `industry/industry.md` |
| `traffic/` | `Traffic`、`Vehicle`、`Station`、`Route`、路口通行（`junction`）、铁路（`rail`）、存档 | `traffic/traffic.md` |
| `player/` | `Player`（时钟、背包槽位、武器）、`Asset`/`EstateAsset`/`VehicleAsset`、`Phone`/`App`（含 Core 内置 App 和导航）、短信（`sms`）、全局设置（`settings`）、音乐（`music`）、`Puzzle`、`Weapon`、`Weather`/`Wind`、存档 | `player/player.md` |

## 关键设计

- **统一的 mod 持有模式**：领域本体类构造时 `factory->Create<Concept>(id)` 拿一个 `<Concept>Mod` 实例并独占持有，析构时 `factory->Destroy<Concept>(mod)`（走 mod 注册的 deleter，见 `CONVENTIONS.md` 第 4 节），`GetMod()` 把实例暴露给外部只读使用。mod 输出的容器 Core 只读、只拷贝，不就地修改。
- **`<Concept>Factory` 放在 `Source/Dependence`，不放在 `Core`**——Mod DLL 只链接 `Dependence.lib`。Factory 实例由 `Registry` 单例持有（进程内唯一），各域管理类在构造时通过 `Registry::Get().Get<Concept>Factory()` 取引用。完整 concept 对照表见 `Source/Dependence/README.md`。
- **mod DLL 只在一局期间留在进程里**：开局由 `Registry::RefreshMods()` 加载并注册，一局结束由 `Registry::UnloadMods()` 注销、卸载（见 `common/registry.md`）。Registry 和 Factory 对象本身常驻进程，但注册项与函数指针只在对应 DLL 加载期间有效。
- **“启用”= 已注册且在 `config.json` 对应的 `<concept>_mods` 数组里**：`Registry::ReloadModArgs()` 把数组内容灌给各 Factory，没启用的 id `Create<Concept>` 返回空，领域类把它当成“构造失败/这个 mod 不存在”处理。
- **世界推进只有一份实现**：`WorldStep::Step` 按固定顺序推进各域，UE 层（`AForeverFrameworkActor::StepWorld`）和测试程序（`Source/Test/Core`）共用；Core 看不到的部分（应用脚本 Change、Actor 增删、计时器/UI 等）由调用方通过 `WorldStepHooks` 注入，见 `common/step.md`。
- **随机数可复现**：Core 各域在 `CORE_RANDOM_SCOPE("core.<domain>")` 作用域里取随机数（包括 `core.map`/`core.populace`/`core.society`/`core.industry`/`core.polit`/`core.story`/`core.traffic`/`core.weather`/`core.service`）；mod 实例在自己的流里（`RandomRegistry`），种子来自 `config.json` 的顶层 `seed` 和每个 mod 的 `--seed`，见 `Dependence/common/random.md`。
- **存档**：每个域一个 `<Domain>SaveCodec`，定义在域的主头文件里（如 `map/map.h` 的 `MapSaveCodec`、`populace/populace.h` 的 `PopulaceSaveCodec`），没有独立的 `*_save.h/.cpp`；由 `common/save` 编排成分段文件，见 `common/save.md`。

## 依赖关系

- 依赖：`Source/Dependence`（mod 接口、Factory、几何/脚本原语、JSON、随机、存档归档）。
- 被谁依赖：`Source/Forever`（UE 模块，`AForeverFrameworkActor` 创建并驱动各域，各 `UForever*FrameworkComponent` 把域数据翻译成 UE 表现）、`Source/Test/Core`（CoreTest，不带 UE 直接跑 Core）、`Tools/ModHost` 等工具。
- Core 不依赖 `Source/Basic` 和任何 `Forever_Mod`——它们只在运行时以 DLL 形式被 `ModLoader` 加载。
