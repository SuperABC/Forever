# ForeverFrameworkActor

## 职责

`AForeverFrameworkActor`是场景里唯一的Framework入口Actor：持有Core的8个顶层域对象(`Map`/`Populace`/`Society`/`Polit`/`Industry`/`Traffic`/`Story`/`Player`)，
按域划分的`UForeverFrameworkComponent`子类(Asset/Building/Populace/Roadnet/Room/Sky/Story/Terrain/Traffic/Vegetation/Lamp/Weather/Trail/Ripple/Splash/Zone等，
前面几个见`ForeverFrameworkComponent.md`对照表)，负责**分阶段生成世界**、**每帧Tick编排**和**Change分发**。`Map`不属于任何单一域组件，
是Terrain/Zone/Building/Roadnet等共同读写的公共数据，所以放在Actor层面持有。没有"Global"域组件——串联各域的编排逻辑就落在这个Actor自己身上。

## 关键设计

- 构造函数里手动创建`USceneComponent`当根组件，**必须设成Static**：否则挂在下面的每个子组件(哪怕自己设成Static)都会被引擎视为Movable，成千上万的墙体/碰撞盒堆进动态八叉树和
  动态broadphase，建筑LOD整层增删越来越卡(见`ForeverBuildingFrameworkComponent.md`"性能")。13个域组件都用`CreateDefaultSubobject`创建，是固定组成部分。
- **7个域指针全部是原生指针，不是`std::unique_ptr`**：头文件里只有前置声明，UHT给UCLASS生成的VTableHelper构造函数(在`.gen.cpp`，看不到完整类型)会在异常展开路径引用`~unique_ptr`而编译失败。
  所以用原生指针+显式析构函数(定义在`.cpp`里)和`EndPlay`里手动`delete`。它们不跨DLL(`Core.lib`静态链接进本模块)，普通`delete`安全；彼此不持有对方的裸指针，删除顺序不影响内存安全。
- **`EndPlay`的最后一步是卸载mod dll**(2026-11-25)：各域`delete`完之后`Script::ClearCache()`，再`Registry::Get().UnloadMods()`。mod dll只在一局期间留在进程里，回到菜单时进程里没有任何mod dll(`CONVENTIONS.md`第13节)。卸载之前要先收掉UE对象手里的mod实例(目前只有`UPuzzleWidget`，调`AbortPuzzle()`)。还有mod实例活着的dll不会被卸载，`Forever.log`里会有`LogForeverCore`的警告。
- **`EndPlay`释放Core之前先断开事件来源**(2026-12-14)：拆场景时各Actor的EndPlay/销毁顺序不定，本Actor先释放Core、之后玩家控制器才放开操控的市民时，`ACitizenElement::UnPossessed`恢复感应盒碰撞会立刻触发房间/园区/建筑的重叠事件，用到已释放的Room和脚本(偶发崩在`Script::MatchEvent`)。所以`delete`之前先`storyFramework->Init(nullptr)`(之后的`BroadcastPlayerLocation`等直接跳过)，再把玩家操控的Pawn`SetActorEnableCollision(false)`(之后不再产生重叠事件；这一下同步触发的离开事件里Core还在，剧情已断开)。
- **`EndPlay`必须同步`delete`各域**，不能只靠析构函数：析构时机取决于UObject垃圾回收，可能晚于下一次PIE；`Map`持有的`ModLoader`析构时才`FreeLibrary`卸载mod dll，
  没卸载干净时下一次`LoadLibrary`拿到旧dll镜像，表现为"代码改了、编译成功、PIE里跑的还是旧逻辑"。`EndPlay`/析构里都要**先`WaitForPendingPathfinding()`**
  等异步寻路任务跑完(后台线程还持有`map`/`populace`裸指针；不能用"派发GameThread任务再等"，会在GameThread上死锁)。
  `EndPlay`接着调`terrainFramework->WaitForPendingBuild()`，等地形显示网格的后台计算(同样在读`map`)完再`delete map`：地形组件自己的`EndPlay`要到`Super::EndPlay`里才执行，那时`map`已经删了。析构里不碰`terrainFramework`，那时组件可能已经被回收。
- **每个`Ensure*Generated()`幂等，只保证自己那个域，不调别的域/步骤**，依赖顺序由`BuildGenerationStages`显式列出：人口要用`map`(`ComputeAccommodationTarget`/`Checkin`)；
  社会要用`map`/`populace`；玩家要用`populace->GetCurrentYear()`(开局时间=那一年1月1日7点(`Player::kStartHour`)，让生日/年龄与时钟自洽，见`populace.md`"生日换算")；
  产业/交通按地图生成；剧情独立。
- **载具在剧情之后生成**：`AVehicleElement::Init`会立刻烘焙`vehicle->GetOptions()`快照，而"上车"选项要等`game_start`广播后才被加上，所以`EnsureTrafficGenerated`只建Core对象，
  `GenerateVehicles`放在"构建载具"阶段(`ACitizenElement`同理等`game_start`后才流式生成)。

## 分阶段生成 + 开局进度(`BuildGenerationStages`/`RunGenerationStep`/`GetLoadProgress`)

整段同步生成会卡死主线程几十秒，开局黑屏上的进度条没机会重绘，所以`BeginPlay`只登记一串阶段(`generationStages`)，`Tick`每帧执行一个。`BeginPlay`先调
`AForeverPlayerController::InitializeOnce`(打包版里本Actor的BeginPlay先于Controller的，game_start里的小游戏/对话要用Widget)。

阶段顺序(新游戏/读档同一套)：加载模组(`Registry::RefreshMods`+`Script::ClearCache`清脚本解析缓存+新开局`SaveGame::ResetInstanceCounters`把mod命名计数器清零+`ValidateMainStoryDependencies`) → 预热截屏(`UForeverWeaponComponent::WarmUpScreenshot`，相机拍照第一次GPU回读约0.5s卡顿，趁加载界面先偷偷截一张丢掉) → 构建地形 → 路网 → 园区 → 建筑 → 栽种植被 → 布置路灯 →
构建交通(建完紧接着`ClearPlantsUnderRoads`：只新开局，用`UModAssetSubsystem`按模型包围盒顶量每种植物的高度(cm÷1000换地图单位，加载失败给0)，交给`Map::ClearPlantsUnderRoads`清掉路/轨道下面会穿出来的植物，见`Source/Core/map/vegetation.md`"桥下") → 生成地形/道路/园区/建筑/植被/路灯模型 → 构建人口 → 构建社会与产业(Society+Player+Industry，最后`EnsureAssetsGenerated`：重建不动产资产+给政府；新游戏的私家车/货车要等game_start里的`grant_vehicle`分配、读档`ResolveVehicleAssets`按存档恢复所有者) → (只有读档)恢复存档(`EnsureStoryGenerated`恢复全部脚本状态) →
构建载具(读档：恢复载具与玩家，含`RestoreControlledPawn`/`RestoreWorldAssets`) → 预热建筑(`UForeverBuildingFrameworkComponent::WarmUpDecorations`，全城建筑的自定义模型，2026-12-06) → 预热物品(`UForeverAssetFrameworkComponent::WarmUpAssets`，所有已启用物品mod、世界里现有物品、房间家具和固定物品的网格提前加载(编辑器里等网格编译完)，物品各临时生成销毁一次，免得第一次走近商店时卡一下) → 预热车辆(`UForeverTrafficFrameworkComponent::WarmVehicleClasses`，停车位车辆蓝图提前加载并临时生成销毁一次，免得第一次走近船/飞机等大模型卡2-3秒) → 预热交通(`UForeverTrafficFrameworkComponent::GetJunctionTraffic`) → 预热地图(`UMapWidget::WarmUp`，M地图第一次打开不再黑屏) → 加载场景外壳 → 加载并执行主线剧情(新游戏，或读档恢复脚本失败时) → 加载近处细节。新游戏24个生成阶段+3格，读档25个生成阶段+2格，都是27格。

**生成阶段之后的三格(2026-11-30，`ESceneLoadStep`/`sceneStep`)**：生成阶段全部走完置`bWorldGenerated`(`IsWorldGenerated()`)并`RequestFreezeUntilLodSettled`冻结世界，之后`RunGenerationStep`按`sceneStep`走，每格同样先空一帧把文字画出来：
1. **加载场景外壳**(`Shell`)：建筑从`IsWorldGenerated`起建全城外壳，等`UForeverBuildingFrameworkComponent::IsShellSettled()`(外壳排空、冻结已解开)。同时等地形碰撞在后台烘焙完(`UForeverTerrainFrameworkComponent::IsCollisionReady()`，2026-12-19)。
2. **加载并执行主线剧情**(`Story`，只在`bGameStartPending`时有：新游戏，或读档恢复脚本失败)：`EnsureStoryGenerated`(新游戏在这里新建Story、Init；读档已在"恢复存档"建好，直接返回) + `StartOpeningStory`(`BroadcastGameStart`)。
3. **加载近处细节**(`Detail`，`BeginNearDetail`)：置`bInitialGenerationDone`，近处LOD从这时起按玩家位置建，进度满格要等`IsLodSettled()`。读档在这里重新冻结到近处细节建完(玩家在"恢复载具与玩家"就已回到存档位置，那次冻结在外壳排空时解开了)；新游戏不另外冻结：剧情里占有市民自己会冻结。
- 读档的"恢复存档"留在生成阶段里，因为下一格"恢复载具与玩家"的`RestoreControlledPawn`要看`bScriptsRestored`。新游戏里"构建载具"/预热几格执行时Story还不存在。
- 近处LOD(`ABuildingElement`按玩家距离建楼梯/房间/家具)等`IsInitialGenerationDone`才开始，免得在过渡用的DefaultPawn(地图中心)附近白建一圈；只有外壳用`IsWorldGenerated`。
- 市民/物品/门/地形LOD环/水面/路口信号/线路车物理切换仍等`IsInitialGenerationDone`(game_start之后)，和原来一样。
- "构建载具"阶段现在早于game_start：载具Actor生成时烘焙的选项快照是空的，game_start里的`add_option`会刷新已生成的载具Actor(`ApplySelfOption`/`RefreshInteractOptions`)；`vehicle_navigate`排进`pendingNavigations`照常处理。

**路口通行表预热**：`JunctionTraffic`原来是懒构建的：第一个市民开始走路、`ACitizenController::GateCrosswalk`第一次调`GetJunctionTraffic()`才`BuildFromMap`(日志"junction traffic built (N connections)"出现在第一个市民走路那一刻，约2秒)，现在"预热交通"阶段提前建好。

- 地图被拆成`BuildMap*`(Core数据，读档时`BuildMapTerrain`恢复整张地图其余跳过)和`Generate*Mesh`(UE网格)两批：Core数据全部算完才统一生成网格，
  因为Roadnet要采样地形/水面，Zone/Building要用Roadnet产出的Lot，路网网格要等`InitZones`/`InitBuildings`新增的小路。**构建交通排在地形网格之前**，因为instantiate线路(火车)铺轨要请求地形抬升/挖隧道洞。
  植被/路灯要等路网开口/园区/建筑齐全才能避开出入口，网格Z取地形高度所以在地形之后。
- 地图大小：config.json顶层`map_size`(数字或`[宽,高]`，见`Core/common/config.md`)优先，不写或不是2的整数次幂时用默认`kDefaultMapWidth/Height`=1024(`ResolveMapSize`)；出生点`GetDefaultSpawnLocation`也按它算地图中心。必须是2的整数次幂(LOD网格最粗一级跨度要正好等于边长)，且`w*h/(512*512)`>1才会生成山，见`Source/Basic/map/terrain_mountain.md`。
  `GetDefaultSpawnLocation()`给GameMode用(地图中心，地形还没生成)，`AForeverPlayerGameMode`不再提前生成地图。
- 每个阶段占两帧：第一帧只让`GetLoadProgress`的"当前阶段名"被控件读到并画出来，第二帧才执行(阶段会同步卡住主线程)。`LoadMap`结束后先空等2帧让黑屏渲染。
  每个阶段执行时登记一个`ErrorScope(kErrorScopeStep, 阶段名)`，自己不接异常：阶段里抛出的任何异常由`Tick`外面那层`CORE_GUARD`接住，这一局结束、回菜单并显示原因(类别、消息、在哪个阶段/mod/文件)，见`CoreGuard.md`。
  所有"生成世界过程中的致命错误"(mod依赖缺失、取名重试耗尽、取名器未启用等)都在Core层`THROW_EXCEPTION`，一路穿到这里处理，中间层不感知。
- 最后一个阶段完成后置`bWorldGenerated`，玩家如果还是过渡用的`ADefaultPawn`，会被挪到地形上方的地图中心；进入"加载近处细节"时(game_start已广播完/读档外壳已排空)置`bInitialGenerationDone`
  (`IsInitialGenerationDone()`只读，game_start广播是同步的，这个标志就是"响应完"的等价物)。`bInitialGenerationDone`之前`Tick`只驱动生成、不推进时钟/调度。
- `GetLoadProgress(done, total, label)`：total=阶段数+2("加载场景外壳"、"加载近处细节"，后者等`IsLodSettled()`)，要广播game_start时再+1("加载并执行主线剧情")；进度满格才渐隐(`UI/FadeWidget`)；`BeginPlay`之前total=0。
- 生成完成前其它组件不干活：`ForeverBuildingFrameworkComponent`/`ABuildingElement::Tick`(`IsWorldGenerated`之前什么都不做，之后建外壳；近处LOD等`IsInitialGenerationDone`；`IsLodSettled()`要game_start后再过2帧才为真)、`ForeverTerrainFrameworkComponent`(地形LOD环)、
  `ForeverPopulaceFrameworkComponent`(否则game_start前就流式生成市民，选项快照为空)。

### `ValidateMainStoryDependencies()`

遍历`Config::GetStoryScripts()`(Story screen里玩家添加的脚本列表，即`config.json`的`story_scripts`；为空就是没有主线脚本，不校验)，
对每个脚本的`Script::GetModDependences`里每个mod id调`Registry::CheckModRegistered`，缺失就`THROW_EXCEPTION(DataException)`。这是兜底二次校验，
更早的校验在`ForeverConfigBridgeSubsystem::ValidateAndStartGame`。

## 读档

`FetchActiveLoad()`第一次调用时从`UForeverSaveSubsystem::ConsumePendingLoad()`取走读档请求，之后一直返回同一份(没有读档返回`nullptr`)。各域在自己的生成步骤里按存档恢复，失败时打错误并退回重新生成：
- 地图：`MapSaveCodec::Load`，成功后`SaveGame::RestoreInstanceCounters`恢复各mod类命名计数器(必须在其余域重新生成之前，新建的mod实例才不和恢复出来的名字撞)；失败时还有屏幕提示。
- 人口(`bPopulaceRestored`，连同房产归属/住处)；社会段按市民下标引用市民，**只有人口也是按存档恢复的才读**；人口恢复而社会重新生成时不再跑`GenerateEmploymentHistory`(经历里已有)。
  人口段留给社会段去连的`pendingJobExperienceOrganizations`在社会步骤后清空。
- 玩家(时钟/生命/物品/房间)、产业(按地图重新生成仓库/工坊再放回库存)、交通(站点/线路/车辆)。
- 剧情：`Story::Init`后`ScriptSaveCodec::Load`恢复全部Script状态，成功时**不广播game_start**(`bScriptsRestored`，game_start做过的事在存档里已是结果)；
  之后在"恢复载具与玩家"阶段由`RestoreControlledPawn`按存档UE段让玩家重新操控存档时的市民(开车时先占有市民再上车，位置朝向/视角/肩膀武器/弹匣余量都恢复；线路公交位置以Core的Route为准不覆盖)。

## Tick

生成完成之后每帧：`player->Tick`推进全局时钟 → `UpdateSystemTime`写系统变量 → 左上角固定key=9000显示游戏时间 → `UpdateSky` → 天气(先`ConsumeChanged`广播`weather_change`，再把天气和风力`Player::GetWind()`一起交给`UpdateWeather`，
- 雨雪落不落得进屋不在这里判断(不看玩家在不在房间里)：天气组件自己拍一张自顶向下的遮挡图，屋里、桥下、树下都落不进去，屋顶和露台照样淋雨，见`ForeverWeatherFrameworkComponent.md`。
**必须在`UpdateWind`之前**，风的倍数由它写入) → `UpdateWind` → `UpdateTreeShadows`(树格子投影，内部0.25秒一次) → `UpdateLamps` → 调度。

调度：`crossedDay = (bIsFirstTick && !FetchActiveLoad()) || player->CrossDay()`。开局当天时钟刚设好，不会天然跨天，所以新开局的第一帧强制当作跨天：排当天的Job/Organization调度表，工业(含全城物流配货，不跑第一天卡车没货可送)、经济日结、人口推进、迁入也照跑一次。读档的局不强制：计时器、库存、账目都在存档里，再跨一次天会把日结多跑一遍、把已经过了的计划节点立刻重跑。
现场构造一个只覆盖这一帧的`RequestImplement`(Job/OrganizationMod通过`Post()`查市民家/工位地址，见`Core/common/implement.md`)，依次`Tick`：map → populace → society(两者的回调
构造per-entity的`ScriptContext`，`context.self`指向`citizen->GetJob()->GetScript()`/`organization->GetScript()`，对每个`Change*`调`ApplyChange`；`Change*`所有权在产出它的mod实例上，这里只读) →
`Economy::SyncIndustry` → industry → 每日经济(`crossedDay`时`Economy::Daily`，货款/服务/房租/工资/补助/月初分红，之后检查`Ledger::Total()==0`否则报错，见`Core/society/economy.md`) →
traffic(并把`ConsumeStopEvents`转成`EnterStopEvent`/`LeaveStopEvent`广播给公交自己的script；`ConsumeRailDispatches`(2026-12-21)：没人开的有轨载具挡线路满2游戏小时被Core送回车位，以"铁路调度"的名义给玩家操控的市民发一条短信，`SmsStore::Send`) → story → `FireExpiredTimers`。

**人口变化**(2026-11-27，`MakeStepHooks`)：`controlledCitizen=GetControlledCitizen()`(开车/坐公交时取载具的`GetPreviousPawn`，同存档；2026-12-15前开车时是空)，`protectedCitizen=GetPlayerCitizen()`(另外包括死亡后等复活的那个)；`onDeparted`(离城)/`onImmigrated`(迁入)各写一行日志后照旧`HandleCitizenDeath`/`AddCitizen`；`onDemography`对自然死亡`HandleCitizenDeath`、出生`AddCitizen`、搬家`TeleportCitizen(新家)`，每件事一行"人口：…"日志(`LogTemp`)。`StepWorld`在跨天那一步再写一行"人口（日汇总）"(出生/自然死亡/结婚/搬家/迁入/离城人数)。没有任何界面显示，也不发脚本事件。新的每帧逻辑加进这同一个`Tick`，不要新开入口。

## 统一的Change消费入口：`ApplyChange`

**一条脚本指令是一个可以整体跳过的操作**：`ApplyChange`只做一件事——用`GuardData`包住`ApplyChangeUnguarded`(原来的全部内容)。指令里的数据错误(表达式写错、名字找不到)只跳过这一条并打警告，后面的指令照常执行；mod错误和内部错误不在这里接，往外抛给`CoreGuard`结束这一局。`for_range`的子指令、分支选项的指令也走`ApplyChange`，所以各自独立跳过。

分派方式(2026-11-25)：`switch (change->GetKind())`，每种Change一个`case`，进了分支再`static_cast`成子类
(`Dependence/story/change.md`"种类")。以前是39个`dynamic_cast`的if链。分支体没有动：以`return`结尾的=UE自己处理完了；
以`break`结尾的和`default`=继续往下交给Core七个域。`add_option`/`remove_option`在`switch`前后各有一小段(`ChangeCast`)，
分别是"脚本给自己加选项"和"刷新场景里的选项"。新增一种只有UE能做的Change就在这个`switch`里加一个`case`。

populace/society的Tick回调、`UForeverStoryFrameworkComponent::BroadcastGameStart`的回调等任何地方产出的`Change`都走这一个函数。顺序：
1. 先判`change->GetCondition()`(非空且求值为假就不执行)，`for_range`的子change等也经过这里。
2. 需要UE层能力的类型直接处理并`return`：`NPCNavigateChange`(按姓名/房间地址反查，查不到再当表达式求值后查，调`RequestWalk`)、`NPCTeleportChange`(destination写`home`=市民的家)、
   `PlaceHolderChange`(`ScriptMod::FindLabel`的锚点，什么都不做)、`DebugPrintChange`、`ForRangeChange`(递归，上限`kMaxForRangeIterations`=1000，循环变量写进当前脚本变量池)、
   `GlobalMessageChange`、`NPCReviveChange`/`SpawnNpcChange`(`ApplyReviveNpc`/`ApplySpawnNpc`)、计时器/操控权/小游戏/商店/工资/载具上下车等转发给`storyFramework->Apply*`，
   背包四个Change转发给`assetFramework`，测试导航/载具命令转发给`trafficFramework`/`populaceFramework`。这些都需要Core域看不到的`Room*`/`ACitizenElement`/`GEngine`/`APlayerController`/UMG。
3. 其余类型转发给map/populace/society/industry/traffic/story/player七个域的`ApplyChange`，谁认识(返回true)就处理，同一种Change可以有多个域认识(如`add_option`门/市民/车辆各管各的)。
   全部返回false才在这里打一条"未实现"警告(域自己不打，避免重复刷屏)。
4. `add_option`/`remove_option`之后`RefreshInteractOptions(name)`让场景里同名的市民/车辆/公交/资产/门/电梯轿厢刷新交互选项快照，否则要等下次重新生成才看到变化。

`ApplySpawnNpc`：Core里`Populace::SpawnCitizen`建市民，`SetInSimulation(simulation)`，写了`exclusive`先`Map::EvictResidents`把`home`的普通住户搬走(逐个`TeleportCitizen`挪Actor)，再`SettleCitizen`(按`home`房间地址)，`simulation`为真才`RecruitCitizen`；每个NPC都`Settlement::InitFunds`
(钱包不论参不参与模拟都开，被玩家操控时直接有钱)；没有`home`则没有位置，要等`npc_teleport`；最后`populaceFramework->AddCitizen`登记进流式生成列表。
`ApplyReviveNpc`：`Citizen::Revive`，之后需要`npc_teleport`才会出现。`ApplyRemoveNpc`(`remove_npc`)：不处理玩家操控的和已经不在场的市民；先`HandleCitizenDeath`撤Actor、取消通勤和任务，再`Emigration::Remove`按离城结算并打上`removed`。`ApplyTeleportPlayer`(`teleport_player`)：房间地址找不到、死亡流程中不执行；在载具里先`ApplyLeaveVehicle("", controller, true)`强制下车，再`ACitizenElement::TeleportToRoom`，最后`RequestFreezeUntilLodSettled`等目的地的建筑LOD。`request_get`/`request_post`：现场构造`RequestImplement`(七个域，不注入截屏回调)交给`Story::ApplyRequest`，结果写进脚本变量(`Dependence/story/change.md`)。`GetControlledCitizen()`：玩家Pawn是`ACitizenElement`时返回其市民(玩家的钱就是它在Ledger里的账户)。

`DescribeLocation(worldLocation)`：房间地址 > 建筑地址 > 园区地址 > 地块(顶层Lot旋转矩形包含判断)地址 > "x,y,z"(地图单位)。房间/建筑/园区用触发盒做`ECC_Pawn`小球重叠查询反查，死亡事件的`local.location`用它。

## 依赖关系

- 依赖：13个域组件头文件；Core的`map/populace/society/industry/traffic/story/player`及各自`*_save.h`、`common/registry.h`/`config.h`/`error.h`/`implement.h`/`save.h`、`story/change.h`/`script.h`；
  `Element/CitizenElement`/`VehicleElement`/`BuildingElement`/`DoorElement`；`Mod/ForeverSaveSubsystem`；`Player/ForeverPlayerController`。
- 被`AForeverPlayerGameMode`引用：场景里没有已放置的实例时动态`SpawnActor`一个兜底，见`ForeverPlayerGameMode.md`。各域组件通过`Cast<AForeverFrameworkActor>(GetOwner())`取域指针。

## 跳时间(jump_time)
`ApplyChange`的`JumpTimeChange`分支 → `BeginTimeSkip(target)`。流程：
0. 开始时先`storyFramework->ClearDialogsForTimeSkip()`清掉所有前景/背景对话(2026-12-13，内容在对话历史里，见`ForeverStoryFrameworkComponent.md`"跳时间清空对话")；跳的过程中新来的对话照常排队。
1. `Begin`：`populaceFramework->BeginTimeSkip()`(在途行走全部冲刷到目的地，之后`RequestWalk`同步瞬移+`npc_arrive`)、
   `SetCinematicMode`锁移动/视角、`UFadeSubsystem::BeginHoldBlack()`渐黑；黑屏保持住之后才开始推进(没显示黑屏则直接开始)。
2. 每帧`Tick`在跳期间整体让位给`RunTimeSkipBudget`(预算约8ms墙钟)：小步推进，步长=min(1游戏小时, 下一个0点, 目标)；
   每步`SetTime`→`CrossDay`(这一步跨了0点才为真，保证每日体恰好一天一次)→天气和风`Player::TickWeather`+`weather_change`→`StepWorld`
   (map/populace/society/industry/经济+移民/traffic/story，**与常规Tick共用同一份**)→反复排空Job/Scheduler/组织到期项
   (`HasDueTimers`)→`DrainExpiredTimers`(story计时器)。
3. `FinishTimeSkip`：结束跳时间模式、`ResyncLineVehiclesAfterTimeSkip`(线路车的物理车收回，以时刻表为准)、解锁输入、`ReleaseHold`渐隐。
进度：`GetTimeSkipProgress`(已推进游戏秒/总秒)，黑屏进度条直接用。跳期间再触发jump_time被忽略。
`BeginTimeSkip(target, onFinished)`：返回是否真的开始了；可选的`onFinished`在`FinishTimeSkip`里`UpdateSystemTime`之后、解锁输入和黑屏渐隐之前调一次(死亡复活用它在黑屏下重新操控，见`ForeverDeathFrameworkComponent.md`)。
跳时间耗时统计(2026-11-27)：每次跳完`ReportTimeSkipStats`往日志写一行`跳时间耗时: ...`并存进`GetLastTimeSkipMetrics()`：总墙钟、等黑屏、预算内工作、预算外(渲染+其它Tick，按帧平均)、帧数，`StepWorld`/行程腿/排空到期项/story计时器/应用Change(秒和条数)，以及Core各域(`WorldStepProfile`，经`MakeStepHooks`的`hooks.profile`)。分项有重叠(应用Change也算在StepWorld和core.populace里)。
玩家死亡：`deathFramework`(`UForeverDeathFrameworkComponent`)；复活跳时间期间没有Pawn，`GetPlayerCitizen`退回它记的死者，Core照样保护玩家的人。
局限：走路用瞬移代替；`StepWorld`开头把游戏年份同步给`Populace::currentYear`(`SetCurrentYear`，年龄随之增长)，常规Tick和跳时间共用。
`StepWorld`/`TickPopulaceDomain`/`TickSocietyDomain`是从原Tick里抽出来的，顺序不能变。

## 政治域(2026-11-21)
- `EnsurePolitGenerated`(在`EnsureSocietyGenerated`之后)：设`SetPolitLogSink`(Core的政治日志落到`LogPolit`，PIE日志里搜"LogPolit"，每行自带游戏时间)；读档走`PolitSaveCodec::Load`(会议室地址按存档，不再重选)，失败退回新开局`Polit::Init`(党员/会议室一次性确定)。
- `MakeWorldDomains`带上`polit`；`MakeStepHooks`的`onPoliticsTicked`取`polit->ConsumeMeetingNotices()`，对每个党员(跳过玩家操控的市民)调`UForeverStoryFrameworkComponent::BroadcastMeeting`。
- 析构/`Reset`里`polit`先于`society`删除(Polit持有被Society绑定的政策值，Society不拥有它)。
- PIE只验证第一天的党内选举(1号12:00党员去会议室、15:00散会选党首)，其它长期行为靠CoreTest的polit套件。

## 2026-11-16

- `ApplyChange`新增`AssignTaskChange`分支(`Society::FindOrganizationByScript`→`populaceFramework->AssignTask`；`vehicles`每项各自`EvaluateExpression`得到载具类别列表)。
- 跳时间：`BeginTimeSkip`先交通后市民把在途行程转成虚拟时钟腿，`RunTimeSkipBudget`每个分步`StepWorld`之后调`AdvanceTripsForTimeSkip(stepSeconds)`，`FinishTimeSkip`先交通后市民`EndTimeSkip`。
  `GetSkipCreditSeconds/SetSkipCreditSeconds`传递一条腿提前走完多出来的游戏秒给下一条腿。

## 绿化区（2026-11-20）
- 创建/初始化阶段：`greenFramework`(`UForeverGreenFrameworkComponent`，见其.md)`GenerateGreens(map)`；`InitGreens`阶段在世界生成里放在`InitBuildings`之后、`InitVegetation`之前。
- `npc_navigate`：目的地先按房间地址找，找不到再`Map::LocateGreen`(没写圆序号=第0个圆)，转发`RequestWalkToGreen`。`visualize_navigation`同样有绿化地址分支(导航线终点取圆内随机点)。
- `DescribeLocation`：落在绿化多边形内时，在某个活动圆里返回圆地址，否则返回绿化区地址(没连路的绿化区返回绿化名)。

- **`player_sleep`**(2026-11-26)：`ApplyChange`里直接处理。取玩家操控的市民，`hour`留空就用`Citizen::GetSleepHoursNeeded()`(清醒度还在80%以上时是0，只在左上角提示"还不困")，给了就睡那么久；然后`Citizen::BeginSleep(现在, 小时数)` + `BeginTimeSkip(现在+小时数)`，再发`player_sleep`事件给所有脚本(name、hour、wake，2026-11-28)。跳时间进行中再来的忽略。Core在清醒度掉到0时经`hooks.onCitizenChanges`发来的强制睡觉也是这一条(`hour=16`)，见`Core/common/step.md`。

## 短信与党首事件(2026-11-28)
- `ApplyChangeUnguarded`的`ChangeKind::SendSms`转`UForeverStoryFrameworkComponent::ApplySendSms`(要算脚本键，只能在UE层)。
- `Tick`：`UpdateSystemTime`之后`UpdatePlayerName(GetPlayerCitizen()的姓名)`；`FireExpiredTimers`之后`DeliverSms(GetPlayerCitizen())`。跳时间每一步在`DrainExpiredTimers`之后也`DeliverSms`。
- `MakeStepHooks`的`onPoliticsTicked`：党代会通知之后再取`Polit::ConsumeLeaderNotices()`，构造`PartyLeaderEvent`调`BroadcastPartyLeader`。
