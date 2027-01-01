# ForeverFrameworkActor

## 职责

`AForeverFrameworkActor`是场景里唯一的Framework入口Actor：持有Core的8个顶层域对象(`Map`/`Populace`/`Society`/`Polit`/`Industry`/`Traffic`/`Story`/`Player`)，
按域划分25个`UForeverFrameworkComponent`子类(完整对照表见`ForeverFrameworkComponent.md`)，负责**分阶段生成世界**、**每帧Tick编排**和**Change分发**。
`Map`不属于任何单一域组件，是Terrain/Zone/Building/Roadnet等共同读写的公共数据，所以放在Actor层面持有。没有"Global"域组件——串联各域的编排逻辑就落在这个Actor自己身上。

## 关键设计

- 构造函数里手动创建`USceneComponent`当根组件，**必须设成Static**：否则挂在下面的每个子组件(哪怕自己设成Static)都会被引擎视为Movable，成千上万的墙体/碰撞盒堆进动态八叉树和
  动态broadphase，建筑LOD整层增删越来越卡(见`ForeverBuildingFrameworkComponent.md`"性能")。25个域组件都用`CreateDefaultSubobject`创建，是固定组成部分。
- **8个域指针全部是原生指针，不是`std::unique_ptr`**：头文件里只有前置声明，UHT给UCLASS生成的VTableHelper构造函数(在`.gen.cpp`，看不到完整类型)会在异常展开路径引用`~unique_ptr`而编译失败。
  所以用原生指针+显式析构函数(定义在`.cpp`里)和`EndPlay`里手动`delete`。它们不跨DLL(`Core.lib`静态链接进本模块)，普通`delete`安全；彼此不持有对方的裸指针。
- **`BeginPlay`**：`CoreGuard::BeginSession(this)`清掉上一局的失败标记并登记自己；丢掉命令行自动开局标记(已经进了一局)；先调`AForeverPlayerController::InitializeOnce`(打包版里本Actor的BeginPlay先于
Controller的，game_start里的小游戏/对话要用Widget)；`ApplyPendingLoad`应用读档请求的mod配置并做校验(见`ForeverSaveSubsystem.md`)；再调一次`UForeverModSubsystem::MountModContent`(覆盖编辑器直接PIE打开World时没人调挂载的入口，失败则中止)；`BuildGenerationStages`登记生成阶段。函数体用`CORE_GUARD`包住。
- **`EndPlay`释放Core之前先断开事件来源**：拆场景时各Actor的EndPlay/销毁顺序不定，本Actor先释放Core、之后玩家控制器才放开操控的市民时，`ACitizenElement::UnPossessed`恢复感应盒碰撞会立刻触发
  房间/园区/建筑的重叠事件，用到已释放的Room和脚本(崩在`Script::MatchEvent`)。所以`delete`之前先`storyFramework->Init(nullptr)`(之后的广播直接跳过)，再把玩家操控的Pawn`SetActorEnableCollision(false)`
  (之后不再产生重叠事件；这一下同步触发的离开事件里Core还在，剧情已断开)。
- **`EndPlay`必须同步`delete`各域**，不能只靠析构函数：析构时机取决于UObject垃圾回收，可能晚于下一局开始；各域持有的mod实例登记在进程级的`Registry`里，不及时释放会和下一局的实例混在一起
  (存档按live实例收集mod状态)。删除顺序`player`→`traffic`→`industry`→`polit`→`society`→`story`→`populace`→`map`：`polit`先于`society`(Polit持有被Society绑定的政策值)，其余互不影响。
  **删除之后是卸载mod dll**：`Script::ClearCache()`再`Registry::Get().UnloadMods()`。mod dll只在一局期间留在进程里，回到菜单时进程里没有任何mod dll(`AGENTS.md`第13节)；
  还有mod实例活着的dll不会被卸载，`Forever.log`里会有`LogForeverCore`的警告。
- **`EndPlay`开头先等异步工作、收掉持有mod实例的UE对象**：`UForeverPopulaceFrameworkComponent::WaitForPendingPathfinding()`(后台线程还持有`map`/`populace`裸指针；不能用"派发GameThread任务再等"，
  会在GameThread上死锁)、`terrainFramework->WaitForPendingBuild()`(地形显示网格的后台计算同样在读`map`；地形组件自己的`EndPlay`要到`Super::EndPlay`才执行，那时`map`已经删了)、
  `UPuzzleWidget::AbortPuzzle()`、`UPhoneWidget::Shutdown()`(小游戏/手机里打开过的App持有mod实例，Widget本身晚于这里销毁)。`EndPlay`用`CoreGuard::RunAlways`包住：这一局已经失败也要收尾。
- 读档还没成功走完就结束了(校验失败或恢复世界时抛异常)：`EndPlay`按`activeLoad->restoreConfigOnFailure`把内存里的mod配置/剧情脚本恢复成读档前的快照(`SaveGame::RestoreConfig(previousConfig, false)`)，不重新加载旧DLL。
- **析构函数兜底**：`~AForeverFrameworkActor()`同样先`WaitForPendingPathfinding()`，再删`skip*`和8个域(顺序同上)；不碰`terrainFramework`(那时组件可能已被回收)。
- **每个`Ensure*Generated()`幂等，只保证自己那个域，不调别的域/步骤**，依赖顺序由`BuildGenerationStages`显式列出：人口要用`map`；社会要用`map`/`populace`；政治要用`map`/`populace`/`society`；
  玩家要用`populace->GetCurrentYear()`(开局时间=那一年1月1日7点(`Player::kStartHour`)，见`populace.md`"生日换算")；产业/交通按地图生成；剧情独立。
- **载具的Core对象在"构建交通"阶段建，载具Actor在"构建载具"(读档是"恢复载具与玩家")阶段建**：`EnsureTrafficGenerated`只建Core对象(`GenerateVehicles`要用到`traffic`)；载具Actor生成时烘焙的选项快照
  是空的——`game_start`晚于这个阶段，里面的`add_option`通过`ApplySelfOption`/`RefreshInteractOptions`刷新已生成的载具Actor。读档时`game_start`不广播，操控的载具由`RestoreControlledPawn`恢复。

## 分阶段生成 + 开局进度(`BuildGenerationStages`/`RunGenerationStep`/`GetLoadProgress`)

整段同步生成会卡住主线程几十秒，开局黑屏上的进度条没机会重绘，所以`BeginPlay`只登记一串阶段(`generationStages`)，`Tick`每帧执行一个。

生成阶段(`BuildGenerationStages`里`add`，**新游戏26个，读档27个**，读档多一个"恢复存档")：

1. **加载模组**：`Registry::RefreshMods()`(按当前config加载还没加载的dll并重灌参数表；上一局EndPlay已卸载dll，所以正常每局都是全部重新加载) → `Script::ClearCache()`(清掉.script解析缓存) → 新开局`SaveGame::ResetInstanceCounters()`(mod命名计数器清零；读档由存档恢复) → `ValidateMainStoryDependencies()`。
2. **预热截屏**：`UForeverWeaponComponent::WarmUpScreenshot()`(相机拍照第一次GPU回读约0.5s卡顿，趁加载界面先截一张丢掉)。
3. **构建地形 → 构建路网 → 构建园区 → 构建建筑 → 栽种植被 → 布置路灯**：`BuildMap*`各调对应的`Map::Init*`(建筑这一步还调`Map::InitGreens`)。读档时`BuildMapTerrain`已从存档恢复整张地图，其余`BuildMap*`跳过。
4. **构建交通**：`EnsureTrafficGenerated()`，再`ClearPlantsUnderRoads()`(只新开局：用`UModAssetSubsystem`按模型包围盒顶量每种植物高度，cm÷1000换地图单位，加载失败给0，交给`Map::ClearPlantsUnderRoads`清掉路/轨道下面会穿出来的植物)。
5. **生成地形模型 → 生成道路模型 → 生成园区模型 → 生成建筑模型 → 生成门 → 生成绿化模型 → 生成植被模型 → 生成路灯模型**：`Generate*Mesh`。Core数据全部算完才统一生成网格；
   **构建交通排在地形网格之前**，因为instantiate线路(火车)铺轨要请求地形抬升/挖隧道洞；植被/路灯网格的Z取地形高度所以要在地形之后。
6. **构建人口**：`EnsurePopulaceGenerated()`(新开局`Map::ComputeAccommodationTarget`→`Populace::Init`→`Map::Checkin`；再`populaceFramework->GenerateCitizens`登记流式列表)。
7. **构建社会与产业**：`EnsureSocietyGenerated()` → `EnsurePolitGenerated()` → `EnsurePlayerGenerated()` → `EnsureIndustryGenerated()` → `EnsureAssetsGenerated()`。
   `EnsureAssetsGenerated`最后建不动产资产(每次按归属重建)、给政府，读档时`ResolveVehicleAssets`按存档恢复载具所有者；新游戏的私家车/货车由`game_start`里的`grant_vehicle`分配。
8. **(仅读档)恢复存档**：`EnsureStoryGenerated()`按存档恢复全部脚本状态；下一阶段的`RestoreControlledPawn`要看`bScriptsRestored`。
9. **构建载具**(读档显示为**恢复载具与玩家**)：`trafficFramework`的`GenerateVehicles`/`BuildRouteDebugMesh`/`BuildTracks`/`BuildPiers`/`BuildStationSigns`；读档且`bScriptsRestored`时`RestoreControlledPawn`；
   `assetFramework->RegisterGroundAssets()`(只登记地上的物品，实体由物品组件Tick按玩家距离生成)。
10. **预热建筑**(`WarmUpDecorations`，全城建筑的自定义模型) → **预热物品**(`WarmUpAssets`，所有已启用物品mod、世界里现有物品、房间家具和固定物品的网格，各临时生成销毁一次) →
    **预热车辆**(`WarmVehicleClasses`，停车位车辆蓝图临时生成销毁一次) → **预热交通**(`GetJunctionTraffic`；读档在这里`SaveGame::RestoreRandom`，并记录本局实际用到的随机种子和未包作用域的`GetRandom`次数) →
**预热市民**(`UForeverAvatarSubsystem::WarmUpCitizenBodies`：加载默认男女身体和所有市民实际用到的avatar骨骼网格、编辑器里等编译完) →
**预热地图**(`UMapWidget::WarmUp`) → **预热天气**(`UForeverWeatherFrameworkComponent::WarmUp`：提前`EnsureWeatherGenerated`加载雨雪材质/贴图/音效、建水位图并拍一次遮挡图，临时显示贴花和粒子两帧做首次渲染/PSO预热；第一次真正进入雨雪时不再临时加载/编译)。

**生成阶段之后的收尾格(`ESceneLoadStep`/`sceneStep`)**：生成阶段全部走完置`bWorldGenerated`(`IsWorldGenerated()`)，把还是过渡用`ADefaultPawn`的玩家挪到地形上方的地图中心，
并`RequestFreezeUntilLodSettled`冻结世界，之后`RunGenerationStep`按`sceneStep`走：

1. **加载场景外壳**(`Shell`)：等`UForeverBuildingFrameworkComponent::IsShellSettled()`(全城建筑外壳建完、冻结已解开)，同时等地形碰撞后台烘焙完(`UForeverTerrainFrameworkComponent::IsCollisionReady()`)。
   不需要广播`game_start`时直接进入下一步；否则转`Story`。
2. **加载并执行主线剧情**(`Story`，只在`bGameStartPending`时有：新游戏，或读档恢复脚本失败)：`EnsureStoryGenerated()`(新游戏在这里新建Story、`Init`；读档失败时已建好，直接返回) + `StartOpeningStory()`(`BroadcastGameStart`)。
3. **加载近处细节**(`Detail`，`BeginNearDetail`)：置`bInitialGenerationDone`，近处LOD从这时起按玩家位置建；读档在这里重新冻结到近处细节建完。读档成功到这里后清掉`restoreConfigOnFailure`。

- 读档的"恢复存档"留在生成阶段里，因为下一格"恢复载具与玩家"要用`bScriptsRestored`。新游戏里"构建载具"和预热几格执行时Story还不存在。
- 每个生成阶段占两帧：第一帧只让`GetLoadProgress`的"当前阶段名"被控件读到并画出来，第二帧才执行(阶段会同步卡住主线程)；`LoadMap`结束后先空等`generationStartDelayFrames`(2)帧让黑屏渲染。
  每个阶段执行时登记一个`ErrorScope(kErrorScopeStep, 阶段名)`，自己不接异常：异常由`Tick`外面那层`CORE_GUARD`接住，这一局结束、回菜单并显示原因，见`CoreGuard.md`。
- `GetLoadProgress(done, total, label)`：`total = 阶段数 + 2`("加载场景外壳"、"加载近处细节"，后者要等`buildingFramework`为空或`IsLodSettled()`)；要广播`game_start`时再+1("加载并执行主线剧情")。
加了“预热市民”后，新游戏是26+3=29格，读档是27+2=29格。`BeginPlay`之前total=0。进度满格才渐隐(`UI/FadeWidget`)。
- 生成完成前其它组件不干活：建筑(`IsWorldGenerated`之前不建外壳；近处LOD等`IsInitialGenerationDone`)；市民/物品/门/地形LOD/水面/路口信号等仍等`IsInitialGenerationDone`(game_start之后)。
- 地图大小：config.json顶层`map_size`(数字或`[宽,高]`)优先，不写或不是2的整数次幂时用默认`kDefaultMapWidth/Height`=1024；`GetDefaultSpawnLocation()`也按它算地图中心(给GameMode用，此时地形还没生成)。
  地图长宽必须是2的整数次幂(LOD网格最粗一级跨度要正好等于边长)。`GetNewMapSize`给资源界面的下拉框用。

### `ValidateMainStoryDependencies()`

遍历`Config::GetStoryScripts()`(Story screen里玩家添加的脚本列表，即`config.json`的`story_scripts`；为空就是没有主线脚本，不校验)，对每个脚本的`Script::GetModDependences`里每个mod id调
`Registry::CheckModRegistered`，缺失就`THROW_EXCEPTION(DataException)`。这是兜底二次校验，更早的校验在`ForeverConfigBridgeSubsystem::ValidateAndStartGame`。

## 读档

`FetchActiveLoad()`第一次调用时从`UForeverSaveSubsystem::ConsumePendingLoad()`取走读档请求，之后一直返回同一份(没有读档返回`nullptr`)；`BeginPlay`的`ApplyPendingLoad`就是第一次调用。
各域在自己的生成步骤里按存档恢复。任一段读失败、解析失败或 `Load` 返回空都抛 `DataException`，由 `CoreGuard` 结束这次读档、回菜单显示原因并恢复读档前的配置；不再退回去重新生成该域，所以不会得到一半来自存档、一半新生成的世界。已经恢复出来的域随 EndPlay 一起销毁，本次读档不能继续也不能回到原局。

- 地图：`MapSaveCodec::Load`，成功后`SaveGame::RestoreInstanceCounters`恢复各mod类命名计数器(必须在其余域恢复之前，重建的mod实例才不和恢复出来的名字撞)。
- 人口(`bPopulaceRestored`)、社会段(按市民下标引用人口，必须人口先恢复)、政治(党派/党员/党首/会议室/政策值)、玩家、产业、交通都只按存档恢复，拿不到对象就中断整次读档，不再新建该域；`pendingJobExperienceOrganizations`在社会步骤后清空。
- 剧情：`Story::Init`后`ScriptSaveCodec::Load`恢复全部Script状态；成功时不广播`game_start`(`bScriptsRestored`，game_start做过的事在存档里已是结果)，并`Script::SetStartQueueEnabled(true)`；恢复失败直接中止读档，不再补广播`game_start`。
- 玩家操控：在"恢复载具与玩家"阶段由`RestoreControlledPawn`按存档UE段恢复(先占有市民再上车；位置朝向/视角/肩膀武器/弹匣余量；线路公交位置以Core的Route为准不覆盖)；缺UE段或JSON解析失败也按整次读档失败处理。
- 随机流：最后一个生成阶段读取存档里的`world.random`并覆盖随机流状态；该段存在但截断或有多余字节时整次读档失败。

## Tick

生成完成(`bInitialGenerationDone`)之前，`Tick`只调用`RunGenerationStep`并不推进时钟/调度。跳时间中(`bTimeSkipping`)整体让位给`RunTimeSkipBudget`(见下面"跳时间")。正常帧：

`player->Tick(DeltaTime)`推进全局时钟 → `storyFramework->UpdateSystemTime()` → `UpdatePlayerName` / `UpdatePlayerLocation` → 左上角固定key=9000显示游戏时间 → `UpdateSky`(纬度是全局设置，每帧读) →
天气(先`ConsumeChanged`广播`weather_change`，再把天气和风力`Player::GetWind()`一起交给`UpdateWeather`；**必须在`UpdateWind`之前**，风的倍数由它写入。雨雪落不落得进屋不在这里判断，见`ForeverWeatherFrameworkComponent.md`) →
`UpdateWind` → `UpdateTreeShadows` → `UpdateLamps`(白天但天很暗时和夜里一样开灯) → `UpdateRoomLights` → 调度 → `StepWorld` → `StartPendingScripts`(补发本帧新建脚本的`game_start`) →
`FireExpiredTimers` → `DeliverSms(GetPlayerCitizen())` → `assetFramework->FlushPendingDestroy()`(销毁`destroy_asset`登记的资产)。整个`Tick`用`CORE_GUARD`包住。

- `crossedDay = (bIsFirstTick && !FetchActiveLoad()) || player->CrossDay()`。新开局第一帧强制当作跨天(否则第一天的Job/Organization调度表生成不出来，工业也不做第一天的配货)；读档的局不强制
  (计时器、库存、账目都在存档里，再跨一次天会把日结多跑一遍)。`bIsFirstTick`用完即清。
- `StepWorld(crossedDay)`把各域推进一步交给Core的`WorldStep::Step`(和自动化测试共用同一份，顺序见`Core/common/step.md`)：现场构造`WorldDomains`/`WorldStepHooks`，跑完若`economyRan`则打一行
  "人口（日汇总）"日志并检查`Society::GetLedger().Total()==0`。
- `MakeStepHooks`里`controlledCitizen=GetControlledCitizen()`、`protectedCitizen=GetPlayerCitizen()`；`onCitizenChanges`/`onOrganizationChanges`用per-entity的`ScriptContext`把每个`Change*`交给`ApplyChange`
  (`Change*`所有权在产出它的mod实例上，这里只读)；`onDeparted`/`onImmigrated`各写一行日志后`HandleCitizenDeath`/`AddCitizen`；`onDemography`对自然死亡`HandleCitizenDeath`、出生`AddCitizen`、搬家`TeleportCitizen(新家)`，
  每件事一行"人口：…"日志；`onTrafficTicked`把`ConsumeStopEvents`转成`EnterStopEvent`/`LeaveStopEvent`广播给公交自己的script，并消费`ConsumeRailDispatches`(没人开的有轨载具挡线路满2游戏小时被Core送回车位，给玩家操控的市民发"铁路调度"短信)；
  `onPoliticsTicked`把`ConsumeMeetingNotices`广播成`meeting_start/end`，再消费`ConsumeLeaderNotices`广播`PartyLeaderEvent`。没有任何界面显示这些人口日志，也不发脚本事件。
  `hooks.profile`只在跳时间时非空(分段计时)。
- `TickPopulaceDomain`/`TickSocietyDomain`只是`WorldStep::TickPopulace`/`TickSociety`的转发，供跳时间反复排空到期项用。`MakeWorldDomains`填`map/populace/society/industry/traffic/story/player/polit`。
- `GetControlledCitizen()`：Pawn是`ACitizenElement`时返回其市民；开车/坐公交时取载具的`GetPreviousPawn()`(上车到下车期间一直算被操控)；没有Pawn返回`nullptr`。
  `GetPlayerCitizen()`在它之外，另外包括死亡后等复活期间由`deathFramework->GetDeadCitizen()`记着的死者。
- 新的每帧逻辑加进这个`Tick`(在相应的Core步骤之后)，不要另开入口。

## 统一的Change消费入口：`ApplyChange`

> 统一执行器已经搬到 Core 的 `ScriptRuntime`（`Core/story/runtime.md`）：`AForeverFrameworkActor::ApplyChange` 只转发，condition/`for_range`/`global_message`/纯Core状态/七域转发/计时器在Core处理；只有需要UE效果的Change由 `ScriptHost` 回调 `ApplyScriptEffectChange` 再走下面的UE effect分支。

**一条脚本指令是一个可以整体跳过的操作**：`ApplyChange`用`GuardData`包住`ApplyChangeUnguarded`并带`ErrorScope(kErrorScopeScript, changeType)`——指令里的数据错误(表达式写错、名字找不到)只跳过这一条并打警告，
后面的指令照常执行；mod错误和内部错误不在这里接，往外抛给`CoreGuard`结束这一局。`for_range`的子指令、分支选项的指令也走`ApplyChange`，各自独立跳过。

`ApplyChangeUnguarded`先判`change->GetCondition()`(非空且求值为假就不执行)，再处理`add_option`/`remove_option`的`$$self.name`快捷路径(`ApplySelfOption`：直接改脚本所有者的选项并刷新对应Actor，
所有者可以是市民/载具/门/电梯轿厢和门口/资产)，然后`switch (change->GetKind())`：

- 需要UE层能力的类型在这里直接处理或转发给组件：`NPCNavigate`(按姓名/房间地址反查，查不到再当表达式求值后查；也支持绿化区地址；调`RequestWalk`/`RequestWalkToGreen`；`speed`每次导航重设)、
  `CitizenFlee`、`AssignTask`、`PlaceHolder`(锚点，什么都不做)、`DebugPrint`、`ChangeControl`、`StartPuzzle`、`SendSms`、`OpenShop`、`HireNpc`、`TransferMoney`、`PayWage`、`SpawnActor`、`OpenWidget`/`CloseWidget`、
  `ForRange`(递归，上限`kMaxForRangeIterations`=1000；循环变量默认进`local`，写`self.xxx`才进脚本变量池)、`GlobalMessage`、`NPCTeleport`(destination写`home`=市民的家)、
  背包四个Change(`PickAsset`/`GrantAsset`/`DeductAsset`/`DropAsset`)、`SpawnEffect`/`SoundEffect`/`DestroyAsset`/`SingleDamage`/`AreaDamage`/`SatisfyService`、`PlayerSleep`、`GrantVehicle`、
  `NPCRevive`/`RemoveNpc`/`TeleportPlayer`/`SpawnNpc`、`RequestGet`/`RequestPost`(现场构造7个域的`RequestImplement`交给`Story::ApplyGetRequest`/`ApplyPostRequest`，不注入截屏回调)、`CreateTimer`/`RemoveTimer`/`JumpTime`、
  `VehicleCommand`/`VehicleNavigate`/`ShowRoute`/`VisualizeNavigation`、`EnterVehicle`/`BoardVehicle`/`LeaveVehicle`/`ForceLeave`。具体实现多数在`ForeverStoryFrameworkComponent`/`ForeverAssetFrameworkComponent`/
  `ForeverTrafficFrameworkComponent`/`ForeverPopulaceFrameworkComponent`。
- 其余类型转发给`map/populace/society/industry/traffic/story/player`七个域的`ApplyChange`，谁认识(返回true)就处理，同一种Change可以有多个域认识(如`add_option`门/市民/车辆各管各的)；全部返回false才在这里打一条"未实现"警告。
- `add_option`/`remove_option`之后`RefreshInteractOptions(name, category)`按类别(空=全试：citizen/vehicle/asset/door/elevator)刷新场景里同名对象的交互选项快照。`ApplySelfOption`只处理字面的`$$self.name`，其它写法走按名字查找。

`ApplySpawnNpc`：构造`Populace::CitizenSpec`(`gender`/`birthday`/`height`/`weight`/`scheduler`/`avatar`，脚本写了的覆盖日程mod默认值，生日解析失败跳过) → `Populace::SpawnCitizen` → `SetWalkInstantiateProbability(1)` →
`SetInSimulation` → `Settlement::InitFunds`(不论是否参与模拟都开账户，可带`deposit`) → `home`房间地址`SettleCitizen`(`exclusive`时先`EvictResidents(home, GetPlayerCitizen())`并`TeleportCitizen`普通住户) →
`simulation`时`RecruitCitizen` → `populaceFramework->AddCitizen`。没有`home`就没有位置，要等`npc_teleport`。
`ApplyReviveNpc`：有`map`时`Demography::Revive(*map, citizen, health)`，否则`Citizen::Revive`；再`HandleCitizenRevived`撤掉地上的尸体。复活后要`npc_teleport`才会出现在场景里。
`ApplyRemoveNpc`：不处理玩家操控的(`GetPlayerCitizen()`)和已经不在场的(`IsActive()`为假)；先`HandleCitizenDeath`撤Actor/取消通勤和任务(这时岗位还在，任务能把岗位脚本的task变量清掉)，
`inherit`求值为真时再`Demography::Bequeath`，最后`Emigration::Remove`按离城结算。
`ApplyTeleportPlayer`：`LocateRoom`失败、玩家已死时不执行；在载具里先`ApplyLeaveVehicle("", controller, true)`强制下车，再`ACitizenElement::TeleportToRoom`，最后`RequestFreezeUntilLodSettled`等目的地的建筑LOD。
`PlayerSleep`：取`GetControlledCitizen()`；`hour`留空用`Citizen::GetSleepHoursNeeded()`(清醒度还在80%以上时是0，只在屏幕上提示"还不困")；先`BeginTimeSkip(醒来时刻)`，成功后才`BeginSleep`并给所有脚本发`PlayerSleepEvent`(2026-12-29修：跳时间被拒绝/目标时间不晚于现在时不再先让市民睡着还发事件)
(`name`/`hour`/`wake`)；跳时间进行中或没有操控市民时忽略。Core在清醒度掉到0时经`hooks.onCitizenChanges`发来的强制睡觉也是这一条(`hour=16`)，见`Core/common/step.md`。

`DescribeLocation(worldLocation)`：房间地址 > 建筑地址 > 绿化区(活动圆地址或绿化区地址) > 园区地址 > 地块(顶层Lot旋转矩形包含判断)地址 > "x,y,z"(地图单位)。房间/建筑/园区用触发盒做`ECC_Pawn`小球重叠查询反查，
死亡事件的`local.location`用它。

## 跳时间(`jump_time` / `player_sleep` / 死亡复活)

`ApplyChange`的`JumpTimeChange`分支经`storyFramework->ResolveJumpTarget`求出目标 → `BeginTimeSkip(target)`。`BeginTimeSkip`在未在跳、`player`存在且`bInitialGenerationDone`为真、target晚于现在时开始：

1. 记下起始/目标时间与本次的分段计时(`WorldStepProfile*`)，置`bTimeSkipping=true`；`storyFramework->ClearDialogsForTimeSkip()`清掉所有前景/背景对话(内容在对话历史里)；`trafficFramework->BeginTimeSkip()`、
   `populaceFramework->BeginTimeSkip()`把在途行程转成虚拟时钟腿；`SetCinematicMode`锁移动/视角，`UFadeSubsystem::BeginHoldBlack()`渐黑。
2. 每帧黑屏完全盖住后`RunTimeSkipBudget`按预算约8ms墙钟小步推进：步长=min(1游戏小时, 下一个0点, 目标)(`WorldStep::NextTimeSkipStop`)，每步`SetTime`→`CrossDay()`→`TickWeather`→`UpdateSystemTime`→天气变化广播→
   `StepWorld`(与常规Tick同一份)→`StartPendingScripts`→`AdvanceTripsForTimeSkip`(步行/开车腿，完成触发到达并接着开下一条腿)→循环`TickPopulaceDomain`/`TickSocietyDomain`排空到期项(上限`WorldStep::kTimeSkipMaxDrainRounds`)→
   `DrainExpiredTimers`→`DeliverSms`。进度由`GetTimeSkipProgress`给出(已推进游戏秒/总秒)；跳的过程中再次`BeginTimeSkip`被忽略。
3. `FinishTimeSkip`：写耗时日志并存`GetLastTimeSkipMetrics()` → `trafficFramework`/`populaceFramework`的`EndTimeSkip`、`ResyncLineVehiclesAfterTimeSkip` → `UpdateSystemTime` → 调一次可选的`onFinished`(此时还黑着屏；
   死亡复活用它在黑屏下重新操控)。回调可能再开一次跳时间(如复活脚本里又`jump_time`)：若回调返回后`bTimeSkipping`已为真，本次收尾直接返回，让新的`BeginTimeSkip`继续持有黑屏和`SetCinematicMode`，不能再解除它们；否则才解除`SetCinematicMode` → `ReleaseHold`渐隐。

玩家死亡由`deathFramework`(`UForeverDeathFrameworkComponent`)接管；复活用的跳时间调用`BeginTimeSkip(target, onFinished)`，期间没有Pawn时`GetPlayerCitizen()`退回它记着的死者，Core照样保护玩家的人。

### 跳时间耗时统计

`ReportTimeSkipStats`的键：`skip.game_days`/`wall`/`wait_black`/`work`/`outside_work`/`frames`/`frame_outside_ms`/`step_world`/`trips`/`drain`/`story_timers`/`apply_changes`/`changes`，
`skip.steps`/`populace_ticks`/`society_ticks`，以及`skip.core.map/populace/society/industry/economy/demography/immigration/polit/traffic/story`。分项有重叠(应用Change也算在StepWorld和core.populace里)。
`WorldStep::Step`开头把游戏年份同步给`Populace::currentYear`(年龄随之增长)，常规Tick和跳时间共用。跳时间期间在途的步行/开车走虚拟时钟腿，不驱动Actor表现；跳完之后剩余的路由`populaceFramework`/`trafficFramework`的`EndTimeSkip`落成真实步行/继续行驶。
`GetSkipCreditSeconds`/`SetSkipCreditSeconds`在一条腿提前走完后把多出来的游戏秒传给下一条腿(同一个分步内可连续走完多条腿)。

## 依赖关系

- 依赖：25个域组件头文件；Core的`map/populace/society/industry/traffic/story/player/polit`及各自`*_save.h`、`common/registry.h`/`config.h`/`error.h`/`implement.h`/`save.h`/`step.h`、`story/change.h`/`script.h`；
  `Element/CitizenElement`/`VehicleElement`/`BuildingElement`/`DoorElement`；`Mod/ForeverSaveSubsystem`；`Player/ForeverPlayerController`。
- 被`AForeverPlayerGameMode`引用：场景里没有已放置的实例时动态`SpawnActor`一个兜底，见`ForeverPlayerGameMode.md`。各域组件通过`Cast<AForeverFrameworkActor>(GetOwner())`取域指针。
