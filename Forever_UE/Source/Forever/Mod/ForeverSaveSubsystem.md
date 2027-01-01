# ForeverSaveSubsystem.h / .cpp

## 职责

存档/读档的 UE 侧入口（`UGameInstanceSubsystem`）：文件读写、外层头、zlib 压缩、文件对话框、加载前校验和报错，
以及把通过校验的读档请求交给 World 关卡。Core 侧的 manifest、校验、版本表和存档系统总说明见 `Source/Core/common/save.md`。
`FForeverPendingLoad` 是一次等待 World 开局消费的读档请求（路径、解出的 `SaveArchive`/`SaveManifest`、失败时要恢复的旧配置快照）。

## 关键设计

- **文件格式**：外层头 = `SAVE_FILE_MAGIC`（`"FEVR"`）+ `SAVE_FILE_VERSION`(u32) + 未压缩长度(u64)，后面是 `FCompression`(zlib) 压缩的
  `SaveArchive`。扩展名 `.fsav`，对话框过滤器 `Forever Save (*.fsav)|*.fsav`，没写扩展名时保存对话框补 `.fsav`。读的时候先查 magic 和文件版本
  （比当前新、比最低可读旧都拒绝），再解压（未压缩长度超过 `MAX_int32` 直接拒绝）、解析分段容器。
- **保存对话框的默认文件夹**：`SaveWithDialog`让对话框一打开就在玩家设置的默认存档路径(设置界面"文件"页，
  `UForeverGameUserSettings::GetSavePath`)，没设置由系统决定；实际存到哪完全由玩家在对话框里选。和配置、存档都无关。
- **写文件**：先写到同目录的 `<路径>.tmp`，写完整了再改名覆盖目标文件；写临时文件或改名失败都会删掉临时文件、原存档不动。直接写目标文件的话，写到一半失败会毁掉原来的存档。
- **运行时读档先完全卸掉旧世界**：`RequestLoad` 只读文件并做 `ValidateArchiveStructure`（段版本/manifest，不依赖当前
  mod 配置）→ 登记 `pendingLoad` → 渐黑并切到 World 关卡（`UFadeSubsystem::OpenWorldLevel`；没那么子系统的兜底是 `OpenLevel("/Game/Levels/World.World")`）。旧世界的 `EndPlay` 正常删除全部 Core 域并卸载所有 mod DLL；这时旧配置和旧随机流
  都还原封不动。新世界 `AForeverFrameworkActor::ApplyPendingLoad`（`BeginPlay`）才 `CaptureConfigSnapshot` →
  `ApplyManifestConfig` → `MountModContent` → `ValidateManifestForCurrentConfig` + `ValidateModsRegistered` +
  `ValidateModStateVersions`。这些步骤此时只影响还没有生成的新世界。
- **切换后的失败回菜单并恢复读档前的配置**：快照放在 `FForeverPendingLoad::previousConfig`，`restoreConfigOnFailure` 在改配置前置真。
  在读档成功走完（`AForeverFrameworkActor::BeginNearDetail`）之前如果校验失败或抛异常，`EndPlay` 会 `RestoreConfig(snapshot, false)`：恢复内存里的 mod 集合/剧情脚本，
  但不重新加载旧 DLL，菜单里仍没有 mod DLL。此时旧世界已经卸载，读档失败不能再回到原游戏，只能回菜单显示原因。成功走到 `BeginNearDetail` 时清掉 `restoreConfigOnFailure`。
  进入各域恢复阶段后，任一段 `Load` 失败、缺段或解析失败也抛异常走这里；不会退回重建那一域。
  菜单和游戏内加载都走这一条先卸后装的路。
- **做成 GameInstance 子系统**：读档要跨一次 `OpenLevel`，`pendingLoad` 必须活过关卡切换；新世界 `AForeverFrameworkActor::BeginPlay` 的 `ApplyPendingLoad` 第一次调
  `FetchActiveLoad` 时 `ConsumePendingLoad()` 把它取走（之后该局的 `FetchActiveLoad` 返回同一份）。
- **保存**：从当前关卡里的 `AForeverFrameworkActor` 取 Map/Populace/Society/Polit/Industry/Traffic/Story/Player 8个域组成 `SaveWorld` 传给
  `SaveGame::BuildArchive`。`SaveToFile`先要求当前在世界里且`GetMap()`非空；保存前先等已派发的后台寻路算完（`FlushPendingPathfinding`，只等不取消，存完游戏接着玩），
  `trafficFramework->SyncDrivesToCore()`把行驶中的车(含Controller在开的)的剩余路径/目的房间/速度写成行驶快照并处理掉已入队的导航请求，再等一次寻路，
  `populaceFramework->SyncPositionsToCore()`把场景里市民Actor的位置写回Core并记下每个市民是否已实例化（正在走路的存即时状态：剩余路径、目的地、速度；已算完未落地的寻路结果先落地），
  `assetFramework->SyncWorldAssetsToCore()`把有实体的物品(室内室外都算)的位置朝向写回Core。`SyncPositionsToCore`把快照追加到调用方持有的数组，`SaveToFile`用作用域清理保证成功、提前返回或`BuildArchive`等中途抛异常时都执行`RestoreAfterSave(walking)`还原临时交给Core的行进，并`ClearDriveSnapshots()`清车辆行驶快照。
- **UE 段(JSON)**：`SAVE_SECTION_UE` v1，全部由玩家当前 Pawn/Controller 现场读出：操控的市民 `controlledCitizen`、载具 `controlledVehicle`（多节车厢另记第几节 `controlledVehicleCar`）、
  位置朝向 `pawnX/Y/Z/pawnYaw`、视角 `controlPitch/controlYaw`（开车时存世界朝向）、`weaponSlot`、`magazineAmmo`；另存全局行走实例化概率 `walkInstantiateProbability`(2026-12-27，读档恢复到之前的值，不再重置成1)和地面覆盖率 `weatherWetness`/`weatherPuddle`/`weatherSnowCover`(2026-12-29，读档恢复第一帧不 snap 覆盖；跳时间的直接到位不变)。之后写地图统计（`MapSaveCodec::GetLastReport`）和每个段的大小日志。
  压缩/写临时文件/改名的失败都在返回值或日志里给出原因；途中抛的异常用函数级 try 块变成一条错误提示。
- **不能保存的时刻**：`CheckCanSave`拒绝跳时间进行中、剧情对话进行中、谜题进行中（这些中间状态不进存档）；不在游戏关卡里（比如开始菜单）时也拒绝保存。全部返回错误文字给 UI。
- **测试用控制台命令**：`Forever.Save [路径]`、`Forever.Load [路径]`，不给路径就弹对话框。正式入口是暂停界面
  （`UI/PausePanelWidget`，Tab）的保存/加载按钮和开始菜单的`LoadGameButton`（`UI/ConfigMenuWidget`）。
- **往返一致性检查**：控制台命令 `Forever.SaveRoundTrip`——当前世界写段 → 读回成新的 Map/Populace/Society/Polit/Industry/Traffic/Story(含脚本状态)/Player → 再写段，
  逐段比较字节(跳过 manifest；比较前后临时把 `Node::count` 设回刚读完地图时的值，因为线路车站点旁路节点会改它)，结果打在日志和屏幕上（见 `Source/Core/map/map.md`"往返一致性"）。

## 依赖关系

- 依赖：`Source/Core/common/save.h`/`registry.h`/`json.h`、`map`/`populace`/`society`/`polit`/`traffic`/`industry`/`story`/`player`各域头、`Mod/ForeverDialogUtils.h`、
  `Mod/ForeverModSubsystem.h`、`Settings/ForeverGameUserSettings.h`、`Framework/ForeverFrameworkActor.h`及其各域组件头、`UI/PuzzleWidget.h`、`UI/FadeSubsystem.h`；
  UE 的 `Misc/Compression.h`、`Misc/FileHelper.h`、`HAL/FileManager.h`。
- 被谁依赖：`Framework/ForeverFrameworkActor.cpp`（消费读档请求）；`UI/PausePanelWidget`（暂停界面）、`UI/ConfigMenuWidget`（开始菜单加载按钮）。
