# ForeverSaveSubsystem.h / .cpp

## 职责

存档/读档的 UE 侧入口（`UGameInstanceSubsystem`）：文件读写、外层头、zlib 压缩、文件对话框、加载前校验和报错，
以及把通过校验的读档请求交给 World 关卡。Core 侧的 manifest、校验、版本表和存档系统总说明见 `Source/Core/common/save.md`。

## 关键设计

- **文件格式**：外层头 = `"FEVR"` + `SAVE_FILE_VERSION`(u32) + 未压缩长度(u64)，后面是 `FCompression`(zlib) 压缩的
  `SaveArchive`。扩展名 `.fsav`，对话框过滤器 `Forever Save (*.fsav)|*.fsav`。读的时候先查 magic 和文件版本
  （比当前新、比最低可读旧都拒绝），再解压、解析分段容器。
- **保存对话框的默认文件夹**：`SaveWithDialog`让对话框一打开就在玩家设置的默认存档路径(设置界面"文件"页，
  `UForeverGameUserSettings::GetSavePath`)，没设置由系统决定；实际存到哪完全由玩家在对话框里选。和配置、存档都无关。
- **写文件**：先写到同目录的 `<路径>.tmp`，写完整了再改名覆盖目标文件；写临时文件或改名失败都会删掉临时文件、原存档不动。直接写目标文件的话，写到一半失败会毁掉原来的存档。
- **运行时读档先完全卸掉旧世界**：`RequestLoad` 只读文件并做 `ValidateArchiveStructure`（段版本/manifest，不依赖当前
  mod 配置）→ 登记 `pendingLoad` → 切关。旧世界的 `EndPlay` 正常删除全部 Core 域并卸载所有 mod DLL；这时旧配置和旧随机流
  都还原封不动。新世界 `AForeverFrameworkActor::ApplyPendingLoad`（`BeginPlay`）才 `CaptureConfigSnapshot` →
  `ApplyManifestConfig` → `MountModContent` → `ValidateManifestForCurrentConfig` + `ValidateModsRegistered` +
  `ValidateModStateVersions`。这些步骤此时只影响还没有生成的新世界。
- **切换后的失败回菜单并恢复读档前的配置**：快照放在 `FForeverPendingLoad`。在 `BeginNearDetail`（整段读档成功）之前如果
  校验失败或抛异常，`AForeverFrameworkActor::EndPlay` 会 `RestoreConfig(snapshot, false)`：恢复内存里的 mod 集合/剧情脚本，
  但不重新加载旧 DLL，菜单里仍没有 mod DLL。此时旧世界已经卸载，读档失败不能再回到原游戏，只能回菜单显示原因。
  菜单和游戏内加载都走这一条先卸后装的路。
- **做成 GameInstance 子系统**：读档要跨一次 `OpenLevel`，`pendingLoad` 必须活过关卡切换；
  `AForeverFrameworkActor::FetchActiveLoad` 开局时 `ConsumePendingLoad()` 取走（GameMode 找出生点时就会触发，比
  `BeginPlay` 早，见 `ForeverFrameworkActor.md`）。
- **保存**：从当前关卡里的 `AForeverFrameworkActor` 取 Map/Populace/Society/Polit/Traffic/Story 组成 `SaveWorld` 传给
  `SaveGame::BuildArchive`，再写 UE 段(JSON：玩家操控的市民 `controlledCitizen`、车辆 `controlledVehicle`(多节车厢另记第几节 `controlledVehicleCar`)、位置朝向
  `pawnX/Y/Z/pawnYaw`、视角 `controlPitch/controlYaw`、`weaponSlot`、`magazineAmmo`)；
  保存前先等已派发的后台寻路算完(`UForeverPopulaceFrameworkComponent::FlushPendingPathfinding`，只等不取消，存完游戏接着玩)，再把场景里市民Actor的位置写回Core(`SyncPositionsToCore`，正在走路的市民存即时状态——剩余路径、目的地、速度，并记下每个市民是否已实例化，读档后按存档先把已实例化的市民全部生成出来；Actor在走的临时交给Core行进模拟，存完用`RestoreAfterSave`还原)；
  剧情对话进行中、谜题进行中拒绝保存(这些中间状态不进存档)；不在游戏关卡里（比如开始菜单）时拒绝保存。保存时把地图统计
  （`MapSaveCodec::GetLastReport`）和每个段的大小打进日志。
- **测试用控制台命令**：`Forever.Save [路径]`、`Forever.Load [路径]`，不给路径就弹对话框。正式入口是暂停界面
  （`UI/PausePanelWidget`，Tab）的保存/加载按钮和开始菜单的`LoadGameButton`（`UI/ConfigMenuWidget`）。
- **往返一致性检查**：控制台命令 `Forever.SaveRoundTrip`——当前世界写段 → 读回成新的 Map/Populace/Society/Traffic/Story(含脚本状态)/Player → 再写段，
  逐段比较字节(跳过 manifest)，结果打在日志和屏幕上（见 `Source/Core/map/map.md`"往返一致性"）。

## 依赖关系

- 依赖：`Source/Core/common/save.h`、`Mod/ForeverDialogUtils.h`、`Mod/ForeverModSubsystem.h`；UE 的
  `Misc/Compression.h`、`Misc/FileHelper.h`。
- 被谁依赖：`Framework/ForeverFrameworkActor.cpp`（消费读档请求）；`UI/PausePanelWidget`（暂停界面）、`UI/ConfigMenuWidget`（开始菜单加载按钮）。
