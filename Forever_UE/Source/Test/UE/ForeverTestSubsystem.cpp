#include "ForeverTestSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

#include "ForeverPerfRecorder.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Framework/ForeverLampFrameworkComponent.h"
#include "map/geometry.h"
#include "traffic/junction.h"
#include "Controller/CitizenController.h"
#include "Controller/VehicleCommandController.h"
#include "Element/CitizenElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverVoiceSubsystem.h"
#include "UI/ModWidget.h"
#include "UI/FadeSubsystem.h"
#include "Mod/ForeverSaveSubsystem.h"
#include "Mod/ForeverChangeLibrary.h"
#include "Mod/ForeverModSubsystem.h"
#include "Settings/ForeverGameUserSettings.h"
#include "Input/ForeverKeyBindingSubsystem.h"
#include "Player/ForeverAudioDecode.h"
#include "Player/ForeverAudioStream.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Framework/ForeverPopulaceFrameworkComponent.h"
#include "Framework/ForeverBuildingFrameworkComponent.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "Element/VehicleElement.h"
#include "Element/StreamFadeComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "traffic/vehicle.h"
#include "populace/scheduler.h"
#include <memory>
#include "story/change.h"
#include "story/story.h"
#include "story/script.h"
#include "populace/citizen.h"
#include "map/room.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "NavigationSystem.h"

#include "common/random.h"
#include "map/map.h"
#include "map/building.h"
#include "populace/populace.h"
#include "society/society.h"
#include "society/organization.h"
#include "player/player.h"
#include "traffic/traffic.h"
#include "traffic/route.h"
#include <cmath>

DEFINE_LOG_CATEGORY_STATIC(LogForeverTest, Log, All);

bool UForeverTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// 只有命令行明确要求才创建，正常游戏零开销。
	return FString(FCommandLine::Get()).Contains(TEXT("-ForeverTest="));
}

void UForeverTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString SuiteList = TEXT("boot");
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTest="), SuiteList, false);
	SuiteList.ParseIntoArray(Suites, TEXT(","));
	OutDir = FPaths::ProjectSavedDir() / TEXT("TestReports/ue");
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestOut="), OutDir);
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestPerfSeconds="), PerfSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestSkipDays="), SkipDays);
	IFileManager::Get().MakeDirectory(*OutDir, true);
	StartSeconds = FPlatformTime::Seconds();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UForeverTestSubsystem::Tick), 0.0f);
	// 引擎只在有consumer时才每帧分析各单元耗时，正常游戏不挂(这个子系统只在测试时创建)。
	PerfRecorder = MakeShared<FForeverPerfRecorder>();
	if (GEngine) GEngine->AddPerformanceDataConsumer(PerfRecorder);
	UE_LOG(LogForeverTest, Log, TEXT("ForeverTest active: suites=%s out=%s"), *SuiteList, *OutDir);
}

void UForeverTestSubsystem::Deinitialize()
{
	if (GEngine && PerfRecorder) GEngine->RemovePerformanceDataConsumer(PerfRecorder);
	PerfRecorder.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UForeverTestSubsystem::WantSuite(const FString& Name) const
{
	return Suites.Contains(Name) || Suites.Contains(TEXT("all"));
}

void UForeverTestSubsystem::Check(bool bPassed, const FString& Name, const FString& Detail)
{
	Checks.Add({ Name, bPassed, Detail });
	if (!bPassed) {
		TotalFailures++;
		UE_LOG(LogForeverTest, Error, TEXT("[FAIL] %s %s"), *Name, *Detail);
	}
}

void UForeverTestSubsystem::Metric(const FString& Name, double Value, const FString& Unit)
{
	Metrics.Add({ Name, Value, Unit });
}

AForeverFrameworkActor* UForeverTestSubsystem::FindFramework() const
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AForeverFrameworkActor> It(World); It; ++It) return *It;
	return nullptr;
}

bool UForeverTestSubsystem::Tick(float DeltaTime)
{
	const double Elapsed = FPlatformTime::Seconds() - StartSeconds;
	switch (Phase) {
	case EPhase::WaitForWorld: {
		AForeverFrameworkActor* Actor = FindFramework();
		if (Actor && Actor->IsInitialGenerationDone()) {
			Framework = Actor;
			Metric(TEXT("boot.seconds"), Elapsed, TEXT("s"));
			Phase = EPhase::RunBoot;
		}
		else if (Elapsed > WaitDeadlineSeconds) {
			Check(false, TEXT("world generated within the timeout"), FString::Printf(TEXT("%.0fs; started with the test config path as the only argument (or on /Game/Levels/World)? a failed start is logged by AForeverMenuController"), Elapsed));
			WriteReport(TEXT("boot"));
			Finish();
		}
		break;
	}
	case EPhase::RunBoot:
		if (WantSuite(TEXT("boot"))) {
			RunBootSuite();
			WriteReport(TEXT("boot"));
		}
		if (WantSuite(TEXT("components"))) {
			RunComponentsSuite();
			WriteReport(TEXT("components"));
		}
		if (WantSuite(TEXT("changes"))) {
			RunChangesSuite();
			// jump_time 会启动一次跳时间(要等黑屏渐变和分步推进)：等它结束再写报告、接下一个套件。
			if (Framework.IsValid() && Framework->IsTimeSkipping()) {
				ChangesSkipStart = FPlatformTime::Seconds();
				Phase = EPhase::ChangesSkipWait;
				break;
			}
			WriteReport(TEXT("changes"));
		}
		BeginTimedSuites();
		break;
	case EPhase::ChangesSkipWait: {
		const double Waited = FPlatformTime::Seconds() - ChangesSkipStart;
		const bool bSkipping = Framework.IsValid() && Framework->IsTimeSkipping();
		if (bSkipping && Waited < 300.0) break;
		Metric(TEXT("change.jump_time.skip_seconds"), Waited, TEXT("s"));
		Check(!bSkipping, TEXT("changes: the time skip started by jump_time finishes"), FString::Printf(TEXT("%.0fs"), Waited));
		WriteReport(TEXT("changes"));
		BeginTimedSuites();
		break;
	}
	case EPhase::RideBoard:
	case EPhase::RideRun:
		TickRide(DeltaTime);
		break;
	case EPhase::CommuteSkip:
	case EPhase::CommuteRun:
	case EPhase::CommuteDrain:
	case EPhase::JunctionSettle:
	case EPhase::JunctionRun:
		TickCommute(DeltaTime);
		break;
	case EPhase::TrafficRun:
		TickTraffic(DeltaTime);
		break;
	case EPhase::SkipRun:
		TickSkip();
		break;
	case EPhase::LightsNightSkip:
	case EPhase::LightsNightRun:
	case EPhase::LightsShowcase:
	case EPhase::LightsDaySkip:
	case EPhase::LightsDayCheck:
		TickLights(DeltaTime);
		break;
	case EPhase::DetourSettle:
	case EPhase::DetourRun:
		TickDetour();
		break;
	case EPhase::StreamRun:
		TickStreaming();
		break;
	case EPhase::SaveLoadSave:
		RunSaveLoadSave();
		break;
	case EPhase::SaveLoadWait: {
		// 读档会重开World关卡：旧的框架Actor销毁，新的生成完成后才能校验。
		AForeverFrameworkActor* Actor = FindFramework();
		if (Actor && Actor != FrameworkBeforeLoad.Get() && Actor->IsInitialGenerationDone()) {
			Framework = Actor;
			RunSaveLoadVerify();
			WriteReport(TEXT("saveload"));
			Phase = EPhase::Finish;
		}
		else if (FPlatformTime::Seconds() - LoadStartSeconds > WaitDeadlineSeconds) {
			Check(false, TEXT("saveload: world restored within the timeout"));
			WriteReport(TEXT("saveload"));
			Phase = EPhase::Finish;
		}
		break;
	}
	case EPhase::SamplePerf:
		// 先等建筑LOD收敛(最多60秒)：开局生成/LOD切换的卡顿不算空闲基线。
		if (Framework.IsValid() && Framework->GetBuildingFramework() && !Framework->GetBuildingFramework()->IsLodSettled()
			&& FPlatformTime::Seconds() - PerfSettleStart < 60.0) {
			PerfStart = FPlatformTime::Seconds();
			BeginUnits();
			break;
		}
		FrameTimes.Add(DeltaTime);
		if (FPlatformTime::Seconds() - PerfStart >= PerfSeconds) {
			EndPerfSample();
			WriteReport(TEXT("perform"));
			if (WantSuite(TEXT("commute")) || WantSuite(TEXT("junction")) || WantSuite(TEXT("traffic"))) { Phase = EPhase::CommuteSkip; BeginCommute(); }
			else if (WantSuite(TEXT("ride"))) BeginRide();
			else Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
		}
		break;
	case EPhase::Finish:
		Finish();
		break;
	}
	return true;
}

void UForeverTestSubsystem::BeginTimedSuites()
{
	// lights跑完会把bLightsDone置true再回到这里，接着跑下面选了的套件。
	if (WantSuite(TEXT("lights")) && !bLightsDone) {
		BeginLights();
	}
	else if (WantSuite(TEXT("streaming")) && !bStreamDone) {
		BeginStreaming();
	}
	else if (WantSuite(TEXT("detour")) && !bDetourDone) {
		BeginDetour();
	}
	else if (WantSuite(TEXT("skip"))) {
		BeginSkip();
	}
	else if (WantSuite(TEXT("perform"))) {
		BeginPerfSample();
		Phase = EPhase::SamplePerf;
	}
	else if (WantSuite(TEXT("commute")) || WantSuite(TEXT("junction")) || WantSuite(TEXT("traffic"))) {
		Phase = EPhase::CommuteSkip;
		BeginCommute();
	}
	else if (WantSuite(TEXT("ride"))) {
		BeginRide();
	}
	else if (WantSuite(TEXT("saveload"))) {
		Phase = EPhase::SaveLoadSave;
	}
	else {
		Phase = EPhase::Finish;
	}
}

void UForeverTestSubsystem::RunBootSuite()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	Check(Actor != nullptr, TEXT("framework actor exists"));
	if (!Actor) return;

	Check(Actor->GetMap() && Actor->GetPopulace() && Actor->GetSociety() && Actor->GetTraffic(), TEXT("all Core domains are generated"));
	if (Actor->GetMap()) {
		const int32 Buildings = static_cast<int32>(Actor->GetMap()->GetBuildings().size());
		Metric(TEXT("core.buildings"), Buildings);
		Check(Buildings > 0, TEXT("core has buildings"));
	}
	if (Actor->GetPopulace()) {
		Metric(TEXT("core.citizens"), static_cast<double>(Actor->GetPopulace()->GetCitizens().size()));
		Check(!Actor->GetPopulace()->GetCitizens().empty(), TEXT("core has citizens"));
	}
	if (Actor->GetTraffic()) Metric(TEXT("core.vehicles"), static_cast<double>(Actor->GetTraffic()->GetVehicles().size()));

	// 线路站间规划点有限且连续、开局账本为0：CoreTest world套件查(同一份config的Core生成，CheckRouteLegGeometry逐行相同)。

	// 没包随机作用域的抽取必须为0(行为不固定的信号)。
	Check(AForeverFrameworkActor::GetUnscopedRandomDraws() == 0, TEXT("no GetRandom outside a random scope"),
		FString::Printf(TEXT("%llu draws"), static_cast<unsigned long long>(AForeverFrameworkActor::GetUnscopedRandomDraws())));

	// 场景里各类Actor数量(按类名分组，写进指标便于看回归)。
	TMap<FString, int32> ByClass;
	UWorld* World = Actor->GetWorld();
	for (TActorIterator<AActor> It(World); It; ++It) ByClass.FindOrAdd(It->GetClass()->GetName())++;
	for (const TPair<FString, int32>& Pair : ByClass) Metric(TEXT("actors.") + Pair.Key, Pair.Value);
	Metric(TEXT("actors.total"), static_cast<double>(World->GetActorCount()));

	const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
	Metric(TEXT("memory.used_physical"), static_cast<double>(Stats.UsedPhysical) / (1024.0 * 1024.0), TEXT("MB"));
}

// perform = 开局静息：玩家(开局被分到的市民)站在房间里，时钟几乎停住(流速0.001，10秒现实=0.6秒游戏)，
// 不会有计时器触发、没人出门，只剩渲染和每帧固定开销。开局是07:00，不停时钟的话默认流速10秒就是100分钟，会跑进08:00的出门潮。
void UForeverTestSubsystem::BeginPerfSample()
{
	if (AForeverFrameworkActor* Actor = Framework.Get(); Actor && Actor->GetPlayer()) {
		PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 10.0);
		SetTimeFlow(0.001);
		UWorld* World = Actor->GetWorld();
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const ACitizenElement* Element = Controller ? Cast<ACitizenElement>(Controller->GetPawn()) : nullptr;
		const Room* PlayerRoom = Element && Element->GetCitizen() ? Element->GetCitizen()->GetCurrentRoom() : nullptr;
		Check(PlayerRoom != nullptr, TEXT("perf: the player starts inside a room"),
			PlayerRoom ? UTF8_TO_TCHAR(PlayerRoom->GetAddress().c_str()) : (Element ? TEXT("controlled citizen has no current room") : TEXT("player is not a citizen")));
	}
	FrameTimes.Reset();
	BeginUnits();
	PerfStart = FPlatformTime::Seconds();
	PerfSettleStart = PerfStart;
	UE_LOG(LogForeverTest, Log, TEXT("perf sampling %.0fs of idle frames"), PerfSeconds);
}

void UForeverTestSubsystem::EndPerfSample()
{
	if (FrameTimes.Num() == 0) { ReportUnits(TEXT("perf.idle")); SetTimeFlow(PerfSavedFlow); return; } // 帧数够不够由ReportUnits的"收到逐帧数据"查
	TArray<float> Sorted = FrameTimes;
	Sorted.Sort();
	double Sum = 0;
	int32 Over100 = 0; // >33ms的帧数见ReportUnits的perf.idle.slow.frames
	for (float T : Sorted) { Sum += T; if (T > 0.1f) Over100++; }
	auto Percentile = [&](double P) { return static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * P))]) * 1000.0; };
	Metric(TEXT("perf.idle.frames"), Sorted.Num());
	Metric(TEXT("perf.idle.avg"), Sum / Sorted.Num() * 1000.0, TEXT("ms"));
	Metric(TEXT("perf.idle.p50"), Percentile(0.50), TEXT("ms"));
	Metric(TEXT("perf.idle.p95"), Percentile(0.95), TEXT("ms"));
	Metric(TEXT("perf.idle.p99"), Percentile(0.99), TEXT("ms"));
	Metric(TEXT("perf.idle.max"), static_cast<double>(Sorted.Last()) * 1000.0, TEXT("ms"));
	Metric(TEXT("perf.idle.over100ms"), Over100);
	// 站着不动时不该有100ms以上的卡顿(首版阈值，基线稳定后收紧)。
	Check(Over100 == 0, TEXT("perf: no idle frame over 100ms"), FString::Printf(TEXT("%d frames"), Over100));
	ReportUnits(TEXT("perf.idle"));
	Metric(TEXT("perf.idle.walking_citizens"), CountWalkingCitizens());
	SetTimeFlow(PerfSavedFlow);
}

void UForeverTestSubsystem::BeginUnits()
{
	if (PerfRecorder) PerfRecorder->Begin();
}

void UForeverTestSubsystem::ReportUnits(const FString& Prefix)
{
	if (!PerfRecorder) return;
	const int32 Frames = PerfRecorder->Report(Prefix, [this](const FString& Name, double Value, const FString& Unit) { Metric(Name, Value, Unit); });
	// 带画面跑时引擎每帧都该交来一份分析；收不到说明consumer没挂上，各单元的指标全是空的。
	Check(Frames > 10, Prefix + TEXT(": engine per-unit frame data collected"), FString::FromInt(Frames));

	// 采样结束时的场景规模和内存，和上面的耗时对照着看(帧慢了是不是因为Actor多了)。
	if (AForeverFrameworkActor* Actor = Framework.Get()) {
		if (UWorld* World = Actor->GetWorld()) {
			int32 Citizens = 0, Vehicles = 0;
			for (TActorIterator<ACitizenElement> It(World); It; ++It) Citizens++;
			for (TActorIterator<AVehicleElement> It(World); It; ++It) Vehicles++;
			Metric(Prefix + TEXT(".scene.actors"), World->GetActorCount());
			Metric(Prefix + TEXT(".scene.citizen_actors"), Citizens);
			Metric(Prefix + TEXT(".scene.vehicle_actors"), Vehicles);
		}
	}
	const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
	Metric(Prefix + TEXT(".memory.used_physical"), static_cast<double>(Stats.UsedPhysical) / (1024.0 * 1024.0), TEXT("MB"));
	Metric(Prefix + TEXT(".memory.peak_used_physical"), static_cast<double>(Stats.PeakUsedPhysical) / (1024.0 * 1024.0), TEXT("MB"));
}

void UForeverTestSubsystem::WriteReport(const FString& Suite)
{
	int32 Failed = 0;
	for (int32 i = ReportedChecks; i < Checks.Num(); i++) if (!Checks[i].bPassed) Failed++;
	FString Json = FString::Printf(TEXT("{\n  \"suite\": \"ue_%s\",\n  \"passed\": %d,\n  \"failed\": %d,\n  \"checks\": [\n"), *Suite,
		Checks.Num() - ReportedChecks - Failed, Failed);
	// ReplaceCharWithEscapedChar把单引号也转成\'，这在JSON里不合法(整份报告会读不出来)，转完再换回来。
	auto JsonEscape = [](const FString& Text) { return Text.ReplaceCharWithEscapedChar().Replace(TEXT("\\'"), TEXT("'")); };
	for (int32 i = ReportedChecks; i < Checks.Num(); i++) {
		Json += FString::Printf(TEXT("    {\"name\": \"%s\", \"passed\": %s, \"detail\": \"%s\"}%s\n"), *JsonEscape(Checks[i].Name),
			Checks[i].bPassed ? TEXT("true") : TEXT("false"), *JsonEscape(Checks[i].Detail), i + 1 < Checks.Num() ? TEXT(",") : TEXT(""));
	}
	Json += TEXT("  ],\n  \"metrics\": [\n");
	for (int32 i = ReportedMetrics; i < Metrics.Num(); i++) {
		Json += FString::Printf(TEXT("    {\"name\": \"%s\", \"value\": %f, \"unit\": \"%s\"}%s\n"), *Metrics[i].Name, Metrics[i].Value, *Metrics[i].Unit,
			i + 1 < Metrics.Num() ? TEXT(",") : TEXT(""));
	}
	Json += TEXT("  ]\n}\n");
	ReportedChecks = Checks.Num();
	ReportedMetrics = Metrics.Num();
	FFileHelper::SaveStringToFile(Json, *(OutDir / FString::Printf(TEXT("ue_%s.json"), *Suite)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UForeverTestSubsystem::Finish()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	UE_LOG(LogForeverTest, Log, TEXT("ForeverTest finished: %d checks, %d failed"), Checks.Num(), TotalFailures);
	FPlatformMisc::RequestExitWithStatus(true, TotalFailures > 0 ? 1 : 0);
}

#include "ForeverTestSuites.inl"
