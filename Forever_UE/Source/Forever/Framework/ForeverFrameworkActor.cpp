#include "Framework/ForeverFrameworkActor.h"
#include "Framework/CoreGuard.h"

#include "map/map.h"
#include "map/room.h"
#include "map/green.h"
#include "map/polygon.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/job.h"
#include "society/settlement.h"
#include "society/economy.h"
#include "society/immigration.h"
#include "society/emigration.h"
#include "populace/demography.h"
#include "story/story.h"
#include "story/runtime.h"
#include "story/change.h"
#include "story/expression.h"
#include "story/script.h"
#include "industry/industry.h"
#include "traffic/traffic.h"
#include "traffic/route.h"
#include "traffic/station.h"
#include "traffic/vehicle.h"
#include "story/event.h"
#include "player/player.h"
#include "common/registry.h"
#include "common/utility.h"
#include "common/implement.h"
#include "common/step.h"
#include "common/config.h"
#include "common/error.h"
#include "common/save.h"
#include "common/random.h"
#include "polit/polit.h"
#include "Player/ForeverCharacter.h"
#include "Player/ForeverWeaponComponent.h"
#include "common/json.h"
#include "Element/CitizenElement.h"
#include "Element/VehicleElement.h"
#include "Element/AssetElement.h"
#include "Element/DoorElement.h"
#include "Framework/ForeverWeatherFrameworkComponent.h"
#include "Framework/ForeverRippleFrameworkComponent.h"
#include "Framework/ForeverSplashFrameworkComponent.h"
#include "Framework/ForeverTrailFrameworkComponent.h"
#include "Framework/ForeverMusicFrameworkComponent.h"
#include "Framework/ForeverDeathFrameworkComponent.h"
#include "Framework/ForeverZoneFrameworkComponent.h"
#include "Framework/ForeverGreenFrameworkComponent.h"
#include "Framework/ForeverDoorFrameworkComponent.h"
#include "Framework/ForeverPropFrameworkComponent.h"
#include "Framework/ForeverRoomLightFrameworkComponent.h"
#include "Framework/ForeverWindowFrameworkComponent.h"
#include "map/building.h"
#include "map/zone.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"
#include "Element/BuildingElement.h"
#include "map/cabin.h"
#include "map/front.h"
#include "map/door.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"

#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/DefaultPawn.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverAvatarSubsystem.h"
#include "UI/MapWidget.h"
#include "UI/PuzzleWidget.h"
#include "UI/PhoneWidget.h"
#include "UI/FadeSubsystem.h"
#include "HAL/PlatformTime.h"

#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverTrafficLightFrameworkComponent.h"
#include "Framework/ForeverBuildingFrameworkComponent.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverRoadnetFrameworkComponent.h"
#include "Framework/ForeverRoomFrameworkComponent.h"
#include "Framework/ForeverSkyFrameworkComponent.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverTerrainFrameworkComponent.h"
#include "Framework/ForeverWaterFrameworkComponent.h"
#include "Framework/ForeverVegetationFrameworkComponent.h"
#include "Framework/ForeverLampFrameworkComponent.h"
#include "Mod/ForeverSaveSubsystem.h"
#include "Mod/ForeverModSubsystem.h"
#include "Mod/ModAssetSubsystem.h"
#include "Components/SceneComponent.h"

AForeverFrameworkActor::AForeverFrameworkActor()
{
	PrimaryActorTick.bCanEverTick = true; // 生成阶段驱动 + 全局时钟/各域Tick，见.md"Tick"

	sceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = sceneRoot;
	// 根组件必须Static:否则挂在下面的子组件(哪怕自己设成Static)都会被引擎视为Movable，
	// 成千上万的墙体/碰撞盒堆进动态八叉树和动态broadphase，建筑LOD增删越来越卡，
	// 见ForeverBuildingFrameworkComponent.md"性能"一节。
	sceneRoot->SetMobility(EComponentMobility::Static);

	assetFramework = CreateDefaultSubobject<UForeverAssetFrameworkComponent>(TEXT("AssetFramework"));
	buildingFramework = CreateDefaultSubobject<UForeverBuildingFrameworkComponent>(TEXT("BuildingFramework"));
	populaceFramework = CreateDefaultSubobject<UForeverPopulaceFrameworkComponent>(TEXT("PopulaceFramework"));
	roadnetFramework = CreateDefaultSubobject<UForeverRoadnetFrameworkComponent>(TEXT("RoadnetFramework"));
	roomFramework = CreateDefaultSubobject<UForeverRoomFrameworkComponent>(TEXT("RoomFramework"));
	skyFramework = CreateDefaultSubobject<UForeverSkyFrameworkComponent>(TEXT("SkyFramework"));
	storyFramework = CreateDefaultSubobject<UForeverStoryFrameworkComponent>(TEXT("StoryFramework"));
	terrainFramework = CreateDefaultSubobject<UForeverTerrainFrameworkComponent>(TEXT("TerrainFramework"));
	waterFramework = CreateDefaultSubobject<UForeverWaterFrameworkComponent>(TEXT("WaterFramework"));
	trafficFramework = CreateDefaultSubobject<UForeverTrafficFrameworkComponent>(TEXT("TrafficFramework"));
	trafficLightFramework = CreateDefaultSubobject<UForeverTrafficLightFrameworkComponent>(TEXT("TrafficLightFramework"));
	vegetationFramework = CreateDefaultSubobject<UForeverVegetationFrameworkComponent>(TEXT("VegetationFramework"));
	lampFramework = CreateDefaultSubobject<UForeverLampFrameworkComponent>(TEXT("LampFramework"));
	weatherFramework = CreateDefaultSubobject<UForeverWeatherFrameworkComponent>(TEXT("WeatherFramework"));
	trailFramework = CreateDefaultSubobject<UForeverTrailFrameworkComponent>(TEXT("TrailFramework"));
	rippleFramework = CreateDefaultSubobject<UForeverRippleFrameworkComponent>(TEXT("RippleFramework"));
	splashFramework = CreateDefaultSubobject<UForeverSplashFrameworkComponent>(TEXT("SplashFramework"));
	// 先找出这一帧谁碰了水，再推进波纹：扰动当帧就进模拟。
	rippleFramework->AddTickPrerequisiteComponent(splashFramework);
	musicFramework = CreateDefaultSubobject<UForeverMusicFrameworkComponent>(TEXT("MusicFramework"));
	deathFramework = CreateDefaultSubobject<UForeverDeathFrameworkComponent>(TEXT("DeathFramework"));
	zoneFramework = CreateDefaultSubobject<UForeverZoneFrameworkComponent>(TEXT("ZoneFramework"));
	greenFramework = CreateDefaultSubobject<UForeverGreenFrameworkComponent>(TEXT("GreenFramework"));
	doorFramework = CreateDefaultSubobject<UForeverDoorFrameworkComponent>(TEXT("DoorFramework"));
	propFramework = CreateDefaultSubobject<UForeverPropFrameworkComponent>(TEXT("PropFramework"));
	roomLightFramework = CreateDefaultSubobject<UForeverRoomLightFrameworkComponent>(TEXT("RoomLightFramework"));
	windowFramework = CreateDefaultSubobject<UForeverWindowFrameworkComponent>(TEXT("WindowFramework"));
}

// 政治域日志的UE落点：Core只产出"[polit] <游戏时间> <类别> k=v"单行文本，这里原样写进LogPolit(PIE日志里搜"LogPolit")。
DEFINE_LOG_CATEGORY_STATIC(LogPolit, Log, All);

AForeverFrameworkActor::~AForeverFrameworkActor()
{
	// 先等异步寻路任务跑完才能delete map/populace(后台线程还持有它们的裸指针)。地形显示网格的后台计算在EndPlay里等：
	// 这里不能碰terrainFramework，析构时那个组件可能已经先被回收了。
	UForeverPopulaceFrameworkComponent::WaitForPendingPathfinding();
	delete skipStart;
	delete skipTarget;
	delete skipProfile;
	delete player;
	delete traffic;
	delete industry;
	delete polit; // 先于society：polit持有被society绑定的政策值
	delete society;
	delete story;
	delete populace;
	delete map;
}

void AForeverFrameworkActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 收尾即使这一局已经失败也得跑(RunAlways)；释放过程里再出异常只记日志，不能让它穿进引擎。
	CoreGuard::RunAlways(TEXT("AForeverFrameworkActor::EndPlay"), [this]() {
	// 同步释放各域(原因见头文件EndPlay声明处)。删除顺序互不影响内存安全，按创建的相反顺序只是保持直觉。

	// 先等异步寻路任务跑完;不能用"派发GameThread任务再等"的方式，EndPlay本身在GameThread上会死锁。
	UForeverPopulaceFrameworkComponent::WaitForPendingPathfinding();
	// 地形显示网格的后台计算同样在读map，也要在delete map之前等完：地形组件自己的EndPlay要到下面的Super::EndPlay里才被调到，那时map已经删了。
	if (terrainFramework) terrainFramework->WaitForPendingBuild();

	// 还开着的小游戏持有mod实例，先丢弃(Widget本身晚于这里销毁)。
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UPuzzleWidget* puzzleWidget = playerController->GetPuzzleWidget()) puzzleWidget->AbortPuzzle();
		// 手机打开过的App同样持有mod实例，不能等Widget自己晚于这里NativeDestruct，否则UnloadMods会看到存活的AppMod。
		if (UPhoneWidget* phoneWidget = playerController->GetPhoneWidget()) phoneWidget->Shutdown();
	}

	// 拆场景时Actor的EndPlay/销毁顺序不定：本Actor先释放了Core，之后玩家控制器才放开操控的市民(UnPossessed恢复感应盒碰撞)，
	// 会立刻触发房间/园区/建筑的重叠事件，去用已经释放的Room和脚本(Script::MatchEvent崩溃)。
	// 所以释放之前：剧情组件不再持有Story(之后的广播直接跳过)，玩家操控的Pawn关掉碰撞(之后不再产生重叠事件；
	// 关的这一下同步触发的"离开"事件里Core还在，剧情已经断开，不执行脚本)。
	if (storyFramework) storyFramework->Init(nullptr);
	if (APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0)) playerPawn->SetActorEnableCollision(false);

	delete player;
	player = nullptr;
	delete traffic;
	traffic = nullptr;
	delete industry;
	industry = nullptr;
	delete polit;
	polit = nullptr;
	delete society;
	society = nullptr;
	delete story;
	story = nullptr;
	delete populace;
	populace = nullptr;
	delete map;
	map = nullptr;

	// mod dll只在一局期间留在进程里：各域都销毁之后注销并卸载，回到菜单时进程里没有任何mod dll，
	// 菜单里可以随意添加/去掉/替换dll。下一局BeginPlay的RefreshMods按当时的配置重新加载。
	// 还有mod实例活着(=泄漏)的dll不会被卸载，Registry会打警告(LogForeverCore)，见AGENTS.md"mod dll的生命周期"。
	Script::ClearCache();
	Registry::Get().UnloadMods();
	// 本次读档还没成功走完就结束了(例如目标mod校验失败、恢复世界时抛异常)：旧世界已经卸载，
	// 把内存配置恢复成读档前的那套，免得起新局时沿用了失败存档的mod集合。这里不重载旧DLL。
	if (activeLoad.IsValid() && activeLoad->restoreConfigOnFailure) {
		SaveGame::RestoreConfig(activeLoad->previousConfig, false);
		activeLoad->restoreConfigOnFailure = false;
	}
	});
	CoreGuard::EndSession();

	Super::EndPlay(EndPlayReason);
}

void AForeverFrameworkActor::BeginPlay()
{
	Super::BeginPlay();

	// 新的一局：清掉上一局的失败标记，登记自己(出异常时CoreGuard靠它找到世界、切回菜单)。
	CoreGuard::BeginSession(this);
	CORE_GUARD_BEGIN("AForeverFrameworkActor::BeginPlay")

	UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor initialized with its framework components"));

	// UForeverAvatarSubsystem挂在GameInstance上跨局存活：每局开始丢掉上一局失败路径的记录，文件和mod后来可用就能重新加载。
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverAvatarSubsystem* avatars = gameInstance->GetSubsystem<UForeverAvatarSubsystem>()) avatars->ResetForNewGame();
	}

	// 已经进了一局(包括不经菜单直接打开World关卡)：命令行配置文件的自动开局作废(这种进程退出这一局时直接退出程序，不回菜单)。
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverModSubsystem* modSubsystem = gameInstance->GetSubsystem<UForeverModSubsystem>()) modSubsystem->ConsumeCommandLineStart();
	}

	// 先让玩家Controller初始化好(创建Widget、重置输入模式)：打包版里本BeginPlay先于Controller的
	// BeginPlay，而game_start广播里的start_puzzle/对话要用这些Widget，见
	// AForeverPlayerController::InitializeOnce。
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		playerController->InitializeOnce();
	}

	// 读档：旧世界及其mod DLL已经在切关时卸载完毕，这里才把存档的mod集合设成当前配置并校验。
	ApplyPendingLoad();

	// 不经菜单、直接在编辑器里PIE打开World关卡时，StartGame/ApplyPendingLoad都没有跑过；
	// 这里补挂一次。菜单开局已经挂过，读档在ApplyPendingLoad里已经挂过，重复调用是幂等的。
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverModSubsystem* modSubsystem = gameInstance->GetSubsystem<UForeverModSubsystem>()) {
			FString mountFailure;
			if (!modSubsystem->MountModContent(mountFailure)) {
				THROW_EXCEPTION(DataException, TCHAR_TO_UTF8(*mountFailure));
			}
		}
	}

	// 读档：各个域在各自的生成步骤里按存档恢复（所有存档段都是必须的）。mod集合已由ApplyPendingLoad设好。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor: loading %s - the world is restored from the save (sections missing from older saves are regenerated)."),
			*load->path);
	}

	// 世界生成拆成一串阶段由Tick每帧执行一个，阶段顺序即依赖顺序，见.md"分阶段生成"。
	BuildGenerationStages();
	CORE_GUARD_END
}

void AForeverFrameworkActor::BuildGenerationStages()
{
	const bool bLoading = FetchActiveLoad() != nullptr;
	// 新游戏：建Story和广播game_start("加载并执行主线剧情")放在"加载场景外壳"和"加载近处细节"之间，见RunGenerationStep。
	// 读档恢复脚本失败时EnsureStoryGenerated把bGameStartPending改成true，同样补这一格。
	bGameStartPending = !bLoading;
	auto add =[this](const TCHAR* label, TFunction<void()> run) {
		FGenerationStage stage;
		stage.label = FText::FromString(label);
		stage.run = MoveTemp(run);
		generationStages.Add(MoveTemp(stage));
	};

	add(TEXT("加载模组"), [this]() {
		// 每局开始按当前config补加载新mod dll并刷新启用表/参数表，见Source/Core/common/registry.md。
		Registry::Get().RefreshMods();
		// 上一局的Script已随EndPlay全部销毁：清掉.script解析缓存，这一局重新读盘(编辑器里改过的脚本不用重启就生效)。
		Script::ClearCache();
		// 新开局：mod的命名计数器从0开始(正常情况下dll每局重新加载、static本来就归零;因泄漏被留下的dll不会，所以显式清一遍)。
		// 读档由存档恢复计数器。
		if (!FetchActiveLoad()) SaveGame::ResetInstanceCounters();
		// 依赖不满足就尽早拒绝生成世界。
		ValidateMainStoryDependencies();
	});
	// 拍照(相机武器)第一次GPU回读要初始化资源，约0.5s卡顿；趁加载界面先偷偷截一张丢掉，见UForeverWeaponComponent::WarmUpScreenshot。
	add(TEXT("预热截屏"), []() { UForeverWeaponComponent::WarmUpScreenshot(); });
	add(TEXT("构建地形"), [this]() { BuildMapTerrain(); });
	add(TEXT("构建路网"), [this]() { BuildMapRoadnet(); });
	add(TEXT("构建园区"), [this]() { BuildMapZones(); });
	add(TEXT("构建建筑"), [this]() { BuildMapBuildings(); });
	add(TEXT("栽种植被"), [this]() { BuildMapVegetation(); });
	add(TEXT("布置路灯"), [this]() { BuildMapLamps(); });
	// 交通要在地形网格之前构建:instantiate线路(火车)铺轨要请求地形抬升/挖隧道洞(Map::ApplyTerrainFits/AddHatch)。
	add(TEXT("构建交通"), [this]() {
		EnsureTrafficGenerated();
		// 铁路线这时才铺好，桥下的植物要等它一起清。
		ClearPlantsUnderRoads();
	});
	// Core数据全部算完才统一生成UE网格(Roadnet要采样地形/水面，Zone/Building要用Roadnet产出的Lot)。
	add(TEXT("生成地形模型"), [this]() { GenerateTerrainMesh(); });
	add(TEXT("生成道路模型"), [this]() { GenerateRoadnetMesh(); });
	add(TEXT("生成园区模型"), [this]() { GenerateZoneMesh(); });
	add(TEXT("生成建筑模型"), [this]() { GenerateBuildingMesh(); });
	add(TEXT("生成门"), [this]() { GenerateDoorMesh(); });
	add(TEXT("生成绿化模型"), [this]() { GenerateGreenMesh(); });
	add(TEXT("生成植被模型"), [this]() { GenerateVegetationMesh(); });
	add(TEXT("生成路灯模型"), [this]() { GenerateLampMesh(); });
	add(TEXT("构建人口"), [this]() { EnsurePopulaceGenerated(); });
	add(TEXT("构建社会与产业"), [this]() {
		EnsureSocietyGenerated();
		EnsurePolitGenerated();
		EnsurePlayerGenerated();
		EnsureIndustryGenerated();
		EnsureAssetsGenerated();
	});
	// 读档：按存档恢复脚本状态，下一格恢复玩家操控要用它的结果。新游戏的剧情在"加载场景外壳"之后，见RunGenerationStep。
	if (bLoading) add(TEXT("恢复存档"), [this]() { EnsureStoryGenerated(); });
	add(bLoading ? TEXT("恢复载具与玩家") : TEXT("构建载具"), [this]() {
		if (trafficFramework) {
			trafficFramework->GenerateVehicles(map, traffic);
			trafficFramework->BuildRouteDebugMesh(traffic);
			trafficFramework->BuildTracks(traffic);
			trafficFramework->BuildPiers(map, traffic);
			trafficFramework->BuildStationSigns(map, traffic);
		}

		// 读档跳过了game_start(它本来会随机交给玩家一个市民)：按存档恢复玩家操控的市民/车辆。
		// 必须在GenerateVehicles之后——上车要用到车辆Actor。
		if (bScriptsRestored) {
			if (FForeverPendingLoad* load = FetchActiveLoad()) RestoreControlledPawn(*load);
		}
		// 地上的物品(房间里的、室外的)：开局和读档都只登记，实体由物品组件的Tick按玩家距离生成/销毁。
		if (assetFramework) assetFramework->RegisterGroundAssets();
	});
	// 建筑的自定义模型(AddDecoration，如Mohar整栋楼的成品模型)只在走近时才建，第一次要同步加载网格+材质+贴图，大模型会卡很久：
	// 这里先把全城建筑用到的自定义模型都加载好，见UForeverBuildingFrameworkComponent::WarmUpDecorations。
	add(TEXT("预热建筑"), [this]() {
		if (buildingFramework) buildingFramework->WarmUpDecorations();
	});
	// 物品/家具网格第一次用到要同步加载(编辑器里还要等网格编译)，走近商店时卡一下：这里先把所有已启用的物品mod、
	// 世界里现有的物品、房间家具和固定物品的网格加载好，物品各临时生成销毁一次，见UForeverAssetFrameworkComponent::WarmUpAssets。
	add(TEXT("预热物品"), [this]() {
		if (assetFramework) assetFramework->WarmUpAssets();
	});
	// 停车位车辆蓝图(拖网渔船等大模型)第一次生成要同步加载+建物理，实测卡2-3秒：这里先加载并临时生成销毁一次。
	add(TEXT("预热车辆"), [this]() {
		if (trafficFramework) trafficFramework->WarmVehicleClasses();
	});
	// 路口通行表(JunctionTraffic)是懒构建的，第一个市民开始走路(过横道时GateCrosswalk)才构建，实测卡2秒：这里先建好。
	add(TEXT("预热交通"), [this]() {
		if (trafficFramework) trafficFramework->GetJunctionTraffic();

		// 读档：世界重建完之后再用存档里的流状态覆盖，随机序列才从存档那一刻接着走。
		if (FForeverPendingLoad* load = FetchActiveLoad()) SaveGame::RestoreRandom(load->archive);
		// 本局实际用到的种子(没指定的是随机出来的)：想复现就把它写进config的--seed/顶层seed。
		for (const RandomRegistry::Entry& entry : RandomRegistry::Snapshot()) {
			UE_LOG(LogTemp, Log, TEXT("Random: %s seed=%llu"), UTF8_TO_TCHAR(entry.key.c_str()), entry.seed);
		}
		if (RandomRegistry::UnscopedDraws() > 0) {
			UE_LOG(LogTemp, Warning, TEXT("Random: 有 %llu 次GetRandom没有包在随机作用域里(不受种子控制)。"), RandomRegistry::UnscopedDraws());
		}
	});
	// 市民第一次生成要加载骨骼网格、编译资源；默认男女身体和scheduler/spawn_npc实际指定的avatar骨骼网格先加载好。
	add(TEXT("预热市民"), [this]() {
		if (UForeverAvatarSubsystem* avatars = GetGameInstance() ? GetGameInstance()->GetSubsystem<UForeverAvatarSubsystem>() : nullptr) {
			avatars->WarmUpCitizenBodies(populace);
		}
	});
	// M地图第一次打开要缓存全图地形颜色、按屏幕分辨率重画整张图并建贴图，原来打开时黑屏一会：这里先画一遍，见UMapWidget::WarmUp。
	add(TEXT("预热地图"), [this]() {
		if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
			if (UMapWidget* mapWidget = playerController->GetMapWidget()) mapWidget->WarmUp();
		}
	});
	// 天气的材质/贴图/音效虽然UpdateWeather第一次调用时才Ensure加载，但那是世界已经交给玩家之后；
	// 这里趁加载界面提前加载、建水位图/拍一次遮挡图，并让贴花和雨雪粒子渲染几帧，把第一次进入雨雪的卡顿提前吃掉。
	add(TEXT("预热天气"), [this]() {
		if (weatherFramework) weatherFramework->WarmUp();
	});
}

void AForeverFrameworkActor::RunGenerationStep()
{
	if (bInitialGenerationDone) return;

	// 生成阶段都走完了：加载场景外壳(等全城建筑外壳建完，IsShellSettled) → 加载并执行主线剧情(要广播game_start时才有：
	// 新游戏在这里建Story，再广播) → 加载近处细节(置bInitialGenerationDone，近处LOD从这时起才建，黑屏等IsLodSettled)。
	if (bWorldGenerated) {
		if (sceneStep == ESceneLoadStep::Shell) {
			if (buildingFramework && !buildingFramework->IsShellSettled()) return;
			// 地形碰撞在后台线程烘焙(和外壳一起进行)，烘焙完才往下走，免得世界解冻时脚下还没有地面。
			if (terrainFramework && !terrainFramework->IsCollisionReady()) return;
			if (!bGameStartPending) {
				BeginNearDetail();
				return;
			}
			sceneStep = ESceneLoadStep::Story;
			bStageLabelShown = true; // 这一帧刚换成"加载并执行主线剧情"的文字，下一帧执行
			return;
		}
		if (!bStageLabelShown) {
			bStageLabelShown = true;
			return;
		}
		bStageLabelShown = false;
		{
			ErrorScope stageScope(kErrorScopeStep, "加载并执行主线剧情");
			EnsureStoryGenerated(); // 读档恢复失败时Story已经在"恢复存档"里建好，这里直接返回
			StartOpeningStory();
		}
		BeginNearDetail();
		return;
	}

	// LoadMap刚结束的头几帧先空等：让黑屏和第0格进度先真正渲染出来。
	if (generationStartDelayFrames > 0) {
		generationStartDelayFrames--;
		return;
	}

	// 每个阶段占两帧：第一帧只是让"当前阶段名"(GetLoadProgress)被控件读到并画出来，第二帧才执行
	// 这个阶段——阶段本身会同步卡住主线程，不先画好文字，用户看到的就是上一格的文字卡很久。
	if (!bStageLabelShown) {
		bStageLabelShown = true;
		return;
	}
	bStageLabelShown = false;

	// 这一阶段里抛出的异常由Tick外面的CORE_GUARD接住：这一局结束，回菜单显示原因。这里只登记"当时在做哪个阶段"。
	{
		const std::string stageName = TCHAR_TO_UTF8(*generationStages[generationStageIndex].label.ToString());
		ErrorScope stageScope(kErrorScopeStep, stageName);
		generationStages[generationStageIndex].run();
	}

	generationStageIndex++;
	if (generationStageIndex >= generationStages.Num()) {
		// 玩家还是过渡用的DefaultPawn(没有任何人把控制权交给市民)时，把它从生成前的临时位置挪到
		// 地形上方的地图中心。
		if (APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0)) {
			if (ADefaultPawn* pawn = Cast<ADefaultPawn>(playerController->GetPawn())) {
				if (terrainFramework && terrainFramework->IsTerrainGenerated()) {
					pawn->SetActorLocation(terrainFramework->GetMapCenterWorldLocation());
				}
			}
		}
		bWorldGenerated = true;
		// "加载场景外壳"期间冻结世界(和占有市民时一样)：车辆物理不跑，外壳排空后由建筑组件解冻。
		if (buildingFramework) buildingFramework->RequestFreezeUntilLodSettled();
	}
}

void AForeverFrameworkActor::BeginNearDetail()
{
	sceneStep = ESceneLoadStep::Detail;
	// 整段生成流程结束：时钟/市民/物品/门……开始工作，建筑从这时起按玩家位置建近处LOD，黑屏等IsLodSettled才渐隐。
	bInitialGenerationDone = true;
	// 读档到这一步已经完整成功：之后回菜单不再需要恢复读档前的配置。mid-load异常仍会在EndPlay里恢复。
	if (activeLoad.IsValid()) activeLoad->restoreConfigOnFailure = false;
	// 读档：玩家在"恢复载具与玩家"里就已经回到存档位置，那次冻结在外壳排空时已经解开，这里重新冻结到近处细节建完。
	// 新游戏不另外冻结：剧情里占有市民时自己会冻结，而game_start打开的小游戏也把时间倍率置0，冻结解除时会被改回1。
	if (!bGameStartPending && buildingFramework) buildingFramework->RequestFreezeUntilLodSettled();
}

void AForeverFrameworkActor::GetLoadProgress(int32& outDone, int32& outTotal, FText& outLabel) const
{
	// 阶段还没登记(BeginPlay之前)返回total=0。
	// 生成阶段之后："加载场景外壳"、(要广播game_start时)"加载并执行主线剧情"、"加载近处细节"各一格。
	const int32 stageCount = generationStages.Num();
	const int32 tailCells = 2 + (bGameStartPending ? 1 : 0);
	outTotal = stageCount > 0 ? stageCount + tailCells : 0;
	if (stageCount == 0) {
		outDone = 0;
		outLabel = FText::GetEmpty();
		return;
	}
	if (!bWorldGenerated) {
		outDone = generationStageIndex;
		outLabel = generationStages[FMath::Min(generationStageIndex, stageCount - 1)].label;
		return;
	}
	if (sceneStep == ESceneLoadStep::Shell) {
		outDone = stageCount;
		outLabel = FText::FromString(TEXT("加载场景外壳"));
		return;
	}
	if (sceneStep == ESceneLoadStep::Story) {
		outDone = stageCount + 1;
		outLabel = FText::FromString(TEXT("加载并执行主线剧情"));
		return;
	}
	const bool bSettled = buildingFramework == nullptr || buildingFramework->IsLodSettled();
	outDone = bSettled ? outTotal : outTotal - 1;
	outLabel = FText::FromString(TEXT("加载近处细节"));
}

void AForeverFrameworkActor::ValidateMainStoryDependencies() {
	// Story screen里的脚本列表(config.json的story_scripts)；列表为空就是没有主线脚本，不用校验。
	// 这是兜底二次校验(编辑器直接PIE不经过菜单),更早的校验在ForeverConfigBridgeSubsystem::ValidateAndStartGame。
	std::vector<std::string> scripts = Config::GetStoryScripts();

	for (const std::string& scriptPath : scripts) {
		for (const std::string& id : Script::GetModDependences(scriptPath)) {
			if (!Registry::Get().CheckModRegistered(id)) {
				THROW_EXCEPTION(DataException, "Main story script depends on mod '" + id + "' which is not registered.\n");
			}
		}
	}
}

void AForeverFrameworkActor::ApplyChange(const Change* change, const ScriptContext& context) {
	if (!change) return;
	// 执行器在Core：condition/for_range/global_message/纯Core状态都由ScriptRuntime处理，只有需要UE效果的才回调回来。
	if (storyFramework && storyFramework->GetScriptRuntime()) {
		storyFramework->GetScriptRuntime()->ApplyChange(change, context);
		return;
	}
	// 一条脚本指令是一个"可以整体跳过"的操作：指令里的数据错误(表达式写错、名字找不到……)只跳过这一条并打警告，
	// 后面的指令照常执行；mod错误和内部错误不在这里接，往外抛给CoreGuard结束这一局。
	const std::string& changeType = change->GetType();
	ErrorReport report;
	if (!GuardData([&]() {
		ErrorScope changeScope(kErrorScopeScript, changeType);
		ApplyChangeUnguarded(change, context);
	}, report)) {
		UE_LOG(LogTemp, Warning, TEXT("脚本指令 %s 执行失败，已跳过：%s"), UTF8_TO_TCHAR(changeType.c_str()), UTF8_TO_TCHAR(report.ToLine().c_str()));
	}
}

void AForeverFrameworkActor::ApplyScriptEffectChange(const Change* change, const ScriptContext& context) {
	// 由ScriptRuntime的ScriptHost适配器回调：只执行需要UE的那一支，不再重复condition/for_range。
	ApplyChangeUnguarded(change, context);
}

void AForeverFrameworkActor::ApplyChangeUnguarded(const Change* change, const ScriptContext& context) {
	// 所有Change自己的condition：非空且求值为假就不执行。for_range的子change、分支选项的changes、
	// 里程碑的changes都走这个入口，所以这里统一判断一次。
	if (!change->GetCondition().empty() && !EvaluateExpressionBool(change->GetCondition(), context)) return;

	// 脚本给自己加/删选项($$self.name)：脚本记着它的所有者，直接作用在所有者上，不按名字去各个域查找。
	if (auto* addOption = ChangeCast<AddOptionChange>(change)) {
		if (ApplySelfOption(addOption->GetName(), addOption->GetOption(), true, context)) return;
	}
	else if (auto* removeOption = ChangeCast<RemoveOptionChange>(change)) {
		if (ApplySelfOption(removeOption->GetName(), removeOption->GetOption(), false, context)) return;
	}

	switch (change->GetKind()) {
	case ChangeKind::NPCNavigate: {
		auto* nav = static_cast<const NPCNavigateChange*>(change);
		// 按change自带的姓名/房间地址反查(NPCNavigateChange::destination是纯std::string，见change.h)。
		// mod生成的是现成的姓名/地址;脚本里写的可能是表达式($$self.name)——先按原样查，查不到再求值后查。
		Citizen* citizen = populace ? populace->FindCitizenByName(nav->GetName()) : nullptr;
		if (!citizen && populace) citizen = populace->FindCitizenByName(ToString(EvaluateExpression(nav->GetName(), context)));
		Room* dest = map ? map->LocateRoom(nav->GetDestination()) : nullptr;
		if (!dest && map) dest = map->LocateRoom(ToString(EvaluateExpression(nav->GetDestination(), context)));
		// 不是房间地址：试试绿化区地址("<路名> -1 <绿化名> <圆序号>"，没写序号=第一个圆)。
		Green* destGreen = nullptr;
		int destCircle = -1;
		if (!dest && map) {
			destGreen = map->LocateGreen(nav->GetDestination(), destCircle);
			if (!destGreen) destGreen = map->LocateGreen(ToString(EvaluateExpression(nav->GetDestination(), context)), destCircle);
			if (destGreen && destCircle < 0) destCircle = 0;
		}
		if (citizen && (dest || destGreen) && populaceFramework) {
			// speed：走路速度倍率表达式，省略=1.0，下限0。每次导航都重设，所以不写speed就回到基准速度。
			citizen->SetWalkSpeedScale(nav->GetSpeed().empty() ? 1.f
				: static_cast<float>(FMath::Max(0.0, ToDouble(EvaluateExpression(nav->GetSpeed(), context)))));
			if (dest) populaceFramework->RequestWalk(citizen, dest);
			else populaceFramework->RequestWalkToGreen(citizen, destGreen, destCircle);
		}
		return;
	}

	case ChangeKind::CitizenFlee: {
		auto* flee = static_cast<const CitizenFleeChange*>(change);
		// name/from都是市民姓名：先按原样查，查不到再当表达式求值后查(和npc_navigate一致)。
		auto findByName = [&](const std::string& text) -> Citizen* {
			Citizen* found = populace ? populace->FindCitizenByName(text) : nullptr;
			if (!found && populace && !text.empty()) found = populace->FindCitizenByName(ToString(EvaluateExpression(text, context)));
			return found;
		};
		Citizen* citizen = findByName(flee->GetName());
		Citizen* target = findByName(flee->GetFrom());
		if (citizen && populaceFramework) {
			populaceFramework->RequestFlee(citizen, target, (flee->GetFrom().empty() ? std::string() : ToString(EvaluateExpression(flee->GetFrom(), context))));
		}
		return;
	}

	case ChangeKind::AssignTask: {
		auto* assign = static_cast<const AssignTaskChange*>(change);
		// 组织派员工去某地(走路或开组织的车，单程)。只有组织脚本能发；字段都是表达式。一次尝试，派不出去给组织脚本发task_failed。
		Organization* organization = society ? society->FindOrganizationByScript(context.self) : nullptr;
		if (!organization || !populaceFramework) {
			UE_LOG(LogTemp, Warning, TEXT("assign_task: 只能由组织脚本发起。"));
			return;
		}
		const std::string task = assign->GetTask().empty() ? std::string() : ToString(EvaluateExpression(assign->GetTask(), context));
		const std::string destination = ToString(EvaluateExpression(assign->GetDestination(), context));
		// vehicles每一项各自按表达式求值，结果是载具category(空串=走路)。
		std::vector<std::string> vehicles;
		for (const std::string& item : assign->GetVehicles()) {
			vehicles.push_back(item.empty() ? std::string() : ToString(EvaluateExpression(item, context)));
		}
		const std::string worker = assign->GetWorker().empty() ? std::string() : ToString(EvaluateExpression(assign->GetWorker(), context));
		const double locateStart = FPlatformTime::Seconds();
		Room* dest = map ? map->LocateRoom(destination) : nullptr;
		const double assignStart = FPlatformTime::Seconds();
		if (!dest) {
			UE_LOG(LogTemp, Verbose, TEXT("assign_task: 找不到目的房间 %s"), UTF8_TO_TCHAR(destination.c_str()));
			return;
		}
		const float speed = assign->GetSpeed().empty() ? 1.f
			: static_cast<float>(FMath::Max(0.0, ToDouble(EvaluateExpression(assign->GetSpeed(), context))));
		populaceFramework->AssignTask(organization, task, dest, vehicles, worker, speed);
		const double assignEnd = FPlatformTime::Seconds();
		if (assignEnd - locateStart > 0.005) {
			UE_LOG(LogTemp, Warning, TEXT("assign_task: 单次耗时 %.1f ms (LocateRoom %.1f ms, AssignTask %.1f ms)"),
				(assignEnd - locateStart) * 1000.0, (assignStart - locateStart) * 1000.0, (assignEnd - assignStart) * 1000.0);
		}
		return;
	}

	case ChangeKind::PlaceHolder: {
		// 只是ScriptMod::FindLabel用来定位插入位置的锚点，执行时什么都不做——不能落到下面七个域，
		// 否则每次都会打"未实现"警告。
		return;
	}

	case ChangeKind::DebugPrint: {
		auto* debugPrint = static_cast<const DebugPrintChange*>(change);
		std::string text = ToString(EvaluateExpression(debugPrint->GetMessage(), context));
		if (GEngine) {
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Yellow, UTF8_TO_TCHAR(text.c_str()));
		}
		return;
	}

	case ChangeKind::ChangeControl: {
		auto* controlChange = static_cast<const ChangeControlChange*>(change);
		// 操控权切换逻辑在UForeverStoryFrameworkComponent::ApplyControlChange里。
		if (storyFramework) storyFramework->ApplyControlChange(controlChange, context);
		return;
	}

	case ChangeKind::StartPuzzle: {
		auto* startPuzzle = static_cast<const StartPuzzleChange*>(change);
		// Core不知道UMG Widget，见UForeverStoryFrameworkComponent::ApplyStartPuzzle。
		if (storyFramework) storyFramework->ApplyStartPuzzle(startPuzzle, context);
		return;
	}

	case ChangeKind::SendSms: {
		// 要记下执行它的脚本(回复送回去)，脚本键只有UE层能算，见UForeverStoryFrameworkComponent::ApplySendSms。
		if (storyFramework) storyFramework->ApplySendSms(static_cast<const SendSmsChange*>(change), context);
		return;
	}

	case ChangeKind::OpenShop: {
		// 弹商店界面也是UMG，同start_puzzle只能转发给UE层。
		if (storyFramework) storyFramework->ApplyOpenShop(context);
		return;
	}

	case ChangeKind::HireNpc: {
		if (society) Economy::ApplyHireNpc(*society, map, populace, player, *static_cast<const HireNpcChange*>(change), context);
		return;
	}

	case ChangeKind::TransferMoney: {
		// 要用到社会、地图、人口、玩家几个域，所以在这里拦截，执行全在Core。
		if (society) Economy::ApplyTransferMoney(*society, map, populace, player, *static_cast<const TransferMoneyChange*>(change), context);
		return;
	}

	case ChangeKind::PayWage: {
		auto* payWage = static_cast<const PayWageChange*>(change);
		if (storyFramework) storyFramework->ApplyPayWage(payWage, context);
		return;
	}

	case ChangeKind::SpawnActor: {
		auto* spawnActor = static_cast<const SpawnActorChange*>(change);
		if (storyFramework) storyFramework->ApplySpawnActor(spawnActor, context);
		return;
	}
	case ChangeKind::OpenWidget: {
		auto* openWidget = static_cast<const OpenWidgetChange*>(change);
		if (storyFramework) storyFramework->ApplyOpenWidget(openWidget, context);
		return;
	}
	case ChangeKind::CloseWidget: {
		auto* closeWidget = static_cast<const CloseWidgetChange*>(change);
		if (storyFramework) storyFramework->ApplyCloseWidget(closeWidget, context);
		return;
	}

	case ChangeKind::ForRange: {
		auto* forRange = static_cast<const ForRangeChange*>(change);
		// 子Change可能是任何类型(包括UE层的)，所以循环放在这个统一入口里递归。含两端，step省略为1；循环次数
		// 超过kMaxForRangeIterations截断并警告。子Change的condition每轮都按当前循环变量求值。
		constexpr int kMaxForRangeIterations = 1000;
		// 循环变量默认放进local($$local.<var>，只在循环体内可见、不留在脚本变量里、不进存档)；
		// 显式写"self.user.xxx"才写进脚本自己的变量池；self.下其它名字脚本不能写(FindWritableVariable警告)，整个循环不执行。
		std::string key = forRange->GetVar();
		const bool bSelfVar = key.rfind("self.", 0) == 0;
		Container* selfPool = nullptr;
		if (bSelfVar) {
			selfPool = FindWritableVariable(forRange->GetVar(), context, key, "for_range");
			if (!selfPool) return;
		}
		else if (key.rfind("local.", 0) == 0) key = key.substr(6);
		int from = ToInt(EvaluateExpression(forRange->GetFrom(), context));
		int to = ToInt(EvaluateExpression(forRange->GetTo(), context));
		int step = forRange->GetStep().empty() ? 1 : ToInt(EvaluateExpression(forRange->GetStep(), context));
		if (step == 0) step = 1;
		int iterations = 0;
		for (int value = from; step > 0 ? value <= to : value >= to; value += step) {
			if (++iterations > kMaxForRangeIterations) {
				UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor::ApplyChange: for_range exceeded %d iterations, truncated."), kMaxForRangeIterations);
				break;
			}
			// until：每轮开始、循环变量写好之后求值(能用到本轮的循环变量和上一轮子Change的结果)，为真就结束整个循环。
			// 本轮中途满足了条件，本轮剩下的子Change照常执行，要跳过就给它们写condition。
			if (bSelfVar) {
				selfPool->SetValue(key, ValueType(value));
				if (!forRange->GetUntil().empty() && EvaluateExpressionBool(forRange->GetUntil(), context)) break;
				for (const Change* child : forRange->GetChanges()) {
					if (child) ApplyChange(child, context);
				}
				continue;
			}
			LocalScope loopLocal{ context.localScope, key, ValueType(value) };
			ScriptContext childContext = context;
			childContext.localScope = &loopLocal;
			if (!forRange->GetUntil().empty() && EvaluateExpressionBool(forRange->GetUntil(), childContext)) break;
			for (const Change* child : forRange->GetChanges()) {
				if (child) ApplyChange(child, childContext);
			}
		}
		return;
	}

	case ChangeKind::GlobalMessage: {
		auto* globalMessage = static_cast<const GlobalMessageChange*>(change);
		// 求出消息文本，广播一个GlobalMessageEvent给所有挂了Script的东西，见
		// UForeverStoryFrameworkComponent::BroadcastGlobalMessage。
		if (storyFramework) {
			storyFramework->BroadcastGlobalMessage(ToString(EvaluateExpression(globalMessage->GetMessage(), context)), globalMessage->GetCategory());
		}
		return;
	}

	case ChangeKind::NPCTeleport: {
		auto* teleport = static_cast<const NPCTeleportChange*>(change);
		// name/destination都是表达式；destination是房间地址，和npc_navigate同一种写法。
		std::string name = ToString(EvaluateExpression(teleport->GetName(), context));
		std::string destination = ToString(EvaluateExpression(teleport->GetDestination(), context));
		Citizen* citizen = populace ? populace->FindCitizenByName(name) : nullptr;
		Room* dest = map ? map->LocateRoom(destination) : nullptr;
		// destination写"home"=这个市民的家(复活后回家用)。
		if (!dest && citizen && destination == "home") dest = citizen->GetRoom();
		if (!citizen || !dest) {
			UE_LOG(LogTemp, Warning, TEXT("npc_teleport: %s not found (name=\"%s\", destination=\"%s\")."),
				citizen ? TEXT("destination room") : TEXT("citizen"), UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(destination.c_str()));
			return;
		}
		if (populaceFramework) populaceFramework->TeleportCitizen(citizen, dest);
		return;
	}

	// 背包相关Change：需要场景里的Actor和事件分发，交给资产框架组件。
	case ChangeKind::PickAsset: {
		auto* pickAsset = static_cast<const PickAssetChange*>(change);
		if (assetFramework) assetFramework->ApplyPickAsset(pickAsset, context);
		return;
	}
	case ChangeKind::GrantAsset: {
		auto* grantAsset = static_cast<const GrantAssetChange*>(change);
		if (assetFramework) assetFramework->ApplyGrantAsset(grantAsset, context);
		return;
	}
	case ChangeKind::DeductAsset: {
		auto* deductAsset = static_cast<const DeductAssetChange*>(change);
		if (assetFramework) assetFramework->ApplyDeductAsset(deductAsset, context);
		return;
	}
	case ChangeKind::DropAsset: {
		auto* dropAsset = static_cast<const DropAssetChange*>(change);
		if (assetFramework) assetFramework->ApplyDropAsset(dropAsset, context);
		return;
	}
	case ChangeKind::SpawnEffect: {
		auto* spawnEffect = static_cast<const SpawnEffectChange*>(change);
		if (assetFramework) assetFramework->ApplySpawnEffect(spawnEffect, context);
		return;
	}
	case ChangeKind::SoundEffect: {
		auto* soundEffect = static_cast<const SoundEffectChange*>(change);
		if (assetFramework) assetFramework->ApplySoundEffect(soundEffect, context);
		return;
	}
	case ChangeKind::DestroyAsset: {
		auto* destroyAsset = static_cast<const DestroyAssetChange*>(change);
		if (assetFramework) assetFramework->ApplyDestroyAsset(destroyAsset, context);
		return;
	}
	case ChangeKind::SingleDamage: {
		auto* singleDamage = static_cast<const SingleDamageChange*>(change);
		if (assetFramework) assetFramework->ApplySingleDamage(singleDamage, context);
		return;
	}
	case ChangeKind::PlayerSleep: {
		// 玩家操控的市民睡觉。hour留空=按清醒度算要睡多久(Citizen::GetSleepHoursNeeded；清醒度还在80%以上时是0=不困，
		// 不睡，只提示一句)；给了hour就睡那么久(Core在清醒度掉到0时强制睡觉发的就是带hour的这一条，见WorldStep::TickPopulace)。
		// 睡的方式是跳时间；睡着期间清醒度不掉，醒来回满(Citizen::BeginSleep/WakeUp)。
		auto* playerSleep = static_cast<const PlayerSleepChange*>(change);
		Citizen* sleeper = GetControlledCitizen();
		if (!sleeper || !player || bTimeSkipping) return;
		const double hours = playerSleep->GetHour().empty()
			? sleeper->GetSleepHoursNeeded()
			: ToDouble(EvaluateExpression(playerSleep->GetHour(), context));
		if (hours <= 0.0) {
			if (GEngine) {
				GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow, FString::Printf(TEXT("现在还不困(清醒度%d%%，降到80%%以下才能睡)"),
					FMath::RoundToInt(sleeper->GetSleepiness() * 100.f)));
			}
			return;
		}
		const Time sleepStart = *player->GetTime();
		Time wakeTime = sleepStart;
		wakeTime.AddSeconds(FMath::RoundToInt(hours * 3600.0));
		// 先确认跳时间真的能开始(初始化完成、目标晚于现在)，再改睡眠状态和发事件；
		// 否则跳时间拒绝了，市民却已睡着，脚本也收到了PlayerSleepEvent。
		if (!BeginTimeSkip(wakeTime)) return;
		sleeper->BeginSleep(sleepStart, hours);
		// 睡下以后(跳时间已经开始)通知所有脚本：这时候脚本里再jump_time/player_sleep会被正在进行的跳时间拒掉，不会打乱这次睡眠。
		if (storyFramework) {
			PlayerSleepEvent sleepEvent(sleeper->GetName(), hours, wakeTime.Format("YYYY-MM-DD HH:mm:ss"));
			storyFramework->BroadcastToEveryone(sleepEvent);
		}
		return;
	}
	case ChangeKind::SatisfyService: {
		auto* satisfyService = static_cast<const SatisfyServiceChange*>(change);
		if (assetFramework) assetFramework->ApplySatisfyService(satisfyService, context);
		return;
	}
	case ChangeKind::GrantVehicle: {
		// Core生成车辆和资产；开局game_start在GenerateVehicles之后广播，新车要补登记进流式生成列表，否则永远不会出现。
		if (!traffic) return;
		VehicleAsset* granted = traffic->ApplyGrantVehicle(*static_cast<const GrantVehicleChange*>(change), context);
		if (granted && trafficFramework) trafficFramework->RegisterParkedVehicle(granted->GetVehicle());
		return;
	}
	case ChangeKind::AreaDamage: {
		auto* areaDamage = static_cast<const AreaDamageChange*>(change);
		if (assetFramework) assetFramework->ApplyAreaDamage(areaDamage, context);
		return;
	}

	case ChangeKind::NPCRevive: {
		auto* reviveNpc = static_cast<const NPCReviveChange*>(change);
		ApplyReviveNpc(reviveNpc, context);
		return;
	}
	case ChangeKind::RemoveNpc: {
		ApplyRemoveNpc(static_cast<const RemoveNpcChange*>(change), context);
		return;
	}
	case ChangeKind::TeleportPlayer: {
		ApplyTeleportPlayer(static_cast<const TeleportPlayerChange*>(change), context);
		return;
	}
	case ChangeKind::RequestGet: {
		// 脚本发请求：和mod用的是同一个RequestImplement(现场构造、只活这一次)，结果由Core写进脚本变量。
		// 不注入截屏回调，脚本发screen capture拿到503。
		RequestImplement requestImplement(map, populace, society, story, industry, traffic, player);
		Story::ApplyGetRequest(*static_cast<const RequestGetChange*>(change), context, requestImplement);
		return;
	}
	case ChangeKind::RequestPost: {
		RequestImplement requestImplement(map, populace, society, story, industry, traffic, player);
		Story::ApplyPostRequest(*static_cast<const RequestPostChange*>(change), context, requestImplement);
		return;
	}

	case ChangeKind::SpawnNpc: {
		auto* spawnNpc = static_cast<const SpawnNpcChange*>(change);
		ApplySpawnNpc(spawnNpc, context);
		return;
	}

	case ChangeKind::CreateTimer: {
		auto* createTimer = static_cast<const CreateTimerChange*>(change);
		// 计时器的归属要按脚本的稳定键记录(可能指向别的域的对象，见story.md"计时器")，需要全部域，
		// 交给StoryFramework处理。
		if (storyFramework) storyFramework->ApplyCreateTimer(createTimer, context);
		return;
	}

	case ChangeKind::JumpTime: {
		auto* jumpTime = static_cast<const JumpTimeChange*>(change);
		Time target;
		if (storyFramework && storyFramework->ResolveJumpTarget(jumpTime, context, target)) BeginTimeSkip(target);
		return;
	}

	case ChangeKind::RemoveTimer: {
		auto* removeTimer = static_cast<const RemoveTimerChange*>(change);
		if (storyFramework) storyFramework->ApplyRemoveTimer(removeTimer, context);
		return;
	}

	case ChangeKind::VehicleCommand: {
		auto* vehicleCommand = static_cast<const VehicleCommandChange*>(change);
		FString vehicleName = UTF8_TO_TCHAR(ToString(EvaluateExpression(vehicleCommand->GetVehicle(), context)).data());
		const std::string& command = vehicleCommand->GetCommand();
		if (!trafficFramework) return;
		if (command == "run") trafficFramework->StartVehicleLineRun(vehicleName);
		else if (command == "stop") trafficFramework->StopVehicleLineRun(vehicleName);
		else UE_LOG(LogTemp, Warning, TEXT("vehicle_command: unknown command %s"), UTF8_TO_TCHAR(command.c_str()));
		return;
	}

	case ChangeKind::VehicleNavigate: {
		auto* vehicleNavigate = static_cast<const VehicleNavigateChange*>(change);
		FString vehicleName = UTF8_TO_TCHAR(ToString(EvaluateExpression(vehicleNavigate->GetVehicle(), context)).data());
		// "random"是字面量，不是表达式；其余当表达式求值，求不出来就按原文当地址。
		std::string destination = vehicleNavigate->GetDestination();
		if (destination != "random") {
			std::string evaluated = ToString(EvaluateExpression(destination, context));
			if (!evaluated.empty()) destination = evaluated;
		}
		if (trafficFramework) trafficFramework->NavigateVehicle(vehicleName, UTF8_TO_TCHAR(destination.data()));
		return;
	}

	case ChangeKind::ShowRoute: {
		auto* showRoute = static_cast<const ShowRouteChange*>(change);
		if (trafficFramework) trafficFramework->ToggleRouteWatch(UTF8_TO_TCHAR(ToString(EvaluateExpression(showRoute->GetTarget(), context)).c_str()));
		return;
	}

	case ChangeKind::VisualizeNavigation: {
		auto* visualize = static_cast<const VisualizeNavigationChange*>(change);
		// 地址先按原文查，查不到再当表达式求值（和npc_navigate一致）。房间、绿化区、建筑、园区都行。
		// 只改Core的导航目标，交通组件照着规划(M地图/手机导航app同一条路)，见ForeverTrafficFrameworkComponent.md"玩家导航线"。
		auto locatable = [this](const std::string& address) {
			int circleIndex = -1;
			return map && !address.empty() && (map->LocateRoom(address) || map->LocateGreen(address, circleIndex)
				|| map->LocateBuilding(address) || map->LocateZone(address));
		};
		std::string address = visualize->GetAddress();
		if (!locatable(address)) address = ToString(EvaluateExpression(visualize->GetAddress(), context));
		if (!locatable(address)) {
			UE_LOG(LogTemp, Warning, TEXT("visualize_navigation: 找不到房间/绿化区/建筑/园区 %s"), UTF8_TO_TCHAR(visualize->GetAddress().c_str()));
			return;
		}
		if (player) player->SetNavigationTarget(address);
		if (trafficFramework) trafficFramework->SyncNavigationTarget();
		return;
	}

	case ChangeKind::EnterVehicle: {
		auto* enterVehicle = static_cast<const EnterVehicleChange*>(change);
		// Core不认识Actor/Controller，见UForeverStoryFrameworkComponent::ApplyEnterVehicle。
		if (storyFramework) storyFramework->ApplyEnterVehicle(enterVehicle, context);
		return;
	}

	// 搭乘/下车/强制下车同理，见UForeverStoryFrameworkComponent::ApplyBoardVehicle等。
	case ChangeKind::BoardVehicle: {
		auto* boardVehicle = static_cast<const BoardVehicleChange*>(change);
		if (storyFramework) storyFramework->ApplyBoardVehicle(boardVehicle, context);
		return;
	}
	case ChangeKind::LeaveVehicle: {
		auto* leaveVehicle = static_cast<const LeaveVehicleChange*>(change);
		if (storyFramework) storyFramework->ApplyLeaveVehicle(leaveVehicle, context);
		return;
	}
	case ChangeKind::ForceLeave: {
		auto* forceLeave = static_cast<const ForceLeaveChange*>(change);
		if (storyFramework) storyFramework->ApplyForceLeave(forceLeave, context);
		return;
	}
	default:
		break;
	}

	// 转发给七个域，谁认识就处理(同一种Change可以有多个域认识，如add_option)。都不认识才打"未实现"警告
	// (用UE_LOG，进Forever.log)。
	bool handled = false;
	if (map) handled |= map->ApplyChange(change, context);
	if (populace) handled |= populace->ApplyChange(change, context);
	if (society) handled |= society->ApplyChange(change, context);
	if (industry) handled |= industry->ApplyChange(change, context);
	if (traffic) handled |= traffic->ApplyChange(change, context);
	if (story) handled |= story->ApplyChange(change, context);
	if (player) handled |= player->ApplyChange(change, context);
	if (!handled) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor::ApplyChange: change type %s is not implemented yet."),
			UTF8_TO_TCHAR(change->GetType().c_str()));
	}

	// 交互选项变了：场景里对应的市民/车辆/门Actor刷新自己的选项快照(玩家站在旁边时连同屏幕上的
	// 选项列表一起换)，否则要等它下次被重新生成才看得到变化。
	if (auto* addOption = ChangeCast<AddOptionChange>(change)) {
		RefreshInteractOptions(ToString(EvaluateExpression(addOption->GetName(), context)), addOption->GetCategory());
	}
	else if (auto* removeOption = ChangeCast<RemoveOptionChange>(change)) {
		RefreshInteractOptions(ToString(EvaluateExpression(removeOption->GetName(), context)), removeOption->GetCategory());
	}
}

void AForeverFrameworkActor::ApplyReviveNpc(const NPCReviveChange* change, const ScriptContext& context) {
	if (!populace || !change) return;
	std::string name = ToString(EvaluateExpression(change->GetName(), context));
	Citizen* citizen = populace->FindCitizenByName(name);
	if (!citizen) {
		UE_LOG(LogTemp, Warning, TEXT("npc_revive: citizen \"%s\" not found."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	if (!citizen->IsDead()) {
		UE_LOG(LogTemp, Warning, TEXT("npc_revive: citizen \"%s\" is not dead, skipped."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	float health = -1.f;
	if (!change->GetHealth().empty()) {
		health = static_cast<float>(ToDouble(EvaluateExpression(change->GetHealth(), context)));
	}
	// 复活后没有房间也没有位置：要等npc_teleport(destination可写"home")把他放进某个房间才会出现。
	// Demography::Revive：被打死时已经结算过(没钱、没工作、移出了住户)，这里按规则重新入户、配偶改嫁的变回单身。
	if (map) Demography::Revive(*map, citizen, health);
	else citizen->Revive(health);
	// 地上的尸体撤掉，不然同一个人会在世界里出现两次。
	if (populaceFramework) populaceFramework->HandleCitizenRevived(citizen);
}

void AForeverFrameworkActor::ApplyRemoveNpc(const RemoveNpcChange* change, const ScriptContext& context) {
	if (!populace || !society || !map || !change) return;
	const std::string name = ToString(EvaluateExpression(change->GetName(), context));
	Citizen* citizen = populace->FindCitizenByName(name);
	if (!citizen) {
		UE_LOG(LogTemp, Warning, TEXT("remove_npc: citizen \"%s\" not found."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	if (citizen == GetPlayerCitizen()) {
		UE_LOG(LogTemp, Warning, TEXT("remove_npc: \"%s\" is the player's citizen, skipped."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	if (!citizen->IsActive()) {
		UE_LOG(LogTemp, Warning, TEXT("remove_npc: \"%s\" is already dead, departed or removed, skipped."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	// inherit(空=false)：真=财产按自然死亡的规则继承，假=按离城结算、钱带出城。要在动他之前求值。
	const bool inherit = !change->GetInherit().empty() && EvaluateExpressionBool(change->GetInherit(), context);
	// 先撤Actor、取消通勤和任务(和死亡/离城同一步，这时他的岗位还在，任务能把岗位脚本的task变量清掉)，再结算。
	if (populaceFramework) populaceFramework->HandleCitizenDeath(citizen);
	// 继承完名下什么都不剩，后面Remove里的离城结算就没有东西可结了。
	if (inherit) Demography::Bequeath(*map, *society, citizen);
	std::vector<Room*> rooms;
	for (const auto& [buildingName, building] : map->GetBuildings()) {
		if (!building) continue;
		for (Room* room : building->GetRooms()) rooms.push_back(room);
	}
	Emigration::Remove(*society, rooms, citizen, map, traffic);
	// Core只登记待删车，UE必须先拆掉仍持有Vehicle*的Actor/Controller，Core才能真正delete。
	if (trafficFramework) trafficFramework->HandlePendingVehicleRemovals();
	if (traffic) traffic->FlushPendingVehicleRemovals();
	UE_LOG(LogTemp, Log, TEXT("人口：%s 被移除(remove_npc)"), UTF8_TO_TCHAR(name.c_str()));
}

void AForeverFrameworkActor::ApplyTeleportPlayer(const TeleportPlayerChange* change, const ScriptContext& context) {
	if (!map || !change) return;
	const std::string destination = ToString(EvaluateExpression(change->GetDestination(), context));
	Room* room = map->LocateRoom(destination);
	if (!room) {
		UE_LOG(LogTemp, Warning, TEXT("teleport_player: room \"%s\" not found."), UTF8_TO_TCHAR(destination.c_str()));
		return;
	}
	if (deathFramework && deathFramework->IsPlayerDead()) {
		UE_LOG(LogTemp, Warning, TEXT("teleport_player: the player is dead, skipped."));
		return;
	}
	APlayerController* controller = UGameplayStatics::GetPlayerController(this, 0);
	if (!controller) return;
	// 开车/坐车中：先强制下车(不做遮挡判定，同force_leave)，再瞬移下车后的市民。
	if (trafficFramework && Cast<AVehicleElement>(controller->GetPawn())) {
		trafficFramework->ApplyLeaveVehicle(FString(), controller, /*bForce=*/true);
	}
	ACitizenElement* element = Cast<ACitizenElement>(controller->GetPawn());
	if (!element || !element->GetCitizen()) {
		UE_LOG(LogTemp, Warning, TEXT("teleport_player: the player is not controlling a citizen, skipped."));
		return;
	}
	element->TeleportToRoom(room);
	// 瞬移到远处：冻结世界等那边的建筑近处LOD建完(同change_control)，不然会先掉到没有细节的地面上。
	if (buildingFramework) buildingFramework->RequestFreezeUntilLodSettled();
}

Citizen* AForeverFrameworkActor::GetControlledCitizen() const {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (AVehicleElement* vehicle = Cast<AVehicleElement>(pawn)) pawn = vehicle->GetPreviousPawn().Get(); // 开车/坐车：藏起来的那个市民
	const ACitizenElement* element = Cast<ACitizenElement>(pawn);
	return element ? element->GetCitizen() : nullptr;
}

Citizen* AForeverFrameworkActor::GetPlayerCitizen() const {
	if (Citizen* controlled = GetControlledCitizen()) return controlled;
	// 死亡后继续游戏的跳时间期间尸体已经撤掉、还没复活(没有Pawn)：仍然是玩家的人，照样受保护。
	return deathFramework ? deathFramework->GetDeadCitizen() : nullptr;
}

void AForeverFrameworkActor::ApplySpawnNpc(const SpawnNpcChange* change, const ScriptContext& context) {
	if (!populace || !change) return;
	std::string name = ToString(EvaluateExpression(change->GetName(), context));
	std::string genderText = ToString(EvaluateExpression(change->GetGender(), context));
	std::string birthdayText = ToString(EvaluateExpression(change->GetBirthday(), context));

	if (populace->FindCitizenByName(name)) {
		UE_LOG(LogTemp, Warning, TEXT("spawn_npc: citizen \"%s\" already exists, skipped."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}

	// 基础属性(性别、生日、成年身高体重、avatar)：脚本里写了的用脚本的，没写(空)的用日程mod声明的，见Populace::SpawnCitizen。
	Populace::CitizenSpec spec;
	spec.name = name;
	// 性别：male/男是男性，female/女是女性，其它非空值按女性处理并警告(老工程是"不是male就是女性")。
	if (!genderText.empty()) {
		spec.hasGender = true;
		spec.gender = GENDER_FEMALE;
		if (genderText == "male" || genderText == "男") spec.gender = GENDER_MALE;
		else if (genderText != "female" && genderText != "女") {
			UE_LOG(LogTemp, Warning, TEXT("spawn_npc \"%s\": unknown gender \"%s\", treated as female."),
				UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(genderText.c_str()));
		}
	}
	// 生日：Time能识别的带日期写法(如"2000-08-31"、"2000年8月31日")；写了但解析不了就跳过。
	if (!birthdayText.empty()) {
		Time::TryParse(birthdayText, spec.birthday);
		if (!spec.birthday.IsValid()) {
			UE_LOG(LogTemp, Warning, TEXT("spawn_npc \"%s\": cannot parse birthday \"%s\", skipped."),
				UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(birthdayText.c_str()));
			return;
		}
	}
	// 成年身高(厘米)、体重(公斤)：数字表达式；空或不是正数=没指定。
	auto readPositive = [&](const std::string& expression) {
		double value = 0.0;
		const std::string text = ToString(EvaluateExpression(expression, context));
		return !text.empty() && TryParseDouble(text, value) && value > 0.0 ? static_cast<float>(value) : 0.f;
	};
	spec.height = readPositive(change->GetHeight());
	spec.weight = readPositive(change->GetWeight());
	spec.schedulerId = ToString(EvaluateExpression(change->GetScheduler(), context));
	// avatar：头像图片或骨骼网格，空=没指定，见Citizen::GetAvatar。
	spec.avatar = ToString(EvaluateExpression(change->GetAvatar(), context));
	Citizen* citizen = populace->SpawnCitizen(spec);
	if (!citizen) {
		UE_LOG(LogTemp, Warning, TEXT("spawn_npc \"%s\": not created (duplicate name, or no gender/birthday from the script or its scheduler mod)."), UTF8_TO_TCHAR(name.c_str()));
		return;
	}
	// 脚本spawn出来的是故事市民，走路必须每次都参与实例化。
	citizen->SetWalkInstantiateProbability(1.f);

	// simulation：是否参与社会模拟(空=false)。参与才求职；不参与就只由脚本安排：没有工作(除非hire_npc)、不领补助、
	// 不理财、不结婚、不自然死亡、不投票入党，住进home也不付房租、不买服务，见Core/populace/citizen.md。账户不论参不参与都开，被玩家操控时直接有钱用。
	const std::string simulationText = change->GetSimulation();
	const bool simulation = !simulationText.empty() && EvaluateExpressionBool(simulationText, context);
	citizen->SetInSimulation(simulation);
	if (society) {
		int64_t depositCents = -1;
		const std::string depositText = ToString(EvaluateExpression(change->GetDeposit(), context));
		if (!depositText.empty()) {
			double deposit = 0.0;
			if (TryParseDouble(depositText, deposit)) depositCents = static_cast<int64_t>(std::llround(deposit * 100.0));
		}
		Settlement::InitFunds(*society, citizen, depositCents);
	}

	// home是房间地址(和npc_navigate的destination同一种写法)，省略时没有住处也没有位置，要等
	// npc_teleport之类把他放到某个房间才会在场景里出现。exclusive(空=false)：先把那里的普通住户搬走，剧情角色不赶，
	// 所以几个剧情角色可以先后住进同一间。
	std::string homeText = ToString(EvaluateExpression(change->GetHome(), context));
	if (!homeText.empty() && map) {
		if (Room* home = map->LocateRoom(homeText)) {
			if (!change->GetExclusive().empty() && EvaluateExpressionBool(change->GetExclusive(), context)) {
				for (Citizen* evicted : map->EvictResidents(home, GetPlayerCitizen())) {
					UE_LOG(LogTemp, Log, TEXT("人口：%s 搬出 %s，新家 %s（被剧情角色 %s 独占）"), UTF8_TO_TCHAR(evicted->GetName().c_str()),
						UTF8_TO_TCHAR(homeText.c_str()), UTF8_TO_TCHAR(evicted->GetRoom()->GetAddress().c_str()), UTF8_TO_TCHAR(name.c_str()));
					if (populaceFramework) populaceFramework->TeleportCitizen(evicted, evicted->GetRoom());
				}
			}
			map->SettleCitizen(citizen, home);
		}
		else {
			UE_LOG(LogTemp, Warning, TEXT("spawn_npc \"%s\": home room \"%s\" not found."),
				UTF8_TO_TCHAR(name.c_str()), UTF8_TO_TCHAR(homeText.c_str()));
		}
	}

	if (simulation && society && player) society->RecruitCitizen(citizen, *player->GetTime());

	if (populaceFramework) populaceFramework->AddCitizen(citizen);
}

std::string AForeverFrameworkActor::DescribeLocation(const FVector& worldLocation) const {
	// 地图单位=1000个UE单位，和各Framework组件的WORLD_SCALE同一个值。
	constexpr float kWorldScale = 1000.f;

	// 房间/建筑/园区：用它们已经建好的触发盒反查——小球重叠查询，Trigger档案对所有通道都是Overlap。
	Room* room = nullptr;
	Building* building = nullptr;
	const std::string* zoneName = nullptr;
	TArray<FOverlapResult> overlaps;
	if (GetWorld()->OverlapMultiByChannel(overlaps, worldLocation, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(20.f))) {
		for (const FOverlapResult& overlap : overlaps) {
			UPrimitiveComponent* component = overlap.GetComponent();
			if (!component) continue;
			if (ABuildingElement* buildingElement = Cast<ABuildingElement>(component->GetOwner())) {
				if (!room) room = buildingElement->FindRoomOfBox(component);
				if (!building) building = buildingElement->FindBuildingOfBox(component);
			}
			else if (zoneFramework && !zoneName) {
				zoneName = zoneFramework->FindZoneNameOfBox(component);
			}
		}
	}
	if (room) {
		std::string address = room->GetAddress();
		if (!address.empty()) return address;
	}
	if (building) {
		std::string address = building->GetAddress();
		if (!address.empty()) return address;
	}
	// 绿化区：落在多边形里。连了路的给"圆地址"(落在某个活动圆里)或绿化区地址，没连路的返回绿化名。
	if (map) {
		const float gx = worldLocation.X / kWorldScale, gy = worldLocation.Y / kWorldScale;
		for (Green* green : map->GetGreens()) {
			if (!green || !PointInPolygon(green->GetPolygon(), gx, gy)) continue;
			const std::vector<Green::Circle>& circles = green->GetCircles();
			for (int i = 0; i < static_cast<int>(circles.size()); i++) {
				const float dx = gx - circles[i].x, dy = gy - circles[i].y;
				if (dx * dx + dy * dy > circles[i].r * circles[i].r) continue;
				std::string address = green->GetCircleAddress(i);
				if (!address.empty()) return address;
				break;
			}
			return green->GetAddress();
		}
	}
	if (zoneName && map) {
		if (Zone* zone = map->GetZone(*zoneName)) {
			std::string address = zone->GetAddress();
			if (!address.empty()) return address;
		}
	}

	// 地块(block=顶层Lot)：点是否落在地块的旋转矩形里(Quad的位置是中心，旋转是弧度)。
	if (map) {
		float x = worldLocation.X / kWorldScale, y = worldLocation.Y / kWorldScale;
		for (Lot* lot : map->GetLots()) {
			if (!lot) continue;
			float dx = x - lot->GetPosX(), dy = y - lot->GetPosY();
			float c = FMath::Cos(lot->GetRotation()), s = FMath::Sin(lot->GetRotation());
			float localX = dx * c + dy * s, localY = -dx * s + dy * c;
			if (FMath::Abs(localX) <= lot->GetSizeX() * 0.5f && FMath::Abs(localY) <= lot->GetSizeY() * 0.5f) {
				std::string address = lot->GetAddress();
				if (!address.empty()) return address;
				break;
			}
		}
	}

	FString coordinates = FString::Printf(TEXT("%.2f,%.2f,%.2f"),
		worldLocation.X / kWorldScale, worldLocation.Y / kWorldScale, worldLocation.Z / kWorldScale);
	return TCHAR_TO_UTF8(*coordinates);
}

bool AForeverFrameworkActor::ApplySelfOption(const std::string& nameExpression, const std::string& optionExpression, bool add,
	const ScriptContext& context) {
	// 只认字面的"$$self.name"(去掉空白)：其它写法(如$$self.occupant)指向的是别的对象，走按名字查找。
	std::string compact;
	for (char c : nameExpression) if (c != ' ' && c != '\t') compact += c;
	if (compact != "$$self.name") return false;
	Script* script = dynamic_cast<Script*>(context.self);
	if (!script || !script->GetOwner()) return false;

	const std::string option = ToString(EvaluateExpression(optionExpression, context));
	void* owner = script->GetOwner();
	switch (script->GetOwnerKind()) {
	case ScriptOwnerKind::Citizen: {
		Citizen* citizen = static_cast<Citizen*>(owner);
		if (add) citizen->AddOption(option); else citizen->RemoveOption(option);
		if (populaceFramework) {
			if (ACitizenElement* element = populaceFramework->FindActiveCitizen(citizen)) element->RefreshOptions();
		}
		return true;
	}
	case ScriptOwnerKind::Vehicle: {
		Vehicle* vehicle = static_cast<Vehicle*>(owner);
		if (add) vehicle->AddOption(option); else vehicle->RemoveOption(option);
		if (trafficFramework) {
			const FString vehicleName = UTF8_TO_TCHAR(vehicle->GetName().c_str());
			// 物理段的线路车两张表里都有，只刷一次。
			AVehicleElement* element = trafficFramework->FindVehicleElement(vehicleName);
			if (!element) element = trafficFramework->FindRouteElement(vehicleName);
			if (element) element->RefreshOptions();
		}
		return true;
	}
	case ScriptOwnerKind::Door: {
		Door* door = static_cast<Door*>(owner);
		if (add) door->AddOption(option); else door->RemoveOption(option);
		if (ADoorElement* element = ADoorElement::FindForDoor(door)) element->RefreshOptions();
		return true;
	}
	case ScriptOwnerKind::ElevatorCabin: {
		ElevatorCabin* cabin = static_cast<ElevatorCabin*>(owner);
		if (add) cabin->AddOption(option); else cabin->RemoveOption(option);
		if (ABuildingElement* element = ABuildingElement::FindForBuilding(cabin->GetBuilding())) element->RefreshElevatorCabinOptions(cabin);
		return true;
	}
	case ScriptOwnerKind::ElevatorFront: {
		ElevatorFront* front = static_cast<ElevatorFront*>(owner);
		if (add) front->AddOption(option); else front->RemoveOption(option);
		if (ABuildingElement* element = ABuildingElement::FindForBuilding(front->GetBuilding())) element->RefreshElevatorFrontOptions(front);
		return true;
	}
	case ScriptOwnerKind::Asset: {
		Asset* asset = static_cast<Asset*>(owner);
		if (add) asset->AddOption(option); else asset->RemoveOption(option);
		if (assetFramework) {
			if (AAssetElement* element = assetFramework->FindElementByName(UTF8_TO_TCHAR(asset->GetName().c_str()))) element->RefreshOptions();
		}
		return true;
	}
	default:
		return false; // 组织/岗位脚本没有交互选项，按旧路径处理(找不到就静默忽略)
	}
}

void AForeverFrameworkActor::RefreshInteractOptions(const std::string& name, const std::string& category) {
	if (name.empty()) return;
	// category为空=不知道是哪一类，全试；否则只刷新那一类。
	const bool all = category.empty();
	if ((all || category == "citizen") && populace && populaceFramework) {
		if (Citizen* citizen = populace->FindCitizenByName(name)) {
			if (ACitizenElement* element = populaceFramework->FindActiveCitizen(citizen)) element->RefreshOptions();
		}
	}
	if ((all || category == "vehicle") && trafficFramework) {
		AVehicleElement* element = trafficFramework->FindVehicleElement(UTF8_TO_TCHAR(name.c_str()));
		if (!element) element = trafficFramework->FindRouteElement(UTF8_TO_TCHAR(name.c_str()));
		if (element) element->RefreshOptions();
	}
	if ((all || category == "asset") && assetFramework) {
		if (AAssetElement* element = assetFramework->FindElementByName(UTF8_TO_TCHAR(name.c_str()))) element->RefreshOptions();
	}
	if (map) {
		if (all || category == "door") {
			if (Door* door = map->FindDoorByName(name)) {
				if (ADoorElement* element = ADoorElement::FindForDoor(door)) element->RefreshOptions();
			}
		}
		if (all || category == "elevator") {
			if (ElevatorCabin* cabin = map->FindElevatorCabinByName(name)) {
				if (ABuildingElement* element = ABuildingElement::FindForBuilding(cabin->GetBuilding())) element->RefreshElevatorCabinOptions(cabin);
			}
			else if (ElevatorFront* front = map->FindElevatorFrontByName(name)) {
				if (ABuildingElement* element = ABuildingElement::FindForBuilding(front->GetBuilding())) element->RefreshElevatorFrontOptions(front);
			}
		}
	}
}

void AForeverFrameworkActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	CORE_GUARD_BEGIN("AForeverFrameworkActor::Tick")

	// 世界还在一阶段一阶段地生成：驱动生成，且不推进游戏时钟/调度——此时domain对象只有一部分存在，
	// 开局当天的"第一帧强制跨天"也必须等story建好之后才能触发。
	if (!bInitialGenerationDone) {
		RunGenerationStep();
		return;
	}

	// 防御性判空。
	if (!player) return;

	// 跳时间中：常规的时钟推进/Core Tick整体让位给跳时间循环(黑屏完全盖住之后才开始，免得看见世界突变)。
	if (bTimeSkipping) {
		UGameInstance* gameInstance = GetGameInstance();
		UFadeSubsystem* fade = gameInstance ? gameInstance->GetSubsystem<UFadeSubsystem>() : nullptr;
		if (!bSkipFade || (fade && fade->IsHeldBlack())) RunTimeSkipBudget();
		return;
	}

	player->Tick(DeltaTime);
	// 时钟刚推进过：同步写进系统变量system.time.*，见UpdateSystemTime。
	if (storyFramework) storyFramework->UpdateSystemTime();
	// 当前操控的市民(手机短信的"我"、system.player.name)。
	if (storyFramework) {
		const Citizen* playerCitizen = GetPlayerCitizen();
		storyFramework->UpdatePlayerName(playerCitizen ? playerCitizen->GetName() : std::string());
		// system.player.address/vehicle：所在房间地址(驾驶时是车所在的房间，房间盒只认玩家Pawn)、Possess的载具(驾驶的Vehicle/Plane/Boat、搭乘的公交物理段或线路载具)。
		Room* currentRoom = player->GetCurrentRoom();
		const Vehicle* currentVehicle = nullptr;
		APawn* playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
		if (const AVehicleElement* vehicleElement = Cast<AVehicleElement>(playerPawn)) currentVehicle = vehicleElement->GetVehicle();
		const FVector pawnLocation = playerPawn ? playerPawn->GetActorLocation() : FVector::ZeroVector;
		storyFramework->UpdatePlayerLocation(currentRoom ? currentRoom->GetAddress() : std::string(),
			currentVehicle ? currentVehicle->GetName() : std::string(), playerPawn ? &pawnLocation : nullptr);
	}

	// 固定key(不是-1)让每帧原地刷新同一行;显示1秒避免偶尔跳帧闪烁。
	if (GEngine) {
		GEngine->AddOnScreenDebugMessage(/*Key=*/9000, /*TimeToDisplay=*/1.f, FColor::White,
			FString::Printf(TEXT("游戏时间: %s"), UTF8_TO_TCHAR(player->GetTime()->ToString(true, true).c_str())));
	}

	// 纬度是全局设置(change/请求/主线脚本都能改)，每帧读，日月星按它走真实轨迹。
	const double latitude = player->GetSettings().GetDouble(GlobalSettings::kLatitude, 30.0);
	if (skyFramework) skyFramework->UpdateSky(*player->GetTime(), static_cast<float>(latitude));

	// 天气:先把"变了"广播成weather_change事件，再翻译成表现。必须在UpdateWind之前，风的倍数由它写入。
	if (player->GetWeather().ConsumeChanged() && storyFramework) {
		storyFramework->BroadcastWeatherChange(player->GetWeather().GetName(), player->GetWeather().GetIntensity());
	}
	if (weatherFramework) weatherFramework->UpdateWeather(DeltaTime, player->GetWeather(), player->GetWind());
	if (vegetationFramework) {
		vegetationFramework->UpdateWind(DeltaTime);
		vegetationFramework->UpdateTreeShadows(DeltaTime);
	}
	// 路灯昼夜开关：只在亮度目标变化时才推给各盏灯。白天但天很暗(云很厚、下大雨大雪)时和夜里一样开灯，房间灯同理。
	const bool darkWeather = weatherFramework && weatherFramework->IsDarkWeather();
	if (lampFramework) lampFramework->UpdateLamps(*player->GetTime(), latitude, darkWeather, DeltaTime);
	if (roomLightFramework) roomLightFramework->UpdateRoomLights(map, *player->GetTime(), latitude, darkWeather, GetPlayerCitizen(), player->GetCurrentRoom(), DeltaTime);

	// Job/Organization各自独立的DailyPlan/ExecNode调度(见populace.md/society.md"两套独立timer")。
	// Change*的所有权在产出它们的JobMod/OrganizationMod上，这里只读使用。
	// 新开局的第一帧强制当成跨天，读档的局不强制，见.h里bIsFirstTick。
	bool crossedDay = (bIsFirstTick && !FetchActiveLoad()) || player->CrossDay();
	bIsFirstTick = false;

	StepWorld(crossedDay);
	// 这一帧新建的脚本(迁入/出生的市民、扩招的岗位、新分配的载具……)补发game_start。
	if (storyFramework) storyFramework->StartPendingScripts();

	// 到时的计时器给各自的归属脚本发time_up。
	if (storyFramework) storyFramework->FireExpiredTimers(DeltaTime);

	// 这一帧新发的短信(脚本send_sms、玩家在手机里回复)：发receive_sms或给玩家提示，见Core/player/sms.md。
	if (storyFramework) storyFramework->DeliverSms(GetPlayerCitizen());

	// destroy_asset登记的资产在这里才真正销毁：此刻没有脚本在执行，不会删掉正在用的context.self。
	if (assetFramework) assetFramework->FlushPendingDestroy();
	CORE_GUARD_END
}

WorldStepHooks AForeverFrameworkActor::MakeStepHooks()
{
	WorldStepHooks hooks;
	hooks.profile = bTimeSkipping ? skipProfile : nullptr;
	hooks.onCitizenChanges = [this](Citizen* citizen, const std::vector<Change*>& changes) {
		const double begin = bTimeSkipping ? FPlatformTime::Seconds() : 0.0;
		ScriptContext context;
		if (citizen->GetJob()) context.self = citizen->GetJob()->GetScript();
		context.system = story ? story->GetSystemScript() : nullptr;
		context.global = story ? story->GetGlobalScript() : nullptr;
		for (Change* change : changes) {
			ApplyChange(change, context);
		}
		if (bTimeSkipping) {
			skipChangeSeconds += FPlatformTime::Seconds() - begin;
			skipChanges += static_cast<int32>(changes.size());
		}
	};
	hooks.onOrganizationChanges = [this](Organization* organization, const std::vector<Change*>& changes) {
		const double begin = bTimeSkipping ? FPlatformTime::Seconds() : 0.0;
		ScriptContext context;
		if (organization) context.self = organization->GetScript();
		context.system = story ? story->GetSystemScript() : nullptr;
		context.global = story ? story->GetGlobalScript() : nullptr;
		for (Change* change : changes) {
			ApplyChange(change, context);
		}
		if (bTimeSkipping) {
			skipChangeSeconds += FPlatformTime::Seconds() - begin;
			skipChanges += static_cast<int32>(changes.size());
		}
	};
	hooks.controlledCitizen = GetControlledCitizen();
	hooks.protectedCitizen = GetPlayerCitizen();
	// 本月整户离城的市民：移除他们在场景里的Actor。
	hooks.onDeparted = [this](Citizen* departed) {
		if (!departed) return;
		UE_LOG(LogTemp, Log, TEXT("人口：%s 离城"), UTF8_TO_TCHAR(departed->GetName().c_str()));
		if (populaceFramework) populaceFramework->HandleCitizenDeath(departed);
		// Economy::Monthly已在Core登记该市民名下的待删车；先拆场景，WorldStep在全部回调后统一delete。
		if (trafficFramework) trafficFramework->HandlePendingVehicleRemovals();
	};
	// 城外迁入的新市民：登记给人口组件，之后按距离流式生成Actor。
	hooks.onImmigrated = [this](Citizen* immigrant) {
		if (!immigrant) return;
		UE_LOG(LogTemp, Log, TEXT("人口：%s 迁入 %s"), UTF8_TO_TCHAR(immigrant->GetName().c_str()),
			immigrant->GetRoom() ? UTF8_TO_TCHAR(immigrant->GetRoom()->GetAddress().c_str()) : TEXT("(没有住处)"));
		if (populaceFramework) populaceFramework->AddCitizen(immigrant);
	};
	// 当天的人口推进(纯Core算完)：死者撤掉Actor，新生儿登记进流式生成，搬家的人把Actor瞬移到新家。只写日志，不发脚本事件。
	hooks.onDemography = [this](const DemographyReport& demography) {
		auto nameOf = [](const Citizen* citizen) { return citizen ? FString(UTF8_TO_TCHAR(citizen->GetName().c_str())) : FString(TEXT("(无)")); };
		auto addressOf = [](const Room* room) { return room ? FString(UTF8_TO_TCHAR(room->GetAddress().c_str())) : FString(TEXT("(没有住处)")); };
		for (const DemographyReport::Death& death : demography.deaths) {
			FString heirs;
			for (const Citizen* heir : death.heirs) heirs += (heirs.IsEmpty() ? TEXT("") : TEXT("、")) + nameOf(heir);
			UE_LOG(LogTemp, Log, TEXT("人口：%s 自然死亡（%d岁），遗产给 %s"), *nameOf(death.citizen), death.age,
				heirs.IsEmpty() ? TEXT("政府") : *heirs);
			if (populaceFramework) populaceFramework->HandleCitizenDeath(death.citizen);
		}
		for (const DemographyReport::Birth& birth : demography.births) {
			UE_LOG(LogTemp, Log, TEXT("人口：%s 出生于 %s（母亲 %s，父亲 %s）"), *nameOf(birth.child),
				*addressOf(birth.child ? birth.child->GetRoom() : nullptr), *nameOf(birth.mother), *nameOf(birth.father));
			if (populaceFramework) populaceFramework->AddCitizen(birth.child);
		}
		for (const auto& [a, b] : demography.marriages) {
			UE_LOG(LogTemp, Log, TEXT("人口：%s 和 %s 结婚"), *nameOf(a), *nameOf(b));
		}
		for (const DemographyReport::Move& move : demography.moves) {
			UE_LOG(LogTemp, Log, TEXT("人口：%s 从 %s 搬到 %s（%s）"), *nameOf(move.citizen), *addressOf(move.from), *addressOf(move.to),
				move.reason == DemographyReport::MoveReason::Marriage ? TEXT("婚后同居") : TEXT("成年搬出"));
			if (populaceFramework) populaceFramework->TeleportCitizen(move.citizen, move.to);
		}
	};
	// 线路车停稳/离站：Core只产出事件队列，转发给载具自己的script(脚本据此控制上下车选项)。
	hooks.onTrafficTicked = [this]() {
		if (!storyFramework || !traffic) return;
		for (const Route::StopEvent& stopEvent : traffic->ConsumeStopEvents()) {
			if (!stopEvent.vehicle || !stopEvent.station) continue;
			if (stopEvent.entering) {
				EnterStopEvent event(stopEvent.station->GetName());
				storyFramework->BroadcastToVehicle(event, stopEvent.vehicle);
			}
			else {
				LeaveStopEvent event(stopEvent.station->GetName());
				storyFramework->BroadcastToVehicle(event, stopEvent.vehicle);
			}
		}
		// 没人开的有轨载具(玩家开出来又丢下的火车)挡住线路车满2游戏小时，Core已经把它送回车位：给玩家操控的市民发条短信。
		for (const Route::RailDispatch& dispatch : traffic->ConsumeRailDispatches()) {
			const Citizen* controlled = GetControlledCitizen();
			if (!dispatch.vehicle || !controlled || !player || !player->GetTime()) continue;
			const std::string where = dispatch.station ? dispatch.station->GetDisplayName() : std::string("车站");
			const std::string content = "你停在轨道上的" + dispatch.vehicle->GetDisplayName() + "挡住线路列车已经两个小时，调度已经把它送回" + where + "的存车线。";
			player->GetSms().Send("铁路调度", controlled->GetName(), content, {}, "", "", *player->GetTime());
		}
	};
	// 党代会开始/结束：Core只产出通知队列，转发给每个党员自己的脚本(玩家操控的市民不被自动安排)。
	hooks.onPoliticsTicked = [this]() {
		if (!polit) return;
		const Citizen* controlled = GetControlledCitizen();
		for (const MeetingNotice& notice : polit->ConsumeMeetingNotices()) {
			if (!storyFramework) continue;
			for (Citizen* member : notice.members) {
				if (!member || member == controlled) continue;
				storyFramework->BroadcastMeeting(member, notice.start, notice.party, notice.address);
			}
		}
		// 党首当选/卸任(在党代会结束通知之后)：发给主线剧情脚本和这个人自己的Scheduler脚本。
		for (const LeaderNotice& notice : polit->ConsumeLeaderNotices()) {
			if (!storyFramework || !notice.citizen) continue;
			PartyLeaderEvent event(notice.elected, notice.party, notice.citizen->GetName(), notice.partyName, notice.reason,
				notice.other ? notice.other->GetName() : std::string());
			storyFramework->BroadcastPartyLeader(event, notice.citizen, controlled);
		}
	};
	return hooks;
}

WorldDomains AForeverFrameworkActor::MakeWorldDomains() const
{
	WorldDomains domains;
	domains.map = map;
	domains.populace = populace;
	domains.society = society;
	domains.industry = industry;
	domains.traffic = traffic;
	domains.story = story;
	domains.player = player;
	domains.polit = polit;
	return domains;
}

void AForeverFrameworkActor::TickPopulaceDomain(bool crossedDay, RequestImplement& requestImplement) {
	WorldStep::TickPopulace(MakeWorldDomains(), crossedDay, requestImplement, MakeStepHooks());
}

void AForeverFrameworkActor::TickSocietyDomain(bool crossedDay, RequestImplement& requestImplement) {
	WorldStep::TickSociety(MakeWorldDomains(), crossedDay, requestImplement, MakeStepHooks());
}

void AForeverFrameworkActor::StepWorld(bool crossedDay)
{
	// 各Core域按固定顺序推进一步(Player已经推进了全局时钟)：和自动化测试共用同一份实现，见Core/common/step.md。
	bool economyRan = false;
	WorldStepHooks hooks = MakeStepHooks();
	int32 immigrated = 0;
	auto onImmigrated = hooks.onImmigrated;
	hooks.onImmigrated = [&immigrated, onImmigrated](Citizen* immigrant) {
		immigrated++;
		if (onImmigrated) onImmigrated(immigrant);
	};
	DemographyReport demography;
	const DailyReport economyReport = WorldStep::Step(MakeWorldDomains(), crossedDay, hooks, &economyRan, &demography);
	if (!economyRan) return;
	// 人口变化的每日汇总(逐人明细在MakeStepHooks的回调里)。
	UE_LOG(LogTemp, Log, TEXT("人口（日汇总）：出生 %d，自然死亡 %d，结婚 %d 对，搬家 %d 人次，迁入 %d，离城 %d"),
		static_cast<int32>(demography.births.size()), static_cast<int32>(demography.deaths.size()),
		static_cast<int32>(demography.marriages.size()), static_cast<int32>(demography.moves.size()),
		immigrated, static_cast<int32>(economyReport.departed.size()));
	// 全系统资金总和必须始终为0。
	if (society && society->GetLedger().Total() != 0) {
		UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: ledger total is %lld, expected 0."),
			static_cast<int64>(society->GetLedger().Total()));
	}
}

namespace {
	// 跳时间每帧最多花的墙钟时间(秒)：剩下的留给渲染，进度条才能刷新。
	constexpr double kTimeSkipFrameBudgetSeconds = 0.008;
	// 排空到期项的批数上限和测试共用。
	constexpr int kTimeSkipMaxDrainRounds = WorldStep::kTimeSkipMaxDrainRounds;
}

bool AForeverFrameworkActor::BeginTimeSkip(const Time& target, TFunction<void()> onFinished)
{
	if (bTimeSkipping || !player || !bInitialGenerationDone) return false;
	const double total = player->GetTime()->DifferenceInSeconds(target);
	if (total <= 0.0) return false;

	skipFinished = MoveTemp(onFinished);
	delete skipProfile;
	skipProfile = new WorldStepProfile();
	skipBeginWall = FPlatformTime::Seconds();
	skipFirstWorkWall = skipWorkSeconds = 0.0;
	skipStepWorldSeconds = skipTripsSeconds = skipDrainSeconds = skipTimerSeconds = skipChangeSeconds = 0.0;
	skipFrames = skipChanges = 0;
	skipStart = new Time(*player->GetTime());
	skipTarget = new Time(target);
	skipTotalSeconds = total;
	skipDoneSeconds = 0.0;
	bTimeSkipping = true;

	// 跳时间开始时清掉所有前景/背景对话(睡觉、jump_time、强制睡觉、死亡复活都走这里)：内容在对话历史里能查到。
	// 跳的过程中新触发的对话照常排队，跳完播。见ForeverStoryFrameworkComponent.md"跳时间清空对话"。
	if (storyFramework) storyFramework->ClearDialogsForTimeSkip();

	// 在途的行走/开车转成虚拟时钟上的"腿"，按游戏时间推算位置并触发到达；跳期间新的导航也一样。
	if (trafficFramework) trafficFramework->BeginTimeSkip();
	if (populaceFramework) populaceFramework->BeginTimeSkip();

	// 锁住移动/视角输入，黑屏渐变完成后才开始推进。
	if (APlayerController* playerController = UGameplayStatics::GetPlayerController(this, 0)) {
		playerController->SetCinematicMode(true, false, false, true, true);
	}
	UGameInstance* gameInstance = GetGameInstance();
	UFadeSubsystem* fade = gameInstance ? gameInstance->GetSubsystem<UFadeSubsystem>() : nullptr;
	bSkipFade = fade && fade->BeginHoldBlack();
	return true;
}

bool AForeverFrameworkActor::GetTimeSkipProgress(float& outFraction, FText& outLabel) const
{
	if (!bTimeSkipping) return false;
	outFraction = skipTotalSeconds > 0.0 ? static_cast<float>(FMath::Clamp(skipDoneSeconds / skipTotalSeconds, 0.0, 1.0)) : 1.f;
	outLabel = FText::FromString(TEXT("正在跳过时间"));
	return true;
}

void AForeverFrameworkActor::RunTimeSkipBudget()
{
	const double frameBegin = FPlatformTime::Seconds();
	const double deadline = frameBegin + kTimeSkipFrameBudgetSeconds;
	if (skipFirstWorkWall <= 0.0) skipFirstWorkWall = frameBegin;
	skipFrames++;
	while (true) {
		if (*player->GetTime() >= *skipTarget) {
			skipWorkSeconds += FPlatformTime::Seconds() - frameBegin;
			FinishTimeSkip();
			return;
		}

		// 下一站(1小时后、下一个0点、目标里最早的)，和测试共用Core的同一份，见Core/common/step.md。
		const Time next = WorldStep::NextTimeSkipStop(*player->GetTime(), *skipTarget);

		const double stepSeconds = player->GetTime()->DifferenceInSeconds(next);
		player->SetTime(next);                       // SetTime记下旧的日，CrossDay()据此判断这一步是否跨了0点
		const bool crossedDay = player->CrossDay();
		player->TickWeather(static_cast<long long>(stepSeconds * 1000.0), next,
			player->GetSettings().GetDouble(GlobalSettings::kLatitude, 30.0));

		if (storyFramework) storyFramework->UpdateSystemTime();
		if (player->GetWeather().ConsumeChanged() && storyFramework) {
			storyFramework->BroadcastWeatherChange(player->GetWeather().GetName(), player->GetWeather().GetIntensity());
		}

		double phaseBegin = FPlatformTime::Seconds();
		StepWorld(crossedDay);
		// 这一步新建的脚本补发game_start(跳时间期间也要，否则新岗位的上下班计时器要等跳完才建)。
		if (storyFramework) storyFramework->StartPendingScripts();
		double phaseEnd = FPlatformTime::Seconds();
		skipStepWorldSeconds += phaseEnd - phaseBegin;

		// 在途的行程腿(步行/开车)按这一步的游戏时长推进，走完的触发真正的到达(npc_arrive/vehicle_arrive)并接着下一条腿。
		phaseBegin = phaseEnd;
		AdvanceTripsForTimeSkip(stepSeconds);
		phaseEnd = FPlatformTime::Seconds();
		skipTripsSeconds += phaseEnd - phaseBegin;

		// Job/Scheduler/组织的到期项每次Tick有条数上限：同一时刻反复Tick(不再算跨天)直到排空。
		phaseBegin = phaseEnd;
		RequestImplement requestImplement(map, populace, society, story, industry, traffic, player);
		for (int round = 0; round < kTimeSkipMaxDrainRounds; round++) {
			const bool populaceDue = populace && populace->HasDueTimers(*player->GetTime());
			const bool societyDue = society && society->HasDueTimers(*player->GetTime());
			if (!populaceDue && !societyDue) break;
			if (populaceDue) TickPopulaceDomain(false, requestImplement);
			if (societyDue) TickSocietyDomain(false, requestImplement);
		}
		phaseEnd = FPlatformTime::Seconds();
		skipDrainSeconds += phaseEnd - phaseBegin;
		phaseBegin = phaseEnd;
		if (storyFramework) storyFramework->DrainExpiredTimers(kTimeSkipMaxDrainRounds);
		// 计时器/党首通知里发的短信在这一步就投递掉(跳时间期间不走常规Tick)。
		if (storyFramework) storyFramework->DeliverSms(GetPlayerCitizen());
		phaseEnd = FPlatformTime::Seconds();
		skipTimerSeconds += phaseEnd - phaseBegin;

		skipDoneSeconds = skipStart->DifferenceInSeconds(*player->GetTime());
		if (phaseEnd >= deadline) {
			skipWorkSeconds += phaseEnd - frameBegin;
			return;
		}
	}
}

void AForeverFrameworkActor::AdvanceTripsForTimeSkip(double stepSeconds)
{
	if (populaceFramework) populaceFramework->DecrementSkipLegs(stepSeconds);
	if (trafficFramework) trafficFramework->DecrementSkipLegs(stepSeconds);
	// 腿完成触发的到达会开出新的腿(带着多出来的时间)，反复处理直到没有腿再完成。
	for (int iteration = 0; iteration < 64; iteration++) {
		bool bAny = false;
		if (populaceFramework) bAny |= populaceFramework->CompleteSkipLegs();
		if (trafficFramework) bAny |= trafficFramework->CompleteSkipLegs();
		if (!bAny) break;
	}
	skipCreditSeconds = 0.0;
}

void AForeverFrameworkActor::ReportTimeSkipStats()
{
	const double now = FPlatformTime::Seconds();
	const double wall = now - skipBeginWall;
	const double waitBlack = skipFirstWorkWall > 0.0 ? skipFirstWorkWall - skipBeginWall : 0.0;
	// 推进阶段(黑屏盖住后到跳完)里不在跳时间预算里的时间：渲染+其它Actor/组件Tick+引擎开销。
	const double outside = FMath::Max(0.0, wall - waitBlack - skipWorkSeconds);
	const double gameDays = skipTotalSeconds / 86400.0;
	TMap<FString, double>& m = lastSkipMetrics;
	m.Reset();
	m.Add(TEXT("skip.game_days"), gameDays);
	m.Add(TEXT("skip.wall"), wall);
	m.Add(TEXT("skip.wait_black"), waitBlack);
	m.Add(TEXT("skip.work"), skipWorkSeconds);
	m.Add(TEXT("skip.outside_work"), outside);
	m.Add(TEXT("skip.frames"), skipFrames);
	m.Add(TEXT("skip.frame_outside_ms"), skipFrames > 0 ? outside / skipFrames * 1000.0 : 0.0);
	m.Add(TEXT("skip.step_world"), skipStepWorldSeconds);
	m.Add(TEXT("skip.trips"), skipTripsSeconds);
	m.Add(TEXT("skip.drain"), skipDrainSeconds);
	m.Add(TEXT("skip.story_timers"), skipTimerSeconds);
	m.Add(TEXT("skip.apply_changes"), skipChangeSeconds);
	m.Add(TEXT("skip.changes"), skipChanges);
	if (skipProfile) {
		const WorldStepProfile& p = *skipProfile;
		m.Add(TEXT("skip.steps"), p.steps);
		m.Add(TEXT("skip.populace_ticks"), p.populaceTicks);
		m.Add(TEXT("skip.society_ticks"), p.societyTicks);
		m.Add(TEXT("skip.core.map"), p.map);
		m.Add(TEXT("skip.core.populace"), p.populace);
		m.Add(TEXT("skip.core.society"), p.society);
		m.Add(TEXT("skip.core.industry"), p.industry);
		m.Add(TEXT("skip.core.economy"), p.economy);
		m.Add(TEXT("skip.core.demography"), p.demography);
		m.Add(TEXT("skip.core.immigration"), p.immigration);
		m.Add(TEXT("skip.core.polit"), p.polit);
		m.Add(TEXT("skip.core.traffic"), p.traffic);
		m.Add(TEXT("skip.core.story"), p.story);
	}
	FString line;
	for (const TPair<FString, double>& pair : m) line += FString::Printf(TEXT(" %s=%.3f"), *pair.Key, pair.Value);
	UE_LOG(LogTemp, Display, TEXT("跳时间耗时:%s"), *line);
}

void AForeverFrameworkActor::FinishTimeSkip()
{
	ReportTimeSkipStats();
	delete skipProfile;
	skipProfile = nullptr;
	bTimeSkipping = false;
	delete skipStart;
	delete skipTarget;
	skipStart = nullptr;
	skipTarget = nullptr;

	// 先交通后市民：未走完的车辆腿用Core推算续跑，市民腿落成真实步行。
	if (trafficFramework) trafficFramework->EndTimeSkip();
	if (populaceFramework) populaceFramework->EndTimeSkip();
	if (trafficFramework) trafficFramework->ResyncLineVehiclesAfterTimeSkip();
	if (storyFramework) storyFramework->UpdateSystemTime();

	// 调用方的收尾(死亡复活：在复活点重新操控、发player_revive)：此时还黑着屏，下面才渐隐。先移出成员再调，回调里可以再开一次跳时间。
	if (skipFinished) {
		TFunction<void()> finished = MoveTemp(skipFinished);
		skipFinished = nullptr;
		finished();
	}

	// 收尾回调里可能又开始了一次跳时间(例如死亡跳完→复活脚本再jump_time)：
	// 新的BeginTimeSkip已经设好bTimeSkipping/cinematic/黑屏保持，旧的收尾不能再把它们解掉。
	if (bTimeSkipping) return;

	if (APlayerController* playerController = UGameplayStatics::GetPlayerController(this, 0)) {
		playerController->SetCinematicMode(false, false, false, true, true);
	}
	if (bSkipFade) {
		UGameInstance* gameInstance = GetGameInstance();
		if (UFadeSubsystem* fade = gameInstance ? gameInstance->GetSubsystem<UFadeSubsystem>() : nullptr) fade->ReleaseHold();
	}
	bSkipFade = false;
}

namespace {
		// 默认地图尺寸(地图元素,1元素=10m)，必须是2的整数次幂(LOD网格最粗一级跨度要正好等于边长)，
		// 地图太小时有的地形mod可能不生成(各mod的门槛见它们自己的文档)，默认值取得足够大。
		// config.json顶层"map_size"(数字或[宽,高])可覆盖；不写、格式不对或不是2的整数次幂时用默认值。
	constexpr int kDefaultMapWidth = 1024;
	constexpr int kDefaultMapHeight = 1024;

	bool IsPowerOfTwo(int value) { return value > 0 && (value & (value - 1)) == 0; }

	void ResolveMapSize(int& width, int& height) {
		width = kDefaultMapWidth;
		height = kDefaultMapHeight;
		int configWidth = 0, configHeight = 0;
		if (!Config::GetMapSize(configWidth, configHeight)) return;
		if (!IsPowerOfTwo(configWidth) || !IsPowerOfTwo(configHeight)) {
			UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor: config map_size %dx%d is not a power of two, using default %dx%d."),
				configWidth, configHeight, kDefaultMapWidth, kDefaultMapHeight);
			return;
		}
		width = configWidth;
		height = configHeight;
	}
}

void AForeverFrameworkActor::GetNewMapSize(int& width, int& height)
{
	ResolveMapSize(width, height);
}

FForeverPendingLoad* AForeverFrameworkActor::FetchActiveLoad()
{
	if (!bActiveLoadFetched) {
		bActiveLoadFetched = true;
		if (UGameInstance* gameInstance = GetGameInstance()) {
			if (UForeverSaveSubsystem* saveSubsystem = gameInstance->GetSubsystem<UForeverSaveSubsystem>()) {
				activeLoad = saveSubsystem->ConsumePendingLoad();
			}
		}
	}
	return activeLoad.Get();
}

void AForeverFrameworkActor::ApplyPendingLoad()
{
	FForeverPendingLoad* load = FetchActiveLoad();
	if (!load) return;

	// 先拍快照再改配置：ApplyManifestConfig自己也可能在加载目标mod时抛异常，那时由EndPlay按这份快照恢复。
	load->previousConfig = SaveGame::CaptureConfigSnapshot();
	load->restoreConfigOnFailure = true;
	SaveGame::ApplyManifestConfig(load->manifest);
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverModSubsystem* modSubsystem = gameInstance->GetSubsystem<UForeverModSubsystem>()) {
			FString mountFailure;
			if (!modSubsystem->MountModContent(mountFailure)) {
				THROW_EXCEPTION(DataException, TCHAR_TO_UTF8(*mountFailure));
			}
		}
	}

	// 旧世界已经卸载，现在Config里是目标mod集合；mod注册、状态版本和资源检查都在这个配置下做。
	std::vector<std::string> errors = SaveGame::ValidateManifestForCurrentConfig(load->manifest);
	if (errors.empty()) errors = SaveGame::ValidateModsRegistered(load->manifest);
	if (errors.empty()) errors = SaveGame::ValidateModStateVersions(load->manifest);
	if (!errors.empty()) {
		std::string message = "无法加载存档：";
		for (const std::string& error : errors) message += "\n" + error;
		THROW_EXCEPTION(DataException, message + "\n");
	}
}

void AForeverFrameworkActor::BuildMapTerrain()
{
	if (map) return;

	// 读档：按存档恢复地图(不跑任何生成)，再把各mod类的命名计数器恢复成存档值——必须在其余域
	// 重新生成之前恢复，它们新建的mod实例才会从存档时的编号接着往下编，不和恢复出来的名字撞。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		map = MapSaveCodec::Load(load->archive, error);
		if (map) {
			bMapRestored = true;
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: %s"), UTF8_TO_TCHAR(MapSaveCodec::GetLastReport().c_str()));
			SaveGame::RestoreInstanceCounters(load->manifest);
		}
		else {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore the map from %s (%s); generating a new world instead."),
				*load->path, UTF8_TO_TCHAR(error.c_str()));
			if (GEngine) {
				GEngine->AddOnScreenDebugMessage(-1, 15.f, FColor::Red,
					FString::Printf(TEXT("读档失败，已重新生成世界：%s"), UTF8_TO_TCHAR(error.c_str())));
			}
		}
	}

	if (!map) {
		int mapWidth = 0, mapHeight = 0;
		ResolveMapSize(mapWidth, mapHeight);
		UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: new map %dx%d."), mapWidth, mapHeight);
		map = new Map(mapWidth, mapHeight);
		map->InitTerrains();
	}
}

	// 读档时由存档恢复，Init*跳过。
void AForeverFrameworkActor::BuildMapRoadnet()
{
	if (!bMapRestored) map->InitRoadnet();
}

void AForeverFrameworkActor::BuildMapZones()
{
	if (!bMapRestored) map->InitZones();
}

void AForeverFrameworkActor::BuildMapBuildings()
{
	if (!bMapRestored) {
		map->InitBuildings();
		// 绿化多边形要接行人导航图，必须在建筑的outside端点接路之后，见Map::InitGreens。
		map->InitGreens();
	}
}

void AForeverFrameworkActor::BuildMapVegetation()
{
		// 要等路网开口/园区/建筑/房间生成完，行道树才能避开出入口。
	if (!bMapRestored) map->InitVegetation();
}

void AForeverFrameworkActor::ClearPlantsUnderRoads()
{
	if (bMapRestored || !map) return;
	std::vector<const Route*> routes;
	if (traffic) for (const auto& [name, route] : traffic->GetRoutes()) routes.push_back(route);
	// 植物高度=模型包围盒顶(原点在根部)，cm换成地图单位；加载失败的资产返回0，不检查。
	map->ClearPlantsUnderRoads(routes, [this](const std::string& assetPath, const std::string& animPath) {
		const FModAsset asset = UModAssetSubsystem::Load(this, assetPath, animPath, TEXT("树"));
		if (!asset.IsValid()) return 0.f;
		const FBox bounds = UModAssetSubsystem::GetLocalBounds(this, asset);
		return bounds.IsValid ? static_cast<float>(bounds.Max.Z) / 1000.f : 0.f;
	});
}

void AForeverFrameworkActor::BuildMapLamps()
{
		// 同样要等开口齐全。
	if (!bMapRestored) map->InitLamps();
}

void AForeverFrameworkActor::GenerateTerrainMesh()
{
	if (terrainFramework) terrainFramework->GenerateTerrain(map);
	if (waterFramework) waterFramework->GenerateWater(map);
}

void AForeverFrameworkActor::GenerateRoadnetMesh()
{
		// 必须在InitZones/InitBuildings之后:它们新增的小路(Map::GetPathRoads())要一起画，
		// 见ForeverRoadnetFrameworkComponent.md"小路可视化"。
	if (roadnetFramework) roadnetFramework->GenerateRoadnet(map);
}

void AForeverFrameworkActor::GenerateZoneMesh()
{
	if (zoneFramework) zoneFramework->GenerateZones(map);
}

void AForeverFrameworkActor::GenerateBuildingMesh()
{
		// Room碰撞盒由ABuildingElement自己生成，不需要再调roomFramework，见Source/Forever/Element/BuildingElement.md。
	if (buildingFramework) buildingFramework->GenerateBuildings(map);
}

void AForeverFrameworkActor::GenerateDoorMesh()
{
	// 门由这个组件按玩家距离流式加载，这里只建空间索引；Door*在Zone/Building/Room生成时就已经创建好。
	if (doorFramework) doorFramework->GenerateDoors(map);
}

void AForeverFrameworkActor::GenerateGreenMesh()
{
	// 绿化区自定义模型，Z取地形高度，必须在地形生成之后。
	if (greenFramework) greenFramework->GenerateGreens(map);
}

void AForeverFrameworkActor::GenerateVegetationMesh()
{
		// Z取地形高度(Map::SampleHeight)，必须在地形生成之后。
	if (vegetationFramework) vegetationFramework->GenerateVegetation(map);
}

void AForeverFrameworkActor::GenerateLampMesh()
{
		// Z取地形高度，必须在地形生成之后。
	if (lampFramework) lampFramework->GenerateLamps(map);
}

FVector AForeverFrameworkActor::GetDefaultSpawnLocation()
{
	// 地图正中心;高度只是过渡值(地形还没生成)，玩家真正位置由game_start/RestoreControlledPawn决定。
	int mapWidth = 0, mapHeight = 0;
	ResolveMapSize(mapWidth, mapHeight);
	return FVector(mapWidth * 500.f, mapHeight * 500.f, 200.f);
}

void AForeverFrameworkActor::EnsurePopulaceGenerated()
{
	if (populace) return;

		// Map::ComputeAccommodationTarget喂给Populace::Init，结果再喂给Map::Checkin，见Source/Core/populace/populace.md。
		// 读档：按存档恢复市民(连同住处/房产归属)，不跑Init/Checkin。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		populace = PopulaceSaveCodec::Load(load->archive, *map, pendingJobExperienceOrganizations, error);
		bPopulaceRestored = populace != nullptr;
		if (populace) {
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: populace restored from the save (%d citizens)."),
				static_cast<int32>(populace->GetCitizens().size()));
		}
		else if (!error.empty()) {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore populace (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	if (!populace) {
		populace = new Populace();
		int accommodation = map->ComputeAccommodationTarget();
		populace->Init(accommodation, map->ComputeWorkCapacity());
		map->Checkin(*populace);
		// Init内部还会对accommodation做随机扰动、模拟结束后丢弃约5%，所以最终人数和它不会完全相等。
		UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: populace generated, accommodation target %d, %d citizens."),
			accommodation, static_cast<int32>(populace->GetCitizens().size()));
	}

	if (populaceFramework) {
			// 不SpawnActor，按玩家距离流式生成由populaceFramework的TickComponent做。
		populaceFramework->GenerateCitizens(map, populace);
	}
}

void AForeverFrameworkActor::EnsureSocietyGenerated()
{
	if (society) return;

	// 读档：社会段按人口段的市民下标引用市民，只有人口也是按存档恢复的才能读。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		if (bPopulaceRestored) {
			std::string error;
			society = SocietySaveCodec::Load(load->archive, *map, *populace, pendingJobExperienceOrganizations, error);
			if (society) {
				UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: society restored from the save (%d organizations)."),
					static_cast<int32>(society->GetOrganizations().size()));
			}
			else if (!error.empty()) {
				UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore society (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
			}
		}
		pendingJobExperienceOrganizations.clear();
	}
	if (society) return;

		// 按Component加权分配Organization，再把成年市民匹配到空缺Job，见society.md。
	society = new Society();
	society->Init(map->GetAllComponents());
	// 开局日期(1月1日Player::kStartHour点)：世界生成时玩家时钟还没建。
	const Time startTime(populace->GetCurrentYear(), 1, 1, Player::kStartHour);
	society->RecruitCitizens(populace->GetCitizens(), startTime);
	// 入职历史反推+同事关系依赖RecruitCitizens和毕业年份，见society.md。人口按存档恢复时已经有了，不补。
	if (!bPopulaceRestored) {
		society->GenerateEmploymentHistory(populace->GetCitizens(), populace->GetCurrentYear());
	}

	// 新开局:选股东并由城市外账户注资，见Core/society/settlement.md。
	society->AssignShareholders(populace->GetCitizens(), startTime);
	Settlement::InitFunds(*society, populace->GetCitizens(), startTime);
}

void AForeverFrameworkActor::EnsurePolitGenerated()
{
	if (polit) return;
	if (!map || !populace || !society) return;

	// 政治日志落到LogPolit(每行自带游戏时间)。
	SetPolitLogSink([](const std::string& line) {
		UE_LOG(LogPolit, Log, TEXT("%s"), UTF8_TO_TCHAR(line.c_str()));
	});

	// 读档：按polit段恢复党派/党员/党首/会议室/政策值(会议室不再重选)，失败退回重新生成。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		if (bPopulaceRestored) {
			std::string error;
			polit = PolitSaveCodec::Load(load->archive, *map, *populace, *society, error);
			if (polit) {
				UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: polit restored from the save (%d parties)."),
					static_cast<int32>(polit->GetParties().size()));
				return;
			}
			if (!error.empty()) UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore polit (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	// 新开局：党派的成员/会议室在这里一次性确定(Init不会在读档时再调)。
	const Time startTime(populace->GetCurrentYear(), 1, 1, Player::kStartHour);
	RequestImplement requestImplement(map, populace, society, nullptr, nullptr, nullptr, nullptr);
	polit = new Polit();
	polit->Bind(*map, *populace, *society);
	polit->Init(requestImplement, startTime);
}

void AForeverFrameworkActor::EnsureAssetsGenerated()
{
	// 市民/组织/政府的不动产和载具资产：归属(Map::Checkin或读档的人口段)和人口/社会都就绪之后才能建，
	// 所以放在"构建社会与产业"最后。不动产资产不存档，每次都按归属重建；载具读档时按存档里的所有者恢复，
	// 新游戏才按人分配。
	if (!map) return;
	// 开车通勤：载具导航结束(到达/失败)转给市民域，乘客在目的停车房出现。
	if (trafficFramework && populaceFramework) {
		UForeverPopulaceFrameworkComponent* populaceComponent = populaceFramework;
		trafficFramework->OnVehicleNavigationFinished = [populaceComponent](Vehicle* vehicle, Room* room, bool bArrived) {
			populaceComponent->OnPassengerCarFinished(vehicle, room, bArrived);
		};
	}
	map->BuildEstateAssets();
	if (society) society->SetGovernmentAssets(map->GetStatedEstateAssets());
	if (!traffic || !populace || !society) return;
	if (traffic->WasRestoredFromSave()) {
		if (bPopulaceRestored) {
			traffic->ResolveVehicleAssets(*populace, *society);
			for (const std::string& line : traffic->CommuteReport(*populace)) UE_LOG(LogTemp, Log, TEXT("%s"), UTF8_TO_TCHAR(line.c_str()));
		}
	}
	// 新游戏：私家车/货车由各市民、组织脚本game_start里的grant_vehicle分配，通勤统计在StartOpeningStory里打。
}

void AForeverFrameworkActor::EnsurePlayerGenerated()
{
	if (player) return;

	// 读档：按存档恢复时钟/生命值/身上和房产里的物品/所在房间，并把散落在房间里的物品放回地图。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		player = PlayerSaveCodec::Load(load->archive, *map, error);
		if (player) {
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: player restored from the save."));
			return;
		}
		if (!error.empty()) {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore player (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	player = new Player();
	player->Init();
	// 开局时间=populace当前年份1月1日Player::kStartHour(7)点，让Citizen生日/年龄与时钟自洽，见populace.md"生日换算"。
	player->SetTime(Time(populace->GetCurrentYear(), 1, 1, Player::kStartHour));

	// 主线脚本的global_settings(任意键)写进全局设置字典，多个文件按顺序后者覆盖前者，见Core/player/settings.md。
	// 只在新开局做：读档用存档里的字典。
	for (const std::string& path : Config::GetMainStoryScriptPaths()) {
		for (const auto& [key, value] : Script::GetGlobalSettings(path)) {
			const std::string error = player->GetSettings().Set(key, value);
			if (!error.empty()) {
				UE_LOG(LogTemp, Warning, TEXT("global_settings in %s: %s, ignored."), UTF8_TO_TCHAR(path.c_str()), UTF8_TO_TCHAR(error.c_str()));
			}
		}
	}
}

void AForeverFrameworkActor::EnsureIndustryGenerated()
{
	if (industry) return;

	// 读档：Industry按地图重新生成仓库/工坊，再按存档放回库存、批发价和在制批次。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		industry = IndustrySaveCodec::Load(load->archive, *map, error);
		if (industry) {
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: industry restored from the save."));
			return;
		}
		if (!error.empty()) {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore industry (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	// 新开局：Industry按地图上的Room生成Storage/Manufacture(Room::StorageType()/ManufactureTypes())，
	// 每个工坊的产出cache放半天产量。
	industry = new Industry();
	industry->Init(map->GetAllComponents());
	industry->SeedInitialStock();
}

void AForeverFrameworkActor::EnsureTrafficGenerated()
{
	if (traffic) return;

	// 这里只建Core对象，Actor在"构建载具"阶段(GenerateVehicles)生成。AVehicleElement::Init会烘焙
	// vehicle->GetOptions()快照，"上车"选项要等game_start(加载场景外壳之后才广播)才加上——add_option/remove_option
	// 会刷新已经生成的载具Actor的选项(ApplySelfOption/RefreshInteractOptions)，所以先生成不丢选项。
	// 读档：按存档恢复站点/线路/车辆。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		traffic = TrafficSaveCodec::Load(load->archive, *map, error);
		if (traffic) {
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: traffic restored from the save (%d vehicles, %d stations, %d routes)."),
				static_cast<int32>(traffic->GetVehicles().size()), static_cast<int32>(traffic->GetStations().size()),
				static_cast<int32>(traffic->GetRoutes().size()));
			return;
		}
		if (!error.empty()) {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore traffic (%s); generating it instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	traffic = new Traffic();
	traffic->Init(map);
}

void AForeverFrameworkActor::EnsureStoryGenerated()
{
	if (story) return;

	story = new Story();
	story->Init();
	// 开局/读档重建的脚本由持有者直接设稳定键；这里兜底给建筑/房间/园区等批量创建的脚本登记一遍。
	ScriptSaveCodec::AssignStableKeys(map, populace, society, traffic, story, player);
	if (storyFramework) storyFramework->Init(story);

	// 读档：存档带脚本状态段时，按存档恢复全部Script(门/组织/岗位/Scheduler/车辆/主线)的状态，
	// 不再广播game_start——那些game_start里做过的事(加交互选项、随机交给玩家一个市民……)在存档
	// 里已经是结果了，再广播一次会重复。
	if (FForeverPendingLoad* load = FetchActiveLoad()) {
		std::string error;
		bScriptsRestored = ScriptSaveCodec::Load(load->archive, map, populace, society, traffic, story, error, player);
		if (bScriptsRestored) {
			UE_LOG(LogTemp, Log, TEXT("AForeverFrameworkActor: script states restored from the save, game_start not broadcast."));
			bGameStartPending = false;
			// 存档里的脚本都收过game_start了；之后新建的脚本登记进补发队列(StartPendingScripts)。
			Script::SetStartQueueEnabled(true);
			return;
		}
		if (!error.empty()) {
			UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: failed to restore script states (%s); broadcasting game_start instead."), UTF8_TO_TCHAR(error.c_str()));
		}
	}

	// 新游戏/读档恢复失败：game_start由"加载并执行主线剧情"一格里的StartOpeningStory广播。
	bGameStartPending = true;
}

void AForeverFrameworkActor::StartOpeningStory()
{
	if (!bGameStartPending || !storyFramework) return;
	// 市民脚本的self.age按开局时刻(生日)刷新一次，game_start里按年龄判断(只给成年人分车)要用。
	if (populace && player) populace->RefreshScriptAges(*player->GetTime());
	storyFramework->BroadcastGameStart();
	// game_start里的grant_vehicle刚分配了私家车/货车(已登记进流式生成列表)：预热它们的蓝图，打一次通勤统计。
	if (trafficFramework) trafficFramework->WarmVehicleClasses();
	if (traffic && populace) {
		for (const std::string& line : traffic->CommuteReport(*populace)) UE_LOG(LogTemp, Log, TEXT("%s"), UTF8_TO_TCHAR(line.c_str()));
	}
}

void AForeverFrameworkActor::RestoreControlledPawn(const FForeverPendingLoad& load)
{
	const SaveSection* section = load.archive.Find(SAVE_SECTION_UE);
	if (!section) {
		UE_LOG(LogTemp, Error, TEXT("AForeverFrameworkActor: the save has no ue section."));
		return;
	}
	JsonValue root;
	JsonReader reader;
	std::string text(section->data.begin(), section->data.end());
	if (!reader.Parse(text, root, false)) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor: the save's ue section is corrupted, player control not restored."));
		return;
	}
	if (populaceFramework && !root["walkInstantiateProbability"].IsNull()) {
		populaceFramework->RestoreWalkInstantiateProbability(static_cast<float>(root["walkInstantiateProbability"].AsDouble()));
	}
	if (weatherFramework && !root["weatherWetness"].IsNull() && !root["weatherPuddle"].IsNull() && !root["weatherSnowCover"].IsNull()) {
		weatherFramework->RestoreGroundCoverage(static_cast<float>(root["weatherWetness"].AsDouble()),
			static_cast<float>(root["weatherPuddle"].AsDouble()), static_cast<float>(root["weatherSnowCover"].AsDouble()));
	}

	APlayerController* playerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!playerController) return;

	// 先占有市民(开车时是下车后要回到的那个市民)，再上车——和游戏里上车的顺序一样。
	FString citizenName = UTF8_TO_TCHAR(root["controlledCitizen"].AsString().c_str());
	FString vehicleName = UTF8_TO_TCHAR(root["controlledVehicle"].AsString().c_str());
	bool hasPose = !root["pawnX"].IsNull();
	FVector pawnLocation(root["pawnX"].AsDouble(), root["pawnY"].AsDouble(), root["pawnZ"].AsDouble());
	FRotator pawnRotation(0.f, root["pawnYaw"].AsDouble(), 0.f);

	if (!citizenName.IsEmpty() && populaceFramework) {
		if (ACitizenElement* citizen = populaceFramework->FindOrSpawnCitizenByName(citizenName)) {
			// 步行时把市民放回存档时的位置朝向；开车时市民藏在车里，位置以车为准。
			if (hasPose && vehicleName.IsEmpty()) {
				citizen->SetActorLocationAndRotation(pawnLocation, pawnRotation, false, nullptr, ETeleportType::TeleportPhysics);
			}
			playerController->Possess(citizen);
			// PossessedBy会默认激活左肩、换满弹匣，这里改回存档时的武器和弹匣余量。
			if (!root["weaponSlot"].IsNull()) {
				citizen->RestoreWeaponState(root["weaponSlot"].AsInt(), root["magazineAmmo"].IsNull() ? -1 : root["magazineAmmo"].AsInt());
			}
			if (buildingFramework) buildingFramework->RequestFreezeUntilLodSettled();
		}
		else {
			UE_LOG(LogTemp, Warning, TEXT("AForeverFrameworkActor: saved controlled citizen %s not found."), *citizenName);
		}
	}
	if (!vehicleName.IsEmpty() && trafficFramework) {
		// 读档恢复不发enter_vehicle事件(script变量/选项已随存档恢复)。线路车(搭乘)的位置由Core
		// 的Route算，不能用存档里的位姿覆盖。
		if (trafficFramework->FindRouteElement(vehicleName)) {
			// 没有记第几节的旧存档都是坐在车头。
			const int32 carIndex = root["controlledVehicleCar"].IsNull() ? 0 : root["controlledVehicleCar"].AsInt();
			trafficFramework->ApplyBoardVehicle(vehicleName, playerController, /*bSilent=*/true, carIndex);
		}
		else {
			trafficFramework->ApplyEnterVehicle(vehicleName, playerController, /*bSilent=*/true);
			if (hasPose) {
				if (APawn* vehicle = playerController->GetPawn()) {
					vehicle->SetActorLocationAndRotation(pawnLocation, pawnRotation, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
		}
	}
	if (hasPose && !root["controlYaw"].IsNull()) {
		const FRotator view(root["controlPitch"].AsDouble(), root["controlYaw"].AsDouble(), 0.f);
		if (AVehicleElement* vehicleElement = Cast<AVehicleElement>(playerController->GetPawn())) vehicleElement->SetViewRotationWorld(view);
		else playerController->SetControlRotation(view);
	}
}

uint64 AForeverFrameworkActor::GetUnscopedRandomDraws()
{
	return static_cast<uint64>(RandomRegistry::UnscopedDraws());
}
