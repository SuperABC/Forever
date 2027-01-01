#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include <string>
#include <utility>
#include <vector>

#include "ForeverFrameworkActor.generated.h"

struct FForeverPendingLoad;
class JobExperience;

class Map;
class Populace;
class Society;
class Polit;
class Story;
class Industry;
class Traffic;
class Player;
class Citizen;
class Change;
class Time;
class RequestImplement;
struct WorldStepHooks;
struct WorldDomains;
struct WorldStepProfile;
class SpawnNpcChange;
class NPCReviveChange;
class RemoveNpcChange;
class TeleportPlayerChange;
struct ScriptContext;

class USceneComponent;
class UForeverAssetFrameworkComponent;
class UForeverBuildingFrameworkComponent;
class UForeverPopulaceFrameworkComponent;
class UForeverRoadnetFrameworkComponent;
class UForeverRoomFrameworkComponent;
class UForeverSkyFrameworkComponent;
class UForeverStoryFrameworkComponent;
class UForeverMusicFrameworkComponent;
class UForeverDeathFrameworkComponent;
class UForeverTerrainFrameworkComponent;
class UForeverWaterFrameworkComponent;
class UForeverTrafficFrameworkComponent;
class UForeverTrafficLightFrameworkComponent;
class UForeverVegetationFrameworkComponent;
class UForeverLampFrameworkComponent;
class UForeverWeatherFrameworkComponent;
class UForeverRippleFrameworkComponent;
class UForeverSplashFrameworkComponent;
class UForeverTrailFrameworkComponent;
class UForeverZoneFrameworkComponent;
class UForeverGreenFrameworkComponent;
class UForeverDoorFrameworkComponent;
class UForeverPropFrameworkComponent;
class UForeverRoomLightFrameworkComponent;
class UForeverWindowFrameworkComponent;

// 生成阶段之后的收尾格："加载场景外壳"(等全城建筑外壳) → "加载并执行主线剧情"(要广播game_start时才有) → "加载近处细节"。
enum class ESceneLoadStep : uint8 { Shell, Story, Detail };

// 场景里唯一的Framework入口Actor,持有Core的8个顶层域对象,按域组件划分UE层职责,
// 负责世界分阶段生成、每帧Tick编排和Change分发。详见ForeverFrameworkActor.md。
UCLASS()
class FOREVER_API AForeverFrameworkActor : public AActor
{
	GENERATED_BODY()

public:
	AForeverFrameworkActor();

	// 显式声明+在.cpp里定义(那里各域头文件已完整include)。域对象用原生指针+显式delete,不能用
	// unique_ptr:UHT生成的VTableHelper构造函数看不到完整类型,会因~unique_ptr编译失败。
	virtual ~AForeverFrameworkActor();

	// 地图域拆成"Core数据 + UE网格"各步骤，由BuildGenerationStages登记、按顺序分帧执行。
	// 顺序不能变，各步骤自己不会调用其它步骤。读档时BuildMapTerrain恢复整张地图，其余Build*跳过。
	void BuildMapTerrain();   // 新建/恢复Map，InitTerrains
	void BuildMapRoadnet();
	void BuildMapZones();
	void BuildMapBuildings();
	void BuildMapVegetation();
	// 交通建好之后清掉路/轨道下面会穿出来的植物(只新开局)，植物高度按模型包围盒量，见.md。
	void ClearPlantsUnderRoads();
	void BuildMapLamps();
	void GenerateTerrainMesh();
	void GenerateRoadnetMesh();
	void GenerateZoneMesh();
	void GenerateBuildingMesh();
	void GenerateDoorMesh();
	void GenerateGreenMesh();
	void GenerateVegetationMesh();
	void GenerateLampMesh();

	// 地图中心、地形生成之前用的出生位置(GameMode找出生点时地形还没生成)，见ForeverPlayerGameMode.cpp。
	static FVector GetDefaultSpawnLocation();

	// 开新局时用的地图长宽(地图元素)：config.json的map_size，没配置/不是2的整数次幂就用默认1024x1024。
	// 读档不用它(地图大小来自存档)。资源界面的地图长宽下拉框用它显示当前值。
	static void GetNewMapSize(int& width, int& height);

	// 以下Ensure*Generated都幂等(已存在直接返回),只保证自己那一个域,不会调别的域/步骤,
	// 依赖顺序由BuildGenerationStages保证。读档时按存档整份恢复，任一段失败就抛异常让整次读档失败。
	// 人口:假定map已生成。
	void EnsurePopulaceGenerated();

	// 社会:假定map/populace已生成,见society.md。
	void EnsureSocietyGenerated();

	// 政治域:假定map/populace/society已生成;新开局建党派/抽党员/选会议室,读档按polit段恢复。并把政策绑给Society,见Core/polit/polit.md。
	void EnsurePolitGenerated();

	// 玩家:假定populace已生成(开局时间=populace当前年份1月1日7点(Player::kStartHour),见populace.md"生日换算")。
	void EnsureAssetsGenerated(); // 不动产/载具资产：归属和人口/社会就绪后建，见ForeverFrameworkActor.md
	void EnsurePlayerGenerated();

	// 产业:按地图的Room生成仓库/工坊。
	void EnsureIndustryGenerated();

	// 交通:只创建Core对象,载具Actor在"构建载具"阶段生成(见.cpp)。
	void EnsureTrafficGenerated();

	// 剧情:Story::Init后交给storyFramework,读档时恢复脚本状态。新游戏在"加载场景外壳"之后才调("加载并执行主线剧情")。
	// 不在这里广播game_start——新游戏只置bGameStartPending,由StartOpeningStory广播,见.md"分阶段生成"。
	void EnsureStoryGenerated();
	// 广播game_start(开局剧情),只在bGameStartPending时做。
	void StartOpeningStory();
	// 进入"加载近处细节"：置bInitialGenerationDone，读档时冻结世界到近处LOD建完。
	void BeginNearDetail();

	Map* GetMap() const { return map; }
	Populace* GetPopulace() const { return populace; }
	Society* GetSociety() const { return society; }
	Polit* GetPolit() const { return polit; }
	Story* GetStory() const { return story; }
	Industry* GetIndustry() const { return industry; }
	Traffic* GetTraffic() const { return traffic; }
	Player* GetPlayer() const { return player; }

	// 玩家当前操控的市民：Pawn是市民时就是他；开车/坐公交时取载具记的下车后回到的那个市民(上车到下车期间一直算被操控，
	// 不然Job调度会带着藏起来的他去上班，开自己车通勤时Actor被销毁，玩家就下不了车)。没有Pawn返回nullptr。
	// 玩家的钱就是它在Ledger里的账户，物品在Player上，见Core/society/economy.md"玩家参与经济"。
	Citizen* GetControlledCitizen() const;
	// 玩家所扮演的市民：同GetControlledCitizen，另外死亡后等复活期间(没有Pawn)取死掉的那个市民。传给Core做"玩家的人不离城/不自然死亡/不搬家"的保护。
	Citizen* GetPlayerCitizen() const;

	// 统一的Change消费入口:任何地方产出的Change都通过它消费。先处理需要UE层能力的类型,
	// 余下的转发给Core各域的ApplyChange,见ForeverFrameworkActor.md。
	// @change: 待执行的变化
	// @context: 变量路由上下文
	// 执行一条脚本指令。指令里的数据错误只跳过这一条(打警告)，见.cpp。
	void ApplyChange(const Change* change, const ScriptContext& context);
	// Core的ScriptRuntime通过ScriptHost回调过来的"只有UE能做"的Change；只走原来的effect分支，不重复执行condition/for_range。
	void ApplyScriptEffectChange(const Change* change, const ScriptContext& context);

protected:
	virtual void BeginPlay() override;

	// 校验主线剧情.script的mod_dependences声明的每个mod id都已注册(Registry::CheckModRegistered)，
	// 缺失就THROW_EXCEPTION,由RunGenerationStep统一处理。
	void ValidateMainStoryDependencies();

	// 世界生成阶段：BeginPlay登记，Tick分帧执行(RunGenerationStep)，见.md"分阶段生成"。
	struct FGenerationStage {
		FText label;
		TFunction<void()> run;
	};
	TArray<FGenerationStage> generationStages;
	int32 generationStageIndex = 0;
	bool bStageLabelShown = false;
	int32 generationStartDelayFrames = 2;
	// 地图是从存档恢复的(BuildMapTerrain设置)：这时后面几个Init*步骤跳过。
	bool bMapRestored = false;
	void BuildGenerationStages();
	// ApplyChange的实际内容(不接异常)，只由ApplyChange调用。
	void ApplyChangeUnguarded(const Change* change, const ScriptContext& context);
	void RunGenerationStep();

	// 生成期间驱动生成阶段;生成完后驱动全局时钟、天空/天气/植被风/路灯和各域Tick,见.md"Tick"。
	virtual void Tick(float DeltaTime) override;

	// 必须在这里同步delete各域,不能只靠析构函数:析构时机取决于UObject垃圾回收,可能晚于下一局开始——
	// 各域持有的mod实例登记在进程级的Registry里(Factory::liveInstances/RandomRegistry),不及时释放会和下一局
	// 的实例混在一起(存档按live实例收集mod状态)。各域都销毁之后调Registry::UnloadMods(),mod dll只在一局期间留在
	// 进程里;还有活实例的dll不会卸载并打警告,见AGENTS.md"mod dll的生命周期"。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 读档:第一次调用时从UForeverSaveSubsystem取走等待中的读档请求(之后一直返回同一份,没有读档返回nullptr)。
	FForeverPendingLoad* FetchActiveLoad();
	// 新世界开局时应用读档请求的目标mod配置并做依赖它的校验；旧世界此时已经完整卸载。
	void ApplyPendingLoad();
	TSharedPtr<FForeverPendingLoad> activeLoad;
	bool bActiveLoadFetched = false;
	// 读档时人口是否按存档恢复了(社会段按人口段的市民下标引用市民)，以及人口段留给社会段去连的
	// (JobExperience, 组织下标),见PopulaceSaveCodec::Load。
	bool bPopulaceRestored = false;
	std::vector<std::pair<JobExperience*, int>> pendingJobExperienceOrganizations;
	// 读档时脚本状态按存档恢复了:不广播game_start,玩家操控谁改由RestoreControlledPawn按存档UE段恢复。
	bool bScriptsRestored = false;
	// 要广播game_start(新游戏，或读档时脚本状态没恢复成)：生成阶段走完、建筑外壳建完之后才广播。
	bool bGameStartPending = false;
	// 生成阶段走完之后处在哪一格(见ESceneLoadStep)。
	ESceneLoadStep sceneStep = ESceneLoadStep::Shell;
	// 生成阶段(generationStages)全部执行完：建筑LOD从这时开始建(IsWorldGenerated)。
	bool bWorldGenerated = false;
	// 整段世界生成流程(新游戏含game_start广播，读档含RestoreControlledPawn)已经走完。
	bool bInitialGenerationDone = false;
	void RestoreControlledPawn(const FForeverPendingLoad& load);

	// add_option/remove_option执行完之后，让场景里叫这个名字的市民/车辆/资产/门/电梯刷新交互选项快照(可按category只刷新一类)。
	void RefreshInteractOptions(const std::string& name, const std::string& category = std::string());

	// add_option/remove_option的name是字面"$$self.name"、执行脚本带所有者信息时，直接作用在所有者上并刷新场景里的Actor，
	// 返回true；否则返回false，由调用方走按名字查找的老路径。
	bool ApplySelfOption(const std::string& nameExpression, const std::string& optionExpression, bool add, const ScriptContext& context);

public:
	// 世界坐标所在的地址文本：房间地址 > 建筑地址 > 园区地址 > 地块(block)地址 > "x,y,z"(地图单位)。
	// 房间/建筑/园区用它们的触发盒做一次小球重叠查询反查，地块用地块矩形做几何包含判断。
	// 死亡事件的local.location用，见CitizenDeceaseEvent。
	std::string DescribeLocation(const FVector& worldLocation) const;

protected:

	// spawn_npc：Core里建市民(Populace::SpawnCitizen)、按home住进房间(Map::SettleCitizen)，再登记进
	// UE的流式生成列表——要用到Populace/Map/PopulaceFramework三方，所以放在UE层分支。
	void ApplySpawnNpc(const SpawnNpcChange* change, const ScriptContext& context);
	// npc_revive：Citizen::Revive，之后需要npc_teleport才会出现在场景里。
	void ApplyReviveNpc(const NPCReviveChange* change, const ScriptContext& context);
	// remove_npc：撤掉场景里的Actor、取消通勤和任务(同死亡)，再Emigration::Remove按离城结算并打上removed。
	// 玩家操控的市民、已经不在场的市民不处理(打Warning)。
	void ApplyRemoveNpc(const RemoveNpcChange* change, const ScriptContext& context);
	// teleport_player：玩家操控的市民瞬移到某个房间(destination是房间地址表达式)。在载具里先强制下车；死亡流程中不执行。
	void ApplyTeleportPlayer(const TeleportPlayerChange* change, const ScriptContext& context);

	// 8个Core顶层域对象的生命周期都归这个Actor持有(纯C++类型,不是UPROPERTY),彼此平级,
	// 域之间的编排在这个Actor里做(如Populace不知道Map的存在,只通过Map::Checkin单向被读取,
	// 见Source/Core/populace/populace.md)。Zone/Building/Roadnet等组件共用同一个Map实例。
	Map* map = nullptr;
	Populace* populace = nullptr;
	Story* story = nullptr;
	Society* society = nullptr;
	Polit* polit = nullptr;
	Industry* industry = nullptr;
	Traffic* traffic = nullptr;
	Player* player = nullptr;

	// 新开局的第一帧强制当作跨天：开局当天不会天然触发CrossDay()，否则第一天的Job/Organization调度表生成不出来，工业也不会做第一天的配货(卡车没货可送)。
	// 读档的局不强制：计时器、库存、账目都在存档里，再跨一次天会把整套日结多跑一遍、把已经过了的计划节点立刻重跑。
	bool bIsFirstTick = true;

	// 一帧里推进各Core域一次(Tick和跳时间共用)：走Core的WorldStep::Step，顺序见Core/common/step.md。
	// 时钟(player)和天气已经由调用方推进好。
	void StepWorld(bool crossedDay, double deltaSeconds = 0.0);
	void TickPopulaceDomain(bool crossedDay, RequestImplement& requestImplement);
	void TickSocietyDomain(bool crossedDay, RequestImplement& requestImplement);
	// 把UE层特有的部分(应用Change、离城/迁入的Actor处理、公交停站事件)交给Core共用的WorldStep。
	WorldStepHooks MakeStepHooks();
	WorldDomains MakeWorldDomains() const;

	// 跳时间(jump_time)：分帧小步推进时钟，见BeginTimeSkip。
	void RunTimeSkipBudget();
	void AdvanceTripsForTimeSkip(double stepSeconds); // 虚拟时钟：推进步行/开车腿，见.md"跳时间"
	void FinishTimeSkip();
	bool bTimeSkipping = false;
	double skipCreditSeconds = 0.0;
	bool bSkipFade = false;          // 黑屏成功显示了(没显示就不等黑屏)
	Time* skipStart = nullptr;
	Time* skipTarget = nullptr;
	double skipTotalSeconds = 0.0;
	double skipDoneSeconds = 0.0;
	TFunction<void()> skipFinished; // BeginTimeSkip的onFinished，FinishTimeSkip里黑屏渐隐之前调
	// 跳时间分段计时(墙钟秒)，FinishTimeSkip里写日志并留给测试读，见.md"跳时间耗时统计"。
	WorldStepProfile* skipProfile = nullptr; // Core各域，BeginTimeSkip里new
	double skipBeginWall = 0.0, skipFirstWorkWall = 0.0, skipWorkSeconds = 0.0;
	double skipStepWorldSeconds = 0.0, skipTripsSeconds = 0.0, skipDrainSeconds = 0.0, skipTimerSeconds = 0.0, skipChangeSeconds = 0.0;
	int32 skipFrames = 0, skipChanges = 0;
	TMap<FString, double> lastSkipMetrics;
	void ReportTimeSkipStats();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<USceneComponent> sceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverAssetFrameworkComponent> assetFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverBuildingFrameworkComponent> buildingFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverPopulaceFrameworkComponent> populaceFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverRoadnetFrameworkComponent> roadnetFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverRoomFrameworkComponent> roomFramework;

	// 昼夜循环，见Source/Forever/Framework/ForeverSkyFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverSkyFrameworkComponent> skyFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverStoryFrameworkComponent> storyFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverTerrainFrameworkComponent> terrainFramework;

	UPROPERTY()
	TObjectPtr<UForeverWaterFrameworkComponent> waterFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverTrafficFrameworkComponent> trafficFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverTrafficLightFrameworkComponent> trafficLightFramework;

	// 全图植被(行道树/公园树)统一渲染，见Source/Forever/Framework/ForeverVegetationFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverVegetationFrameworkComponent> vegetationFramework;

	// 全图路灯(每盏一个ALampElement蓝图Actor)+昼夜开关灯，见Source/Forever/Framework/ForeverLampFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverLampFrameworkComponent> lampFramework;

	// 天气表现(云/雨雪/风/光照衰减)，见Source/Forever/Framework/ForeverWeatherFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverWeatherFrameworkComponent> weatherFramework;

	// 地面痕迹(脚印、车辙记进一张跟着相机的贴图)，见Source/Forever/Framework/ForeverTrailFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverTrailFrameworkComponent> trailFramework;

	// 水面交互波纹(在跟着相机的贴图上解波动方程)，见Source/Forever/Framework/ForeverRippleFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverRippleFrameworkComponent> rippleFramework;

	// 谁碰了水(人、船、车、物品、子弹、爆炸)：往波纹里加扰动、放水花和入水声，见Source/Forever/Framework/ForeverSplashFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverSplashFrameworkComponent> splashFramework;

	// 音乐音轨(对照Core的Player::GetMusic播放并回写进度)，见Source/Forever/Framework/ForeverMusicFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverMusicFrameworkComponent> musicFramework;

	// 玩家死亡：慢镜头+渐暗+结算界面、继续游戏跳时间后在复活点复活，见Source/Forever/Framework/ForeverDeathFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverDeathFrameworkComponent> deathFramework;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverZoneFrameworkComponent> zoneFramework;

	// 绿化区自定义模型(装饰物ISM)，见Source/Forever/Framework/ForeverGreenFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverGreenFrameworkComponent> greenFramework;

	// 全图门(建筑门/房间门/园区大门)按玩家距离流式加载，见Source/Forever/Framework/ForeverDoorFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Framework")
	TObjectPtr<UForeverDoorFrameworkComponent> doorFramework;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UForeverPropFrameworkComponent> propFramework;

	// 房间里的灯和亮灯的窗户，见Source/Forever/Framework/ForeverRoomLightFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UForeverRoomLightFrameworkComponent> roomLightFramework;

	// 打碎窗户，见Source/Forever/Framework/ForeverWindowFrameworkComponent.md。
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UForeverWindowFrameworkComponent> windowFramework;

public:
	// jump_time：把游戏时钟快进到target(必须晚于现在)，期间的计时器/经济/事件都照常发生。画面渐黑并显示进度，
	// 每帧在预算内推进若干小步，完成后渐隐。跳的过程中再次调用被忽略。
	// onFinished(可选)在跳完、黑屏渐隐之前调用一次。返回false=没开始(正在跳/世界没生成完/target不晚于现在)，onFinished不会被调。
	bool BeginTimeSkip(const Time& target, TFunction<void()> onFinished = nullptr);
	FORCEINLINE bool IsTimeSkipping() const { return bTimeSkipping; }
	// 跳时间虚拟时钟：一条行程腿(步行/开车)在本步里提前走完后多出来的游戏秒，接着开始的下一条腿从中扣掉，
	// 这样同一步内可以连续走完多条腿。只在腿完成的到达回调期间非零。
	FORCEINLINE double GetSkipCreditSeconds() const { return skipCreditSeconds; }
	FORCEINLINE void SetSkipCreditSeconds(double seconds) { skipCreditSeconds = seconds; }
	// 跳时间进度(0..1)和说明文字，供黑屏进度条用；没在跳返回false。
	bool GetTimeSkipProgress(float& outFraction, FText& outLabel) const;
	// 上一次跳时间的分段耗时(名字->秒/次数)，跳完才有；UE测试的skip套件读它。
	const TMap<FString, double>& GetLastTimeSkipMetrics() const { return lastSkipMetrics; }

	FORCEINLINE UForeverAssetFrameworkComponent* GetAssetFramework() const { return assetFramework; }
	FORCEINLINE UForeverBuildingFrameworkComponent* GetBuildingFramework() const { return buildingFramework; }

	// BeginPlay的世界生成流程是否已经全部结束(game_start已广播完/读档的玩家与世界物品已恢复)。
	// 开局黑屏(UFadeWidget)用它判断世界是否就绪。
	FORCEINLINE bool IsInitialGenerationDone() const { return bInitialGenerationDone; }
	// 生成阶段全部执行完(game_start可能还没广播)：建筑LOD用它，开局剧情之前先把全城外壳建好。
	// 其它组件(市民/物品/门/地形LOD……)仍等IsInitialGenerationDone。
	FORCEINLINE bool IsWorldGenerated() const { return bWorldGenerated; }

	// 没包随机作用域的GetRandom抽取次数。Core是静态库、每个链接它的模块各有一份静态状态，
	// 测试模块(ForeverTest)必须通过这里读Forever模块里的那份，直接调RandomRegistry读到的是自己的副本。
	static uint64 GetUnscopedRandomDraws();

	// 开局进度条用：总格数、已完成格数、当前阶段名。每个生成阶段完成算一格；之后"加载场景外壳"(等全城建筑外壳)一格，
	// 要广播game_start时"加载并执行主线剧情"一格，最后"加载近处细节"(等IsLodSettled)一格。BeginPlay之前total为0。
	void GetLoadProgress(int32& outDone, int32& outTotal, FText& outLabel) const;
	FORCEINLINE UForeverPopulaceFrameworkComponent* GetPopulaceFramework() const { return populaceFramework; }
	FORCEINLINE UForeverRoadnetFrameworkComponent* GetRoadnetFramework() const { return roadnetFramework; }
	FORCEINLINE UForeverRoomFrameworkComponent* GetRoomFramework() const { return roomFramework; }
	FORCEINLINE UForeverSkyFrameworkComponent* GetSkyFramework() const { return skyFramework; }
	FORCEINLINE UForeverStoryFrameworkComponent* GetStoryFramework() const { return storyFramework; }
	FORCEINLINE UForeverMusicFrameworkComponent* GetMusicFramework() const { return musicFramework; }
	FORCEINLINE UForeverDeathFrameworkComponent* GetDeathFramework() const { return deathFramework; }
	FORCEINLINE UForeverTerrainFrameworkComponent* GetTerrainFramework() const { return terrainFramework; }
	FORCEINLINE UForeverLampFrameworkComponent* GetLampFramework() const { return lampFramework; }
	FORCEINLINE UForeverWeatherFrameworkComponent* GetWeatherFramework() const { return weatherFramework; }
	FORCEINLINE UForeverTrailFrameworkComponent* GetTrailFramework() const { return trailFramework; }
	FORCEINLINE UForeverRippleFrameworkComponent* GetRippleFramework() const { return rippleFramework; }
	FORCEINLINE UForeverSplashFrameworkComponent* GetSplashFramework() const { return splashFramework; }
	FORCEINLINE UForeverTrafficFrameworkComponent* GetTrafficFramework() const { return trafficFramework; }
	FORCEINLINE UForeverTrafficLightFrameworkComponent* GetTrafficLightFramework() const { return trafficLightFramework; }
	FORCEINLINE UForeverZoneFrameworkComponent* GetZoneFramework() const { return zoneFramework; }
	FORCEINLINE UForeverDoorFrameworkComponent* GetDoorFramework() const { return doorFramework; }
	FORCEINLINE UForeverPropFrameworkComponent* GetPropFramework() const { return propFramework; }
	FORCEINLINE UForeverRoomLightFrameworkComponent* GetRoomLightFramework() const { return roomLightFramework; }
	FORCEINLINE UForeverWindowFrameworkComponent* GetWindowFramework() const { return windowFramework; }
};
