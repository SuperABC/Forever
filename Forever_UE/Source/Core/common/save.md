# save.h / save.cpp

## 职责

存档/读档的 Core 侧编排：manifest、段版本表、mod 状态的 JSON 读写实现、加载前校验、把存档的 mod 集合应用到当前 Config、恢复 mod 命名计数器。UE 侧的文件、压缩、对话框在 `Source/Forever/Mod/ForeverSaveSubsystem`。

这份文档同时是存档系统的总说明。各个域怎么存，见下面"段"一节列出的各自的 `*_save.md`。

## 需求

1. Tab 暂停界面里有"保存""加载"两个按钮，各自弹出文件选择窗口（`UI/PausePanelWidget`）。开始菜单也能加载存档（`UI/ConfigMenuWidget` 的 `LoadGameButton`）。
2. 存档是单个文件（`.fsav`）。
3. 存档里不出现任何文件路径，换电脑、换文件夹都能用。
4. 加载时检查存档用到的 mod 是否都在，缺了就拒绝并报错。
5. 每个 mod 可以有自己的序列化函数（`SaveState`/`LoadState`，见 `Dependence/common/mod.md`）。

## 文件格式

- **外层**（UE 写）：`"FEVR"` + `SAVE_FILE_VERSION`（u32）+ 未压缩长度（u64）+ zlib 压缩体，见 `Dependence/common/archive.md`。
- **压缩体** = `SaveArchive`：若干个段，每段有名字、段版本、类型（JSON 或二进制）、数据。

## 段

| 段 | 内容 | 说明文档 |
|---|---|---|
| `manifest` | 用到的 mod、脚本名、布局名、计数器、版本 | 本文 |
| `world.map.terrain/roadnet/structures/vegetation/lamps` | 地图与建筑 | `Source/Core/map/map.md` |
| `world.industry` | 产业（产品、仓储、制造） | `Source/Core/industry/industry.md` |
| `world.populace` | 市民、班级、定时器、房产和住处归属 | `Source/Core/populace/populace.md` |
| `world.society` | 组织、岗位、组织定时器 | `Source/Core/society/society.md` |
| `world.polit` | 政策值、各党成员/党首/会议室/执政期数/党代会进度/权力 | `Source/Core/polit/polit.md` |
| `world.traffic` | 站点、线路、车辆 | `Source/Core/traffic/traffic.md` |
| `world.scripts` | 全部 Script 的状态，末尾是 Story 计时器和对话历史 | `Source/Core/story/script.md`、`Source/Core/story/dialog_history.md` |
| `world.player` | 时钟、生命值、物品、房间里的物品 | `Source/Core/player/player.md` |
| `ue`（JSON） | 操控的市民/车辆、位置朝向、视角、激活的武器、弹匣余量 | `Source/Forever/Mod/ForeverSaveSubsystem.md` |

`BuildArchive`/`BuildManifest` 接收 `SaveWorld`，即 map/populace/society/industry/traffic/story/player 的指针。`map` 为 nullptr 时不是可存档状态，`BuildArchive` 返回空档案（不写只有 manifest 的残档：`ValidateArchive` 要求每个段都在、读不回来），调用方应先判断有 map。其余没生成的域传 nullptr，对应的段就不写（
`map` 为空时只写 manifest；`society` 的段依赖 `populace` 非空）。

读档时全部域按存档恢复，并跳过 game_start 广播。

## 为什么存结果、不存种子

世界生成不保证逐字节复现：
- 随机数现在是带种子的(见`Dependence/common/random.md`)，但生成过程还依赖 `unordered_map` 的遍历顺序，有些地方以指针为键，同种子也可能有细微差异(CoreTest random 套件验证同种子跨进程生成的全部存档段一致，econ/demography/polit 套件验证同种子逐日摘要/日志一致)；
- 没配种子的流是随机播种的。

所以存档存的是生成结果本身，读档时按结果重建，不调用任何 mod 的 Layout/Distribute。好处是：只改生成算法不影响旧存档，也不用为此升版本号。

## 版本号（四层）

每一层只管自己的格式。改哪部分只升哪部分，旧存档不会因为改了一个域就全部要迁移。

| 层 | 位置 | 管什么 | 谁维护 |
|---|---|---|---|
| 文件格式版本 | 外层头 | 外壳布局：头字段、压缩方式、段表结构 | `SAVE_FILE_VERSION`/`SAVE_FILE_MIN_VERSION`（`Dependence/common/archive.h`） |
| 段版本 | 段表里每段各带一个 | 该段的数据布局 | `GetSaveSectionVersions`（本文件），每段 `{名字, current, minimum}` |
| mod 状态版本 | manifest 里每个 (concept, id) 各一个，每份 mod 状态前面也带一个 | mod 自己 `SaveState` 写出的数据 | mod 自己的 `GetStateVersion()` |
| 游戏版本字符串 | manifest | 只用于显示和排查，不参与判断 | `SAVE_GAME_VERSION`，发版时手动改 |

判断规则：
- 任何一层比当前代码新，就拒绝读档。
- 文件层和段层比当前旧时：比 minimum 还旧的拒绝；否则按版本号逐级迁移（迁移函数集中写在本文件里）。
- 游戏发布前，改了数据布局也**不升版本号、不写迁移**，旧存档失效也没关系，测试时重新存档即可；除非另有说明。发布之后才按"改了布局就升 current 并补迁移"执行。
- mod 层不由 Core 迁移：`StateReader::GetSavedVersion()` 交给 mod，由 mod 自己在 `LoadState` 里判断旧数据怎么读。

所有段都必须存在：`ValidateArchive` 发现缺任何一段直接拒绝，各域 `Load` 遇到缺段也按错误返回（给出 `error`），没有"缺段就重新生成/跳过"的兼容路径。

## 读档失败的回收(2026-11-29)

某个域的 `Load` 中途失败(段截断、mod 不可用、异常)时返回 nullptr，UE 侧退回重新生成这个域，所以失败的 `Load` 必须把现场还原：
- **自己建的对象全部释放**：各域都用 `unique_ptr` 持有新建的域对象，成功才 `release`。地图另有一步 `MapSaveCodec::DiscardUnowned`，补删读进来但还没挂到持有者上的园区/建筑/门/道路/导航边(见 `Core/map/map.h`)。
- **写到别的域上的东西撤回**(否则留着指向已删对象的指针，退回重新生成时还会在上面接着加)：
  - 人口：地图上的园区/建筑/房间房主、户、在场的人，改回读之前的值；
  - 社会：市民身上的岗位(`Citizen::SetJob`)；
  - 交通：车辆占/预定的车位(`ParkingSlot::parkedVehicle/reservedBy`)；
  - 玩家：放进房间的物品，摘下来删掉。

  做法都是在域对象的 `unique_ptr` 之后声明一个撤回用的局部对象，析构顺序保证它先于域对象析构跑。
- 产业、政治、脚本状态段不写别的域(政治的 `Bind` 在全部读完之后)。

CoreTest save 套件的 `CheckDomainLoadFailureCleanup` 逐段截掉最后一个字节读档，检查上面几项撤回干净，并反复失败读档看进程内存每轮平均增长(总增长有堆不归还造成的十几MB抖动，所以不看总量)。

## 不存的内容

- 门开合到一半的动画状态：读档后门全部关着。
- 行驶中车辆的速度。
- 市民走路：存即时状态（当前位置起的剩余路径、目的地、速度）和"是否已实例化"，读档后沿同一条路继续走，见 `Forever/Framework/ForeverPopulaceFrameworkComponent.md`。
- 手机和 App 的画面状态。
- 对话队列和谜题的中间状态：这两种情况下拒绝保存。
- UE 侧运行时增删的树：目前没有调用方。以后若要增删树，必须先改 Core 的 Vegetation 再同步到 UE，保证存档只存 Core 那一份。

## 跨域引用

`common/save.h`（`SaveRefs` 命名空间）统一各域段之间的引用编码，只用各类的公开接口：
- Room/Component：（所属 Building 名字, 在 `GetRooms()`/`GetComponents()` 里的下标）；
- Time：年月日时分秒毫秒逐个写。

同一个文件里还有几个读写工具：
- `LiveIds`/`LookupId`：mod 实例到注册 id 的映射；
- `WriteModState`/`ReadModState`：mod 状态，即状态版本 + JSON 文本。

## 关键设计

- **manifest**（`SaveManifest`）：
  - `mods`：按 `(config.json 的 "<concept>_mods" key, modId)` 记，带参数字符串、`stateVersion`、`counter`。同一个 id 可能在不同 concept 里重名，所以必须带 concept。当前取"保存时启用的全部 mod"，比"真正用到的"略宽，以后可以收窄。
  - `storyScripts` / `mainStory`：Story screen 的脚本只存名字（不含路径和扩展名），读档时按 `Config::GetScriptPath` 重新解析成本机路径。
  - `scripts` / `layouts`：资源检查用的脚本名和 `.layout` 模板名（模板名取自各建筑的 `GetFloorSpecs` 快照）。
  - `gameVersion`：只用于显示和排查。
- **存档里不出现文件路径**：脚本、布局、mod 都只存名字和 id；`dll_paths/resource_paths` 不进存档。
- **24 个 concept 的统一操作表**（`GetConceptOps`，用模板 + 成员函数指针生成；concept 清单来自 `Registry::ForEachConcept`，这里不再自己列一遍）：枚举存活实例（计数器、状态版本）、临时建实例取状态版本、恢复计数器、检查是否已注册。
- **加载前校验分两段**：
  1. `ValidateArchiveStructure`（不改状态）：只查存档自身的段版本、必需段和 manifest；不依赖当前启用了哪些 mod，能在旧世界还运行时先做。
     `ValidateArchive` 是它的组合：结构通过后再调 `ValidateManifestForCurrentConfig`，一次返回全部错误，给不涉及切换关卡的调用方用。
  2. 新世界 `BeginPlay` 才 `ApplyManifestConfig`：把存档的 mod 集合和剧情脚本设成当前 Config（只改内存，不写回 config.json），
     并 `ReloadModArgs`。旧世界此时已经完整销毁、mod DLL 已全部卸载，所以 `RandomRegistry::Reset()` 不会碰到活着的旧流。
     之后依次做 `ValidateManifestForCurrentConfig`（每个 `(concept, id)` 都有已发现的 DLL 提供、每个 mod 声明的依赖也在存档的
     mod 集合里、脚本和布局资源都能找到；资源检查前会先 `Config::RescanFiles`）、`ValidateModsRegistered`（mod 已注册进 Factory）、
     `ValidateModStateVersions`（只对 `stateVersion>0` 的 mod 临时建实例比较）。

     `CaptureConfigSnapshot` 在修改前取旧配置；UE 把快照放进 `FForeverPendingLoad`，新世界整个读档成功前任何失败都会在
     `AForeverFrameworkActor::EndPlay` 用 `RestoreConfig(snapshot, false)` 恢复旧配置（不把旧DLL加载回菜单）。
     这也覆盖目标 mod 校验、恢复世界途中抛异常的情况。成功走完 `BeginNearDetail` 才清掉恢复标记。
- **命名计数器复位(新开局)**：`ResetInstanceCounters` 把所有已启用 mod 的计数器清零，UE 在每局的"加载模组"阶段调用(读档不调)。mod dll 由 `Registry` 常驻加载，计数器是 dll 里的 static，不清的话同一进程第二次开局名字会接着上一局往下编。
- **命名计数器恢复(读档)**：`RestoreInstanceCounters` 由 `AForeverFrameworkActor::BuildMapTerrain` 在地图按存档恢复之后、其余域恢复之前调用。之后新建的 mod 实例会从存档时的编号接着往下编，不和恢复出来的名字撞。
- **JsonStateWriter/Reader**：Writer 用"层级栈 + 闭合时挂回父节点"的方式构建 JSON，不持有指向容器内部的指针；Reader 只做 const 访问。二进制数据用 base64 存成字符串。

## 后续可选

- 读档时检查 mod DLL 的版本或哈希（现在只检查在不在）。
- 游戏内读档时加载启动时没加载的 DLL（现在只能重启）。
- 存档缩略图和元数据（保存时间、游戏内时间、操控的人物），供存档列表界面用。
- 缩小存档体积（目前压缩后约 20MB，大头是地形格子和导航图）。

## 依赖关系

- 依赖：`Dependence/common/{archive,mod,json}.h`、`common/config.h`、`common/registry.h`、各域主头文件里的 `XxxSaveCodec`。
- 被谁依赖：`Source/Forever/Mod/ForeverSaveSubsystem`、`Source/Forever/Framework/ForeverFrameworkActor`。
- 存档引用`SaveRefs`依赖：`archive.h`(`ByteWriter`/`ByteReader`)、`json.h`、`utility.h`(`Time`)、`map/map.h`/`building.h`/`room.h`/`component.h`。
- `SaveRefs`被谁依赖：`populace`/`society`/`traffic`/`industry`/`player`各域的存档读写代码。

## 随机流状态(`world.random`)

`BuildArchive`最后追加`world.random`段(`SAVE_SECTION_RANDOM`)：每条流 `key("mod:<id>"/"domain:<name>")、seed、state[4]`(`RandomRegistry::Snapshot`)。**这一段是可选的**——`ValidateArchive`不要求它存在，旧档没有就按config重新播种；不升版本号。读档在所有阶段之后(`ForeverFrameworkActor`的最后一个阶段)调`SaveGame::RestoreRandom`覆盖流状态——重建过程中构造Citizen等会抽随机，最后覆盖才能让随机序列停在存档那一刻。manifest里mod的`args`保留`--seed N`原样，读档`ReloadModArgs`会重新登记同样的mod种子。

## 存档引用(SaveRefs)

**跨域存档引用的统一编码**：人口/社会/交通等域的存档都用这一套(只用各类的公开接口)，是头文件内联实现的`namespace SaveRefs`，没有`.cpp`。

### 关键设计

- **Room/Component**：编码成(所属Building名字, 在`building->GetRooms()`/`GetComponents()`里的下标)。地图段按存档原样恢复，读回来的下标和保存时一致；建筑名为空/下标无效/越界一律读回`nullptr`，不崩溃。
- **Time**：年月日时分秒毫秒逐个写成`I32`。
- **mod实例 <-> 注册id**：`LiveIds(factory)`从Factory的存活实例表(`GetLiveInstances`)建一张"实例 -> 注册id"的表，`LookupId`查表。要用Factory的注册id而不是`mod->GetType()`，因为两者不一定相等。
- **mod自己的状态**：`WriteModState`/`ReadModState`写/读"状态版本+JSON文本"(`JsonStateWriter`/`JsonStateReader`)，mod没有实现`SaveState`时是`"{}"`；读时文本解析失败返回false(调用方打警告，mod保持新建时的状态)，文本为空视为成功。
- 详见`save.md`"跨域引用"一节。
