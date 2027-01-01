# save.h / save.cpp

## 职责

存档/读档的 Core 侧编排：manifest、段版本表、mod 状态的 JSON 读写实现、加载前校验、把存档的 mod 集合应用到当前 Config、恢复 mod 命名计数器。UE 侧的文件、压缩、对话框在 `Source/Forever/Mod/ForeverSaveSubsystem`。各域自己的布局见下面“段”一节列出的各域文档。

## 文件格式与段

- 外层（UE 写）：`"FEVR"` + `SAVE_FILE_VERSION`（u32）+ 未压缩长度（u64）+ zlib 压缩体，见 `Dependence/common/archive.md`。
- 压缩体是 `SaveArchive`：若干个段，每段有名字、段版本、类型（JSON 或二进制）、数据。
- `SaveWorld` 收 map/populace/society/industry/traffic/story/player/polit 指针。`BuildArchive` 在 `map` 为空时返回空档案（没有 map 不是可存档状态，不写只有 manifest 的残档）；有 map 时写 `manifest` 和 `world.map.*`，其余段按对应域非空决定是否写（`world.society` 依赖 `populace`，`world.polit` 挂在 `populace` 分支下），`world.scripts` 总是写，`world.random` 最后追加。读档时全部域按存档恢复，`world.scripts` 存在时跳过开局的 `game_start` 广播。

| 段 | 内容 | 说明文档 |
|---|---|---|
| `manifest` | 用到的 mod、脚本名、布局名、计数器、版本 | 本文 |
| `world.map.terrain/roadnet/structures/vegetation/lamps` | 地图与建筑 | `Source/Core/map/map.md` |
| `world.industry` | 产业（产品、仓储、制造） | `Source/Core/industry/industry.md` |
| `world.populace` | 市民、班级、定时器、房产和住处归属 | `Source/Core/populace/populace.md` |
| `world.society` | 组织、岗位、组织定时器 | `Source/Core/society/society.md` |
| `world.polit` | 政策值、各党成员/党首/会议室/执政期数/党代会进度/权力 | `Source/Core/polit/polit.md` |
| `world.traffic` | 站点、线路、车辆 | `Source/Core/traffic/traffic.md` |
| `world.scripts` | 全部 Script 的状态，之后是 Story 计时器和对话历史 | `Source/Core/story/script.md`、`Source/Core/story/dialog_history.md` |
| `world.player` | 时钟、生命值、物品、房间里的物品 | `Source/Core/player/player.md` |
| `world.random` | 所有随机流的 key/seed/state | 本文“随机流状态” |
| `ue`（JSON） | 操控的市民/车辆、位置朝向、视角、激活的武器、弹匣余量 | `Source/Forever/Mod/ForeverSaveSubsystem.md` |

**必需段**：除 `world.random` 外，`GetSaveSectionVersions()` 里的每个段都必须存在。`ValidateArchiveStructure` 发现缺任何必需段就拒绝；各域 `Load` 遇到缺段也返回失败，UE 读到任一必需段失败就中止整次读档并回菜单，不会缺段就重新生成那一域或跳过。

## 为什么存结果、不存种子

世界生成不能保证逐字节复现：随机流有种子（`Dependence/common/random.md`），但生成过程还依赖 `unordered_map` 的遍历顺序，有些地方以指针为键，同种子也可能有细微差异；没配种子的流是随机播种的。所以存档存生成结果本身，读档时按结果重建，不调用任何 mod 的 `Layout`/`Distribute`。改变生成算法不会改变已有存档的读档方式。

## 版本号（四层）

| 层 | 位置 | 管什么 | 谁维护 |
|---|---|---|---|
| 文件格式版本 | 外层头 | 外壳布局：头字段、压缩方式、段表结构 | `SAVE_FILE_VERSION`/`SAVE_FILE_MIN_VERSION`（`Dependence/common/archive.h`） |
| 段版本 | 段表里每段各带一个 | 该段的数据布局 | `GetSaveSectionVersions`（本文件），每段 `{名字, current, minimum}` |
| mod 状态版本 | manifest 里每个 `(jsonKey, modId)` 各一个，每份 mod 状态前面也带一个 | mod 自己 `SaveState` 写出的数据 | mod 的 `GetStateVersion()` |
| 游戏版本字符串 | manifest | 只用于显示和排查，不参与判断 | `SAVE_GAME_VERSION`，发版时手动改 |

- 文件层或段层比当前支持的 `current` 新、比 `minimum` 旧，都拒绝读档。当前全部段的 `current`/`minimum` 都是 1，没有迁移路径。
- 开发阶段改数据布局不改存档版本号、不写旧数据迁移（`AGENTS.md` 第 12 节）。
- mod 层不由 Core 迁移：`StateReader::GetSavedVersion()` 交给 mod，由 mod 自己在 `LoadState` 里判断。
- `ValidateModStateVersions` 只对 manifest 里 `stateVersion>0` 的 mod 检查：临时创建一个实例取当前版本，存档版本比当前高就报错。

## manifest

- `SaveManifest` 含 `gameVersion`、`mainStory`、`storyScripts`、`mods`、`scripts`、`layouts`。
- `mods` 的每条是 `SaveModRecord{conceptKey(jsonKey), modId, args, stateVersion, counter}`：`conceptKey` 指明属于哪个 concept/Factory（id 本身按约定全局唯一，不靠 concept 区分同名 id）；`args` 保留 config 里的参数串（包括 `--seed N`，读档重新登记同样的 mod 种子）。保存的是**当前启用的全部 mod**（按 jsonKey 排序），不只是有存活实例的；`counter`/`stateVersion` 取各 Factory 存活实例里的最大值，没有存活实例时分别为 -1/0。
- `storyScripts`：Story screen 的脚本名（只存不含路径和扩展名的名字），读档时按 `Config::GetScriptPath` 重新解析成本机路径；`mainStory`：主线 ScriptMod 名，原样套回 `main_story`。
- `scripts`/`layouts`：资源检查和 `SaveGame::ValidateManifestForCurrentConfig` 用的脚本名、`.layout` 模板名（模板名取自各建筑的 `GetFloorSpecs()` 快照，不读重建后为空的 mod `floors`）。`scripts` 是 `storyScripts` 去重后的名字集合；`layouts` 排序去重。
- `gameVersion` 只用于显示和排查。存档里不出现文件路径：脚本、布局、mod 都只存名字和 id；`dll_paths`/`resource_paths` 不进存档。

## 读档应用与恢复顺序

1. `ValidateArchiveStructure`（不改状态）：只查存档自身的段版本、必需段和 manifest 解析，不依赖当前启用了哪些 mod，可以在旧世界还运行时先做。`ValidateArchive` 是它的组合：结构通过后再调 `ValidateManifestForCurrentConfig`，一次返回全部错误。
2. 新世界 `BeginPlay` 才 `ApplyManifestConfig`：先保存当前 Config 快照，把当前所有 concept 的 mod 列表清空后按 manifest 填回（存档里没出现的 concept 就是没启用 mod），解析 `storyScripts`、设置 `mainStory`，然后 `Registry::RefreshMods()` 补加载当前配置的 DLL 并 `ReloadModArgs()`。之后依次做：
   - `ValidateManifestForCurrentConfig`：每个 `(jsonKey, id)` 都有已发现的 DLL 提供；每个 mod 声明的存在依赖也在存档的 mod 集合里；`Config::RescanFiles()` 后脚本名（`story_scripts` 直接配置的脚本也接受）和布局模板都能找到。
   - `ValidateModsRegistered`：mod 已注册进对应 Factory。
   - `ValidateModStateVersions`：见“版本号”。
   此时旧世界已经完整销毁、mod DLL 按每局生命周期卸载过，`Registry` 里的随机流重置和重新登记不会碰到活着的旧世界。
3. `CaptureConfigSnapshot` 在修改前取旧配置；UE 把它放进待处理读档，新世界整个读档成功前任何失败都会在 `AForeverFrameworkActor::EndPlay` 用 `RestoreConfig(snapshot, false)` 恢复旧配置（只恢复字段，不把旧 DLL 重新加载进菜单）。覆盖目标 mod 校验、恢复世界途中抛异常的情况；成功走完才清掉恢复标记。
4. `RestoreConfig(snapshot, reloadMods)` 恢复 `conceptMods`/`storyScripts`/`mainStory`；`reloadMods=true` 时再 `Registry::RefreshMods()`，`false` 用于旧世界已卸载、还没开新局的回菜单路径。

**命名计数器**由 DLL 里的 static 维护：

- 新开局：加载模组的阶段调 `ResetInstanceCounters()`，对所有已启用 mod 临时创建实例、`SetInstanceCounter(0)`、销毁（读档不调）。正常卸载重载的 DLL 计数器本来就是 0；因泄漏被 `Registry` 留在进程里的 DLL 不会重新加载，显式清零才保证第二局名字不接上一局。
- 读档：地图按存档恢复后、其余域重建之前调 `RestoreInstanceCounters(manifest)`，之后新建的 mod 实例接着存档时的编号，不和恢复出来的名字撞。没有 counter 的记录跳过。

**JsonStateWriter/Reader**：Writer 用“层级栈 + 闭合时挂回父节点”的方式构建 JSON，不持有指向容器内部可变节点的指针，`Finish()` 自动闭合未闭合层级；Reader 只做 const 访问并用 `scratch` 返回字符串。二进制数据用 base64 存成字符串。mod 没有实现 `SaveState` 时状态是 `"{}"`；`ReadModState` 解析失败返回 false（调用方打警告，mod 保持新建状态），文本为空视为成功。

## 读档失败的回收

某个域的 `Load` 中途失败（段截断、mod 不可用、异常）时返回 nullptr 或抛异常；UE 把整次读档判为失败，回菜单显示原因并恢复读档前的配置。失败仍必须把现场还原，因为随后 EndPlay 要安全销毁所有已恢复的域，不能留下半份对象或指到已删对象的引用：

- **自己建的对象全部释放**：各域用 `unique_ptr` 持有新建的域对象，成功才 `release`。地图另有 `MapSaveCodec::DiscardUnowned`，补删读进来但还没挂到持有者上的园区/建筑/门/道路/导航边（见 `Core/map/map.h`）。
- **写到别的域上的东西撤回**（否则留着指向已删对象的指针，读档失败收尾时会重复删或悬空）：
  - 人口：地图上的园区/建筑/房间房主、户、在场的人，改回读之前的值；
  - 社会：市民身上的岗位（`Citizen::SetJob`）；
  - 交通：车辆占/预定的车位（`ParkingSlot::parkedVehicle`/`reservedBy`）；
  - 玩家：放进房间的物品，摘下来删掉。
  做法都是在域对象的 `unique_ptr` 之后声明一个撤回用的局部对象，析构顺序保证撤回先于域对象析构。
- 产业、政治、脚本状态段不写别的域（政治的 `Bind` 在全部读完之后）。

CoreTest 的 save 套件用 `CheckDomainLoadFailureCleanup` 逐段截断读档检查这些撤回，并检查反复失败读档的内存增长。

## 不存的内容

- 门开合到一半的动画状态：读档后门全部关着。
- 行驶中车辆的速度。
- 市民走路：存即时状态（当前位置起的剩余路径、目的地、速度）和“是否已实例化”，读档后沿同一条路继续走，见 `Forever/Framework/ForeverPopulaceFrameworkComponent.md`。
- 手机和 App 的画面状态。
- 对话队列和谜题的中间状态：这两种情况下拒绝保存。
- 树的增删只以 Core 的 `Vegetation` 数据为准；UE 侧运行时对树所做的增删不写回 Core，也不进入存档。

## SaveRefs：跨域引用

`common/save.h` 的 `SaveRefs` 命名空间（头文件内联实现，没有 `.cpp`）统一各域段之间的引用编码，只用各类的公开接口：

- **Room/Component**：编码成（所属 Building 名字，在 `building->GetRooms()`/`GetComponents()` 里的下标）。地图段按存档原样恢复，读回来的下标和保存时一致；建筑名为空、下标无效或越界一律读回 `nullptr`，不崩溃。
- **Green**：按 `Map::GetGreens()` 的下标编码，读回越界返回 `nullptr`。
- **Time**：年月日时分秒毫秒逐个写成 `I32`。
- **mod 实例 ↔ 注册 id**：`LiveIds(factory)` 从 Factory 的存活实例表（`GetLiveInstances()`）建“实例 → 注册 id”的表，`LookupId` 查表。用注册 id 而不是 `mod->GetType()`，因为两者不一定相等。
- **mod 自己的状态**：`WriteModState`/`ReadModState` 读写“状态版本 + JSON 文本”，见上面的 JsonStateWriter/Reader。

## 随机流状态（`world.random`）

`BuildArchive` 在最后追加 `world.random` 段（`SAVE_SECTION_RANDOM`）：每条流写 `key`（`"mod:<id>"`/`"domain:<name>"`）、`seed`、`state[4]`（`RandomRegistry::Snapshot()`）。放在最后是因为前面各 codec 的 `Save` 不抽随机，这里记录的就是存档那一刻的状态。

这一段在结构校验中是**可选**的：没有该段时不报错，读档也不调用 `RestoreRandom`，保留 `ReloadModArgs` 时按 config 播下的种子。存在时，`SaveGame::RestoreRandom` 必须在读档所有重建阶段之后（UE 的最后一个阶段）调用，覆盖各流状态——重建过程中构造 Citizen 等会抽随机，先恢复会被这些抽取消耗掉，最后覆盖才能让随机序列停在存档那一刻。该段存在但截断或有多余字节时 `RestoreRandom` 返回失败，整次读档失败。manifest 里 mod 的 `args` 保留 `--seed N`，读档重新登记同样的 mod 种子。

## 依赖关系

- 依赖：`Dependence/common/{archive,mod,json}.h`、`common/{config,registry,random,utility,path}.h`、各域主头文件里的 `XxxSaveCodec`（Map/Populace/Society/Polit/Industry/Traffic/Script/Player）以及 `map/building.h`/`map/room.h`/`map/green.h`/`map/component.h`。
- 被谁依赖：`Source/Forever/Mod/ForeverSaveSubsystem`、`Source/Forever/Framework/ForeverFrameworkActor`、`Source/Test/Core` 的 save 套件。
- `SaveRefs` 被 populace/society/traffic/industry/player 各域的存档读写代码使用。
