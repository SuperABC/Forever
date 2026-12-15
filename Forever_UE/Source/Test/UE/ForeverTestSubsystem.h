#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "ForeverTestSubsystem.generated.h"

class AForeverFrameworkActor;
class FForeverPerfRecorder;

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

	enum class EPhase : uint8 { WaitForWorld, RunBoot, SamplePerf, CommuteSkip, CommuteRun, JunctionSettle, JunctionRun, CommuteDrain, ChangesSkipWait, TrafficRun, SaveLoadSave, SaveLoadWait, RideBoard, RideRun, SkipRun, LightsNightSkip, LightsNightRun, LightsShowcase, LightsDaySkip, LightsDayCheck, DetourSettle, DetourRun, StreamRun, Finish };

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
	// 带画面套件的详细性能：开始采样时 BeginUnits()，结束时 ReportUnits(前缀) 写各单元耗时/瓶颈/draw call/加载，再记场景规模和内存。
	void BeginUnits();
	void ReportUnits(const FString& Prefix);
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
	// streaming：飞机、停着的车、走路的市民各自的收回条件和渐显渐隐，步骤见TickStreaming。
	enum class EStreamStep : uint8 { PlaneFly, PlaneGlide, PlaneLow, CarAppear, CarFadeOut, CarFadeBack, CarGone, CitizenWalk, CitizenGone, Count };
	bool bStreamDone = false, bStreamFlowChanged = false, bStreamSawFade = false;
	EStreamStep StreamStep = EStreamStep::PlaneFly;
	double StreamStepStart = 0.0;
	TWeakObjectPtr<class AVehicleElement> StreamVehicle;
	FString StreamVehicleName;
	FVector StreamFrom = FVector::ZeroVector;
	TWeakObjectPtr<class ACitizenElement> StreamWalker;
	class Citizen* StreamCitizen = nullptr;
	class Room* StreamDestination = nullptr;
	// ride：依次搭乘飞机/火车各一段时间，记录帧时间，检查玩家一直在车上。
	TArray<FString> RideCategories;
	int32 RideIndex = 0;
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
