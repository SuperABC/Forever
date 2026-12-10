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

	enum class EPhase : uint8 { WaitForWorld, RunBoot, SamplePerf, CommuteSkip, CommuteRun, JunctionSettle, JunctionRun, CommuteDrain, ChangesSkipWait, TrafficRun, SaveLoadSave, SaveLoadWait, RideBoard, RideRun, SkipRun, DriveRun, DriveAi, Finish };

	bool Tick(float DeltaTime);
	void Check(bool bPassed, const FString& Name, const FString& Detail = FString());
	void Metric(const FString& Name, double Value, const FString& Unit = FString());
	void RunBootSuite();
	void RunComponentsSuite();
	void RunChangesSuite();
	// boot/components/changes这几个同步套件跑完之后，按选了哪些套件进入第一个要跨帧跑的套件。
	void BeginTimedSuites();
	void BeginRide();
	void TickRide(float DeltaTime);
	void BeginTraffic();
	void TickTraffic(float DeltaTime);
	void BeginCommute();
	void BeginSkip();
	void TickSkip();
	// drive：玩家上一辆指定mod id的载具(-ForeverTestDriveVehicle=)，按固定的输入序列开一遍，记位移/转角/倾斜并截图。
	void BeginDrive();
	void TickDrive(float DeltaTime);
	void DriveNextStep();
	void TickDriveAi(float DeltaTime);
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
	// components：-ForeverTestLoadClass=里列的类路径(逗号分隔)，逐个检查能加载、Actor类能生成。
	TArray<FString> LoadClassPaths;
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
	// ride：依次搭乘飞机/火车各一段时间，记录帧时间，检查玩家一直在车上。
	TArray<FString> RideCategories;
	int32 RideIndex = 0;
	double RideStart = 0.0;
	TArray<float> RideFrames;
	// skip：跳SkipDays天(-ForeverTestSkipDays=，默认15，同死亡复活)，记录总耗时和跳时间的分段耗时(AForeverFrameworkActor::GetLastTimeSkipMetrics)。
	int32 SkipDays = 15;
	double SkipStart = 0.0;
	// drive：载具mod id、当前步骤和它已经持续的时间(游戏时间)、步骤开始时的位置/朝向、这一步累计的转角和最大倾斜。
	FString DriveVehicleId;
	FString DriveVehicleName;
	int32 DriveStep = 0;
	double DriveStepTime = 0.0;
	FVector DriveStepLocation = FVector::ZeroVector;
	FVector DriveStepForward = FVector::ForwardVector;
	double DriveStepYaw = 0.0, DriveLastYaw = 0.0, DriveMaxTilt = 0.0, DriveFreeDistance = 0.0;
	FVector DrivePlayerStart = FVector::ZeroVector;
	bool bDriveFired = false, bDriveFireShot = false;
	// drive的最后一段：玩家下车后让AI开这辆车，累计行驶距离和最高速度。
	TWeakObjectPtr<class AVehicleElement> DriveAiElement;
	bool bDriveAiStarted = false;
	double DriveAiDistance = 0.0, DriveAiMaxSpeed = 0.0;
	int32 DriveActorsBeforeFire = 0;
};
