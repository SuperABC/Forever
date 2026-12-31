# Config (config.h / config.cpp)

## 职责

读取/维护 `Forever_UE/Resource/Config/config.json` 的静态类：`dll_paths`/`resource_paths` 两类根目录扫描、每个 concept 的 mod 参数与启用状态、`main_story` 脚本 mod、Story screen 的 `.script` 列表，并能把当前内存状态写回文件（`WriteConfig`），供游戏启动配置界面（Story/Mod/Resource 三个 screen）使用。

## 读取与路径

- 用 `Dependence/common/json.h` 解析 `config.json`，保留注释写法（`//`、`/* */`），不依赖 UE 的 Json 模块。
- `dll_paths`/`resource_paths`/`story_scripts` 里的相对路径都相对 `config.json` 自己所在目录 `configDir` 解析。`configDir` 用 `filesystem::canonical()`：打包产物里 `Resource/` 是指向开发树的目录连接，`parent_path()` 得到的路径含连接点，后续 `..` 会在归档目录树里绕而走不到真实开发树；`canonical()` 会解析到连接目标。PIE/未打包时是无副作用的空操作。
- 所有对外的路径字符串都是 UTF-8；进 `std::filesystem::path`、开文件、`LoadLibraryW` 前统一用 `Utf8ToPath`，从文件系统转回用 `PathToUtf8`。不用 ANSI 代码页的 `path(string)`/`ifstream(string)`/`LoadLibraryA`，中文目录和资源文件名因此也能被发现、打开。
- `AddDllPath`/`RemoveDllPath`/`AddResourcePath`/`RemoveResourcePath`/`AddStoryScript`/`RemoveStoryScript` 入口用 `NormalizePath` 统一路径：转绝对路径、词法去掉 `.`/`..` 和多余分隔符、正斜杠、去掉结尾斜杠、盘符大写。`NormalizePath` 用 `lexically_normal` 而不是 `canonical`，不解析目录连接；Windows 解析 `..` 也是词法的，所以前后仍指同一目录，而保持连接路径与打包后的实际配置写法一致。
- 写回 JSON 的路径统一用正斜杠（`ToForwardSlashes`）：Windows 反斜杠后跟 `\W`/`\P` 等会被自定义 JSON 解析器当成非法转义，导致整份文件解析失败。`WriteConfig` 写绝对路径，不转成相对 `configDir`；`ReadConfig` 仍解析相对写法。
- **`ReadConfig` 的失败语义**：文件打不开或 JSON 语法错误时先留空、写 Warning/Error 日志后正常返回（`GetLastReadError()` 为空）；字段类型不对等异常在 `ReadConfig` 自己里被接住，`ClearState()` 清掉整份配置（不留读到一半的半份），原因写成单行记入 `GetLastReadError()` 并写 Error 日志。调用方以“读完是空的”判定配置无效。`AddResourcePath` 扫描目录用带 `error_code` 的迭代器，无权限子目录跳过而不是抛 `filesystem_error`。
- 界面编辑不自动保存：`WriteConfig` 在 Start Game 校验通过时写回当前配置，配置面板的“保存配置”/“读取配置”操作也直接调用它。保存前会再 `NormalizeUniqueConcepts()` 和 `PruneUndiscoveredMods()`；`<concept>_mods` 数组从 `conceptMods` 原样写回（无参数写 `id`，有参数写 `id 参数串`），`map_size` 写成 `[宽,高]`，只写已设置的 `seed`，不写只存在内存的暂存参数。

## Mod DLL 发现

- `AddDllPath` 递归扫描 `dll_paths` 下的 `.dll`。先用 `ProbeModDll`（`Dependence/common/mod.h`）只读文件、不加载执行：没有导出任何 `GetMod<Concepts>` 的不是 mod，直接跳过；导入了调试版 CRT（`MSVCP140D.dll`/`VCRUNTIME140D.dll`/`ucrtbased.dll`）的 Debug DLL 也跳过——`/MDd` 的 `std::string` 布局和 Release 不兼容，跨 DLL 读 `vector<string>` 会崩。静态链接调试 CRT 的 `/MTd` 无法从导入表看出，本工程 mod 统一动态 CRT。

### Dependence版本不一致的DLL

- 对通过预筛的 DLL 才 `LoadLibraryW`。版本检查先于任何其他导出调用：`GetDependenceVersion()` 不等于 `FOREVER_DEPENDENCE_VERSION` 就 `FreeLibrary`、写 Error 日志，并把“DLL 路径 + 两个版本号”按 `dll_paths` 根记进 `incompatibleDlls`（`GetIncompatibleMods()` 返回全部原因）；这个 DLL 提供的 mod 一个都不登记，等于不存在，UI 不显示，下次 `WriteConfig` 会剪掉这些启用项。版本不同时连读 id 列表都可能因布局不一致越界，所以必须先比版本。

### 发现与登记

- 通过版本检查后，在同一次 `LoadLibrary` 里调用各 `GetMod<Concept>` 取该 DLL 提供的 `(conceptKey, modId)`，读可选的 `GetModDependences`/`GetModConsumptions` 导出符号（每个 mod id 各自的声明，按 modId 存进 `modDependences`/`modConsumptions`），然后 `FreeLibrary`。探测阶段只读这些 static vector，不释放；真正长期加载（到本局结束为止）由 `ModLoader` 负责，`Config` 不持有句柄。
- **同一个 `(concept, modId)` 由两个 DLL 提供**：不拦截，只写 Warning 列出两个 DLL 路径；两份都登记，后面注册的覆盖前面的，实际用哪份取决于注册顺序（处理办法是只保留一份构建产物）。mod id 按约定全局唯一，依赖表只按 modId 做键。
- **对已在列表里的目录再次 `AddDllPath` 是原位重扫**：先摘掉该根目录上一次的发现结果（该目录的 DLL→id、依赖/不兼容记录），不动 `conceptMods`/`stashedModArgs`；扫完仍由某个已配置 DLL 提供的 id 保留启用项和参数（包括禁用时暂存的参数），不再提供的 id 才连同启用项和暂存参数一起删。不要先用 `RemoveDllPath`，那样会把仍存在 id 的启用状态和参数也清掉。
- `RemoveDllPath` 移除一个根：它贡献的 `(concept, modId)` 从对应 `<concept>_mods` 里一并删掉，依赖/消费声明和不兼容记录也清掉，不留“启用着一个已不存在的 DLL 提供的 id”的孤儿状态。`GetMods()` 返回各根目录下 DLL 的绝对路径，按路径去重，顺序来自内部无序表。
- `GetModDependences(modId)`/`GetModConsumptions(modId)` 查上面缓存的 per-mod 声明：前者是存在依赖（缺了不能运行，开局/读档校验），后者是消费依赖（缺了只是该 mod 不生成，仅配置界面标黄，不参与校验），区别见 `Dependence/common/mod.md`“依赖的两种”。

## concept 列表、启用状态与参数

- `<concept>_mods` 数组既是 mod 参数来源，也是“谁启用谁没启用”的唯一真相来源。`ReadConfig` 扫描所有以 `_mods` 结尾的顶层 key（不硬编码 concept 名），每个元素是 `"id"` 或 `"id 参数..."`（如 `"pengzhan --density 1.0"`），按第一个空格切成 `(id, 参数字符串)` 存进 `conceptMods[jsonKey]`；参数原样返回，不校验/解析格式，格式由消费方（mod 的 creator）决定。
- `IsModEnabled` 对未列出的 id（含整个 jsonKey 不存在）返回 false；`SetModEnabled(true)` 把 id 加进数组（没有参数给空串），`SetModEnabled(false)` 从数组删掉。`GetModEnables()` 按 DLL 展开 `(concept, id, enabled)` 给启动配置界面，返回前会先收口单选 concept。`GetConceptMods` 只做切分，不解析参数。
- `Roadnets`/`Names` 两个 concept 是单选（名单只在 `config.cpp` 的 `UniqueConcepts()` 里列一次）。`SetModEnabled(true)` 启用其中一个会把同 concept 其它已发现 id 从数组移除；`NormalizeUniqueConcepts()` 在 `ReadConfig` 读完、`WriteConfig` 写之前、`GetModEnables()` 返回前收口一次：数组里有多项时保留第一个“已发现”的条目（UI 看得见的），一个都没发现才留第一个，避免藏起来的陈旧 id 挤掉真正选中的。对已是单选启用项的 id 传 `enabled=false` 无效。
- `GetUniqueConceptMod(conceptKey)` 返回数组第一项（一个都没启用返回空串），配置里有多项时写警告；`Map::InitRoadnet()` / `Populace::InitNames()` 用它决定用哪个 mod，没有配置、或启用的 id 没有已加载 DLL 提供时直接抛 `DataException`（没有“回退第一个已注册”的兜底）。
- `GetModArgs`/`SetModArgs(conceptKey, modId[, args])` 读写某个 mod 的整串参数。已启用项读写 `conceptMods`；未启用的读写仅内存的 `stashedModArgs`（key = `jsonKey + '\n' + id`）：`SetModEnabled(false)` 和单选被挤掉时把原参数暂存，`SetModEnabled(true)` 时带回，所以“禁用再启用”不丢参数。暂存表不写盘，`ReadConfig` 开头清空。
- `SetModEnabled(false)` 取消启用的 Script mod 正是 `main_story` 时同时清空 `main_story`。
- `IsModIdEnabled(id)` 不看 concept，只查当前已发现且启用的 `(concept, modId)` 中是否有该 id，给依赖校验用。`AddDllPath` 探测阶段还缓存每个 DLL 的 `(concept, id)` 列表，供 `GetModIdsForDll` 和 `GetModEnables` 使用。

## 资源目录、脚本与布局

- `AddResourcePath` 用和 DLL 扫描同一套 `recursive_directory_iterator`，不探测/加载任何东西。一次递归扫描同时收集：
  - `.script` → `resourcePaths`（之后 `GetScriptPath(name)` 按不含路径/扩展名的 bare 文件名在各根目录中查，先配置的根优先）；
  - `.layout` → `layoutPaths`（`GetLayouts()` 返回路径列表；一个资源文件夹因此同时覆盖 `.layout` 和 `.script`，不必分别添加）；
  - `.uplugin` → `pluginPaths`（编辑器/PIE 挂载用）；`.pak` → `pakPaths`（打包挂载用）；
  - 每个根目录的“文件名（含扩展名）→ 绝对路径”索引 `resourceFilesByRoot`。
- 根目录的先后顺序记在 `resourceRootOrder`（= `config.json` 里 `resource_paths` 的顺序，之后新加的追加到末尾；`resourcePaths` 是无序表，不能用它的遍历顺序）。重扫已有根不改变它的位置。`GetScriptPath`、`GetResourceFilePath`、`GetLayouts`、`GetResourceRootPaths`、`ListResourceFiles` 和 `WriteConfig` 都按这个顺序。
- **同名资源**：几个根目录有同名 `.script` 时先配置的根优先，扫描时写 Warning 说明实际用哪个；同名 `.layout` 以模板名（文件 basename）为键，`GetLayouts()` 只返回先遇到的那一个并写 Warning 忽略后面的，`BuildingLayoutLibrary` 因此只会收到每个模板名的一份路径。
- `GetResourceFilePath(fileName)` 按带扩展名的文件名查上面建好的索引，不现场扫盘；游戏进行中新增的文件要等 `RescanFiles()`（开始新游戏、读档校验）才查得到。`ListResourceFiles(folder, extensions)` 则每次现场扫每个根的 `<root>/<folder>`（不递归；空 folder = 根目录本身），扩展名匹配不分大小写、带不带 `.` 都行，空表 = 不限；返回的 UTF-8 文件名排序去重，并把扫到的文件登记进索引，所以游戏中途新放进去的文件马上能按名字查（同根目录已有同名不覆盖）。二者都服务 `implement.md` 里的 `resource path`/`resource files` 请求。
- `RescanFiles()` 只按 `resourceRootOrder` 重扫资源根（`.layout` 与 `.script` 同一次扫描）；它不重新扫描 `dll_paths`。开始新游戏/读档的资源校验前会调它。
- `HasResourcePaths()` 判断当前是否登记了任何资源根，供 `ForeverModSubsystem::Initialize` 决定要不要回退扫描默认的 `Resource/Story/`。`GetResourceRootPaths()` 返回当前根的顺序。`RemoveResourcePath` 清掉该根的脚本、布局、插件、pak、文件索引并从顺序表移除。
- `GetPlugins()`/`GetPakFiles()` 返回扫描收集的 `.uplugin`/`.pak` 路径（UE 层 `ForeverModSubsystem` 负责真正挂载）。
- `main_story` 与 `story_scripts` 是两件事：`GetMainStoryScriptModName()` 读 `main_story`（缺失返回空串，`Story::Init()` 据此决定主线 Script 挂哪个 ScriptMod，不兜底默认值）；`GetMainStoryScriptPaths()` 返回 Story screen 的 `story_scripts` 列表（按顺序，列表里的脚本全部合并进同一个主线 Script；为空就是没有主线里程碑，不兜底到固定文件名）。`AddStoryScript(path)` 只接受 `.script` 文件并规范化、去重；`RemoveStoryScript(path)` 删列表项；`GetStoryScripts()` 返回路径列表。

## 存档与启动界面接口

- `ConceptKeyToJsonKey(conceptKey)` 转成 `<concept>_mods` key（存/读档按 jsonKey 记 mod）；`GetConceptJsonKeys()` 返回当前所有 `_mods` key；`SetConceptMods`/`SetStoryScripts`/`SetMainStoryScriptModName` 只改内存，供读档时套用存档配置（校验失败由 `SaveGame::RestoreConfig` 恢复），不回写文件。
- `FindMissingScripts(names)`：按 bare 名先在 `GetScriptPath` 找；找不到时还接受 `story_scripts` 里直接配置、磁盘上存在的脚本（这些脚本可以不在任何 `resource_paths` 下）。`FindMissingLayouts(names)` 对 `GetLayouts()` 去重后的模板名集合查找。调用方 `SaveGame::ValidateArchive` 先 `RescanFiles()` 再查。
- `GetIncompatibleMods()` 返回扫描时因 Dependence 版本不一致被跳过的 DLL 原因；`GetModDependences`/`GetModConsumptions`/`IsModIdEnabled`/`IsModDiscovered` 给启动配置界面的依赖与可见性校验用。`GetModEnables` 的每一行是 `ModEntry{dllPath, conceptKey, modId, enabled}`；`SetModEnabled` 只接受概念 key，`RemoveDllPath` 后在 `WriteConfig` 前剪掉看不见的 id（`PruneUndiscoveredMods`：从各 `<concept>_mods` 删除当前 `dll_paths` 下没有 DLL 提供的 id；`main_story` 若不再是已启用的 Script mod 则清空）。

## 种子与地图大小

- 顶层 `"seed"`：数字或字符串，范围 0 到 2^64-1。字符串用 `strtoull` 解析、拒绝任何含 `-` 的文本和溢出；数字必须 ≥0 且 <2^64，转换成 `unsigned long long`（不检查小数部分）。非法值写 Warning 并当作没配置。Core 各域（`core.map`/`core.populace`/`core.society`/`core.traffic`/`core.weather`/`core.story` 等）随机流的种子按 `hash(seed, 域名)` 派生；不写 = 随机播种。`<concept>_mods` 条目里的 `--seed N` 是单个 mod 自己的随机流种子；实际用到的种子在开局打到日志，想复现就填回去。
- 顶层 `"map_size"`：一个数 = 正方形，`[宽,高]` = 长方形，单位是地图元素（1 元素 = 10m）。`GetMapSize` 只解析正整数格式，格式不对/非正数写 Warning 并当作没配置；2 的整数次幂等业务约束由调用方（`AForeverFrameworkActor`）校验，不合格用默认 1024。`SetMapSize` 更新内存中的 `map_size`；`WriteConfig` 把它写成 `[宽,高]`。读档时地图大小来自存档，不受该配置影响。

## 依赖关系

- 依赖：`Dependence/common/json.h`、`Dependence/common/mod.h`（`ProbeModDll`、`GetModConceptDescriptors`、依赖导出符号名）、`common/loader.h`（探测符号表）、`<windows.h>` 的 `LoadLibraryW`/`GetProcAddress`/`FreeLibrary`（只在 `.cpp` 中）、`common/path.h`（`Utf8ToPath`/`PathToUtf8`）、`common/implement.h`（注册 `resource path`/`resource files` 请求）。
- 被谁依赖：`Source/Forever/Mod/ForeverModSubsystem.cpp`、启动配置界面的 Story/Mod/Resource 三个 screen（读 `GetModEnables()`/`GetModDependences()` 等，写 `SetModEnabled()`/`AddStoryScript()` 等，最终调 `WriteConfig()`）、`Source/Core/common/save.cpp` 和 `registry.cpp`。
