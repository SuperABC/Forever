#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "ForeverTestSubsystem.generated.h"

class AForeverFrameworkActor;
class Asset;
class Door;
class FForeverPerfRecorder;
class FForeverStackSampler;

// 带画面UE测试驱动：命令行 -ForeverTest=boot,perf [-ForeverTestOut=<dir>] [-ForeverTestPerfSeconds=30]。
// 等World关卡里的AForeverFrameworkActor生成完，按套件依次执行，写 ue_<suite>.json/.txt，最后带失败数退出进程。
UCLASS()
class UForeverTestSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	struct FCheck { FString Name; bool bPassed; FString Detail; };
	struct FMetric { FString Name; double Value; FString Unit; };

	enum class EPhase : uint8 { WaitForWorld, RunBoot, SamplePerf, NightSkip, NightSettle, NightRun, CommuteSkip, CommuteRun, JunctionSettle, JunctionRun, CommuteDrain, ChangesSkipWait, TrafficRun, SaveLoadSave, SaveLoadWait, RideSkip, RideBoard, RideRun, SkipRun, LightsNightSkip, LightsNightRun, LightsShowcase, LightsDaySkip, LightsDayCheck, DetourSettle, DetourRun, StreamRun, AssetsRun, Shots, Finish };

	bool Tick(float DeltaTime);
	void Check(bool bPassed, const FString& Name, const FString& Detail = FString());
	void Metric(const FString& Name, double Value, const FString& Unit = FString());
	void RunBootSuite();
	void RunComponentsSuite();
	void RunChangesSuite();
	// boot/components/changes这几个同步套件跑完之后，按选了哪些套件进入第一个要跨帧跑的套件。
	void BeginTimedSuites();
	void BeginStreaming();
	void TickStreaming();
	void EndStreaming();
	void NextStreamStep();
	void PlaceStreamPlayer(const FVector& Location);
	// assets：资产路径加载入口、三种类型的摆放和按距离生成、骨骼网格/Actor物品、门Actor，见ForeverTestSuites.inl。
	void BeginAssets();
	void TickAssets();
	void EndAssets();
	void BeginRide();
	void TickRide(float DeltaTime);
	void BeginTraffic();
	void TickTraffic(float DeltaTime);
	void BeginCommute();
	void BeginSkip();
	void TickSkip();
	// lights：跳到晚上，玩家被传到行驶中的车前方，检查每辆载具Actor的车灯状态=夜里&&在用、真实光源数和蓝图配置一致，截一张夜景图；
	// 再跳到白天，检查所有车灯都灭。跑完接着BeginTimedSuites里的其它套件。
	void BeginLights();
	void TickLights(float DeltaTime);
	// lights的展示环节：每种配了前大灯的载具蓝图各生成一辆停在路上，拍车头/车尾/刹车灯，见ForeverTestSuites.inl。
	void BeginLightsShowcase();
	void TickLightsShowcase();
	// 检查当前所有AVehicleElement的车灯状态是否符合预期(夜里取检查那一刻路灯组件的亮度)，返回亮着前大灯的车数；对不上的车(Actor名->说明)放进outBad。
	// 车灯在载具自己的Tick里更新，状态刚变的那一帧可能还没跟上，所以调用方隔一帧再查一次，两次都对不上才算错。
	int32 CheckVehicleLights(TMap<FString, FString>& outBad);
	// 用上一帧的可疑名单复查，两次都对不上的计入LightsMismatches并打日志。
	void ConfirmLightMismatches(const FString& Stage);
	// detour：直道上的市民要绕过停着的车，依次跑几种情形(相向相顶、一侧有墙且中间路点被车压着、终点被车压着、目的地是停车场且终点被车压着)，见ForeverTestSuites.inl。
	// 跑完接着BeginTimedSuites里的其它套件。
	void BeginDetour();
	bool SpawnDetourCase();
	void TickDetour();
	// shots：按文本脚本摆相机、换天气、截图，肉眼检查画面用，见ForeverTestShots.inl。
	void BeginShots();
	void TickShots(float DeltaTime);
	void ClearDetourCase();
	void EndDetour();
	void TickCommute(float DeltaTime);
	// junction：早高峰出门潮之后，挑经过人行横道的步行者最多的路口，把玩家放到横道一端，采样市民过马路时的帧。
	void BeginJunction();
	void TickJunction(float DeltaTime);
	// 通勤高峰之后的收尾：时间流速恢复、等异步寻路排空、写commute报告，再接ride/saveload。
	void BeginCommuteDrain();
	// 市民里此刻在走路的人数(Core推算的+Actor在走的)，只遍历指针，开销小，采样期间可以每秒调一次。
	int32 CountWalkingCitizens() const;
	void SetTimeFlow(double Ratio);
	void RunSaveLoadSave();
	void RunSaveLoadVerify();
	void BeginPerfSample();
	void EndPerfSample();
	// night：静息采样之后跳到夜里(22:00，玩家还在自己房间里)，时钟压住，等画面收敛后再采一段静息帧，指标前缀 perf.night。
	void BeginNight();
	void TickNight(float DeltaTime);
	// 静息类套件(perform/night)跑完之后接着跑哪个：night(还没跑过) -> commute/junction/traffic -> ride -> saveload。
	void BeginAfterIdle();
	// 带画面套件的详细性能：开始采样时 BeginUnits(前缀)，结束时 ReportUnits(前缀) 写各单元耗时/瓶颈/draw call/加载，再记场景规模和内存，
	// 逐帧数据另存 frames_<前缀>.csv，并出一份内存报告(memreport -full，文件名带前缀)。
	// 带 -ForeverTestDeep 时(细分用，本身有开销，帧时间数字不能当基线)：采样期间录一份 Insights 追踪 trace_<前缀>.utrace、
	// 打开 stat dumphitches(慢帧的统计树进日志)、采样第8秒截图、第12秒执行一次 ProfileGPU(GPU各阶段耗时进日志)，结束时写场景普查 scene_<前缀>.csv / lights_<前缀>.csv。
	void BeginUnits(const FString& Prefix);
	void ReportUnits(const FString& Prefix);
	void TickDeep();
	void WriteSceneCensus(const FString& Prefix);
	void WriteReport(const FString& Suite);
	void Finish();
	bool WantSuite(const FString& Name) const;
	AForeverFrameworkActor* FindFramework() const;

	FTSTicker::FDelegateHandle TickHandle;
	EPhase Phase = EPhase::WaitForWorld;
	TArray<FString> Suites;
	FString OutDir;
	double StartSeconds = 0.0;
	double WaitDeadlineSeconds = 600.0;
	double PerfSeconds = 30.0;
	double PerfStart = 0.0;
	double PerfSettleStart = 0.0;
	// perform(静息)采样期间把时钟流速压到几乎为0，结束后恢复成这个值。
	double PerfSavedFlow = 10.0;
	// 静息采样(perform/night)期间的时钟流速，默认0.001(几乎停住)；-ForeverTestIdleFlow=10 改成较快的走钟档，看"人不动、世界照常走"(太阳在转、整点有人出门)时的帧。
	double IdleFlow = 0.001;
	// perform：建筑LOD收敛之后才真正开始采样(收敛前的帧不记)。
	bool bPerfSampling = false;
	// night：是否已经跑过、阶段开始时刻。
	bool bNightDone = false;
	double NightPhaseStart = 0.0;
	// -ForeverTestDeep：细分采集。当前采样的前缀和开始时刻、这次采样是否已经做过 ProfileGPU/截图。
	bool bDeep = false;
	int32 DeepStage = 0;
	// -ForeverTestSample：采样期间另起线程对游戏线程做堆栈采样，结果写 stacks_<前缀>.txt(见 ForeverStackSampler.h)。只多一个采样线程，不开统计，帧时间接近干净基线。
	bool bSample = false;
	FForeverStackSampler* Sampler = nullptr;
	FString UnitsPrefix;
	double UnitsStart = 0.0;
	TArray<float> FrameTimes;
	TSharedPtr<FForeverPerfRecorder> PerfRecorder;
	int32 SuiteIndex = 0;
	TArray<FCheck> Checks;
	TArray<FMetric> Metrics;
	int32 TotalFailures = 0;
	// 每份 ue_<suite>.json 只写上一份报告之后新增的检查和指标(一个进程跑好几个套件，以前每份都带着前面套件的全部结果)。
	int32 ReportedChecks = 0, ReportedMetrics = 0;
	TWeakObjectPtr<AForeverFrameworkActor> Framework;
	// saveload：存档前的Core计数，读档后新世界必须一致。
	TWeakObjectPtr<AForeverFrameworkActor> FrameworkBeforeLoad;
	int32 SavedCitizens = 0, SavedBuildings = 0, SavedVehicles = 0, SavedOrganizations = 0;
	FString SavedTime;
	FString SavedRideVehicle; // 存档时坐着的多节载具和第几节，空=地图里没有
	int32 SavedRideCar = 0;
	FString SavePath;
	double LoadStartSeconds = 0.0;
	// changes：jump_time 启动的跳时间要等它跑完再写报告、进下一个套件。
	double ChangesSkipStart = 0.0;
	// commute：跳到早高峰前，再实时跑过通勤高峰，记录帧时间和异步寻路队列。
	double CommuteStartSeconds = 0.0;
	double CommutePhaseStart = 0.0;
	double CommuteLastLog = 0.0;
	double CommuteLastProgress = 0.0;
	float CommuteLastFraction = 0.f;
	int32 CommutePeakPending = 0;
	int32 CommutePeakWalking = 0;
	double CommuteLastWalkScan = 0.0;
	TArray<float> CommuteFrames;
	FString CommuteEndClock;
	// junction：选中的路口(路口Intersection节点id)、开始时刻、见过的过马路行人、同时在横道上的峰值、选路口时经过它的步行者数。
	int32 JunctionId = -1;
	double JunctionStart = 0.0, JunctionLastScan = 0.0;
	TSet<int64> JunctionCrossers;
	int32 JunctionPeakCrossing = 0, JunctionRoutedWalkers = 0;
	TArray<float> JunctionFrames;
	// traffic：跳到早高峰后让玩家(步行)每隔几秒被传到一辆在路上跑的车旁边，反复触发载具Actor的生成/销毁/物理，持续一段时间。
	double TrafficStart = 0.0, TrafficLastHop = 0.0, TrafficSeconds = 300.0;
	int32 TrafficHops = 0, TrafficPeakVehicles = 0, TrafficCursor = 0;
	TArray<float> TrafficFrames;
	// assets：当前第几步，见TickAssets。
	bool bAssetsDone = false, bAssetsFlowChanged = false;
	int32 AssetsStep = 0;
	double AssetsStepStart = 0.0;
	TArray<int32> AssetPropIds;
	TArray<int32> AssetScenePropIds; // 自己定了显示距离的三件：远、常驻、近(见ForeverTestActors.h)
	TArray<Asset*> AssetItems;
	TWeakObjectPtr<AActor> AssetsLamp;
	float AssetsSavedSpawn = 0.f, AssetsSavedDespawn = 0.f;
	Door* AssetsDoor = nullptr;
	int32 AssetsDoorAccess = 0;
	// streaming：飞机、停着的车、走路的市民各自的收回条件和渐显渐隐，步骤见TickStreaming。
	enum class EStreamStep : uint8 { PlaneFly, PlaneGlide, PlaneLow, CarAppear, CarProxy, CarFadeOut, CarFadeBack, CarPromote, CarGone, CitizenWalk, CitizenGone, RoomSwitch,
		CorpseKill, CorpseFall, CorpseGone, CorpseBack, Count };
	// streaming的最后几步(被打死的市民变成尸体、尸体按距离销毁和重新出现、复活时清掉)：挑一个市民生成出来、玩家站到旁边。挑不到返回false。
	bool BeginStreamCorpse();
	class Citizen* StreamVictim = nullptr;
	FVector StreamCorpseRest = FVector::ZeroVector;
	bool bStreamDone = false, bStreamFlowChanged = false, bStreamSawFade = false;
	EStreamStep StreamStep = EStreamStep::PlaneFly;
	double StreamStepStart = 0.0;
	TWeakObjectPtr<class AVehicleElement> StreamVehicle;
	TWeakObjectPtr<class AParkedVehicleProxy> StreamProxy; // 测停车替身：StreamVehicleName这辆车的替身
	FString StreamVehicleName;
	FVector StreamFrom = FVector::ZeroVector;
	TWeakObjectPtr<class ACitizenElement> StreamWalker;
	class Citizen* StreamCitizen = nullptr;
	class Room* StreamDestination = nullptr;
	// 相邻两个房间：公共墙上一点(StreamFrom)和从A指向B的方向，测玩家穿过去时所在房间跟着换。
	class Room* StreamRoomA = nullptr;
	class Room* StreamRoomB = nullptr;
	FVector StreamRoomDirection = FVector::ZeroVector;
	// ride：依次搭乘飞机/火车各一段时间，记录帧时间，检查玩家一直在车上。
	TArray<FString> RideCategories;
	int32 RideIndex = 0;
	// -ForeverTestRideHour=N：每次上车前先跳到N点(默认-1不跳)。把带时间的性能场景连起来跑或调高流速时，不跳的话后一段会采到黄昏/夜里。
	// RideSkippedIndex=已经为第几个类别跳过时间，RideSkipDone=跳完的时刻(等黑屏淡出再上车)。
	int32 RideHour = -1, RideSkippedIndex = -1;
	double RideSkipDone = 0.0;
	double RideStart = 0.0;
	TArray<float> RideFrames;
	// 搭乘平稳度：每帧(世界Tick和相机都更新完之后)的相机世界位置、世界帧间隔，和"载具Actor不在Core这一帧的时刻表位置上"的帧数。
	TArray<FVector> RideCamera;
	TArray<float> RideWorldDt;
	int32 RideStaleFrames = 0, RideFollowFrames = 0;
	// 搭乘期间藏起来的那个市民：姓名、Actor、上车时所在房间和位置，下车前检查调度和瞬移都没动过他。
	class Citizen* RideCitizen = nullptr;
	class Room* RideCitizenRoom = nullptr;
	TWeakObjectPtr<class ACitizenElement> RideCitizenElement;
	FVector RideCitizenLocation = FVector::ZeroVector;
	double RideSwitchTime = 0.0; // 在最后一辆上用change_control换人的时刻，过几秒检查原来的角色在回家
	// skip：跳SkipDays天(-ForeverTestSkipDays=，默认15，同死亡复活)，记录总耗时和跳时间的分段耗时(AForeverFrameworkActor::GetLastTimeSkipMetrics)。
	int32 SkipDays = 15;
	double SkipStart = 0.0;
	// lights：是否已经跑过(跑完再进BeginTimedSuites接其它套件)、阶段开始时刻、上次传送时刻、传送次数、见过的亮前大灯车数峰值、截图是否已拍。
	bool bLightsDone = false;
	double LightsPhaseStart = 0.0, LightsLastHop = 0.0;
	int32 LightsHops = 0, LightsPeakLit = 0, LightsMismatches = 0;
	// 展示环节：路上的一个点(传送时记下的行驶中车辆位置/朝向)、要展示的载具类、进度、当前生成的车、已拍张数。
	FVector LightsShowSpot = FVector::ZeroVector;
	float LightsShowYaw = 0.f;
	bool bLightsShowSpot = false;
	TArray<TObjectPtr<UClass>> LightsShowClasses;
	int32 LightsShowIndex = 0, LightsShowStep = 0, LightsShots = 0;
	double LightsShowAt = 0.0;
	TWeakObjectPtr<class AVehicleElement> LightsShowActor;
	TWeakObjectPtr<class AVehicleElement> LightsShowMeshOnly; // 展示环节最后拍的那辆拼出来的线路车
	TWeakObjectPtr<class ACameraActor> LightsShowCamera;
	TMap<FString, FString> LightsSuspects; // 上一次检查对不上、等下一帧复查的车
	bool bLightsRecheck = false;
	// detour：是否已经跑过、当前情形、直道起点和方向、阶段开始时的世界时间、市民/车各自到头用了几秒(-1=还没到)、途中两者最近的距离、参与的Actor。
	enum class EDetourCase : uint8 { HeadOn, Walled, Covered, Parking, Count };
	EDetourCase DetourCase = EDetourCase::HeadOn;
	bool bDetourDone = false;
	bool bShotsDone = false;
	TArray<TArray<FString>> ShotCommands;
	int32 ShotCursor = 0, ShotWaitFrames = 0;
	double ShotWaitUntil = 0.0, ShotHitchUntil = 0.0;
	TArray<double> ShotHitchFrames;
	// hitch这段时间里游戏线程、渲染线程、显卡各自的耗时(毫秒)累加。
	double ShotHitchGame = 0.0, ShotHitchRender = 0.0, ShotHitchGpu = 0.0;
	bool bShotWaitSkip = false, bShotPose = false;
	TMap<FString, FTransform> ShotAnchors;
	FVector ShotLocation = FVector::ZeroVector;
	// follow命令：跟拍一个正在动的Actor。先记下候选的位置，过半秒挑一个挪过地方的。
	TWeakObjectPtr<AActor> ShotFollowTarget;
	TMap<TWeakObjectPtr<AActor>, FVector> ShotFollowCandidates;
	FVector ShotFollowOffset = FVector::ZeroVector;
	double ShotFollowYaw = 0.0, ShotFollowPitch = 0.0;
	int32 ShotFollowPickFrames = 0;
	FRotator ShotRotation = FRotator::ZeroRotator;
	TWeakObjectPtr<class ACameraActor> ShotCamera;
	// shots：读引擎上一帧测到的平均场景亮度(自动曝光用的那个数)，判断画面整体有多亮用，见ForeverTestShots.inl。
	TSharedPtr<class FForeverLuminanceProbe, ESPMode::ThreadSafe> LuminanceProbe;
	FVector DetourStart = FVector::ZeroVector, DetourForward = FVector::ForwardVector;
	double DetourPhaseStart = 0.0, DetourCitizenSeconds = -1.0, DetourCarSeconds = -1.0;
	double DetourClosest = 0.0;
	bool bDetourFlowChanged = false;
	float DetourCarPose[4] = {}; // 借用的Core车原来的位姿(x,y,z,yaw)，跑完还原
	TWeakObjectPtr<class AVehicleElement> DetourCar;
	TWeakObjectPtr<class AVehicleCommandController> DetourDriver;
	TWeakObjectPtr<class ACitizenElement> DetourCitizen;
	TWeakObjectPtr<AActor> DetourWall;
	class Room* DetourHomeRoom = nullptr; // 市民原来所在的房间，Parking情形会把他记成到了停车场，跑完还原
	float DetourWallSide = 0.f;    // 墙立在哪一侧(1=前进方向右侧)
	bool bDetourOtherSide = false; // 市民是从没有墙的那一侧经过车身的
};
