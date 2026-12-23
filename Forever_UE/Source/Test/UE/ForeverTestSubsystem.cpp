#include "ForeverTestSubsystem.h"
#include "ForeverTestActors.h"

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
#include "ForeverStackSampler.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"
#include "SceneViewExtension.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Element/DoorElement.h"
#include "Element/AssetElement.h"
#include "Mod/ModAssetSubsystem.h"
#include "Animation/SkeletalMeshActor.h"
#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverPropFrameworkComponent.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverWindowFrameworkComponent.h"
#include "Kismet/GameplayStatics.h"
#include "map/door.h"
#include "player/asset.h"
#include "player/asset_factory.h"
#include "player/asset_mod.h"
#include "Framework/ForeverLampFrameworkComponent.h"
#include "map/geometry.h"
#include "traffic/junction.h"
#include "Controller/CitizenController.h"
#include "Controller/VehicleCommandController.h"
#include "Element/CitizenElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Player/ForeverPlayerController.h"
#include "Water/WaterQuery.h"
#include "Water/WaterWave.h"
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
#include "Element/ParkedVehicleProxy.h"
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
#include "ProfilingDebugging/TraceAuxiliary.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Engine/GameViewportClient.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectIterator.h"
#include "RHI.h"

#include "common/random.h"
#include "map/map.h"
#include "map/building.h"
#include "populace/populace.h"
#include "society/society.h"
#include "society/ledger.h"
#include "populace/demography.h"
#include "Player/ForeverDamage.h"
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
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestIdleFlow="), IdleFlow);
	bDeep = FParse::Param(FCommandLine::Get(), TEXT("ForeverTestDeep"));
	bSample = FParse::Param(FCommandLine::Get(), TEXT("ForeverTestSample"));
	if (bSample) Sampler = new FForeverStackSampler();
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
	delete Sampler;
	Sampler = nullptr;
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
	TickDeep();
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
		// 没跑完时把卡在哪带上：跳到了多少、全局时间倍率(世界被冻结时是0.0001，黑屏渐变走不动)、黑屏有没有盖住(盖住了才开始推进)。
		FString SkipDetail = FString::Printf(TEXT("%.0fs"), Waited);
		if (bSkipping) {
			float Fraction = 0.f;
			FText Label;
			Framework->GetTimeSkipProgress(Fraction, Label);
			const UFadeSubsystem* Fade = GetGameInstance() ? GetGameInstance()->GetSubsystem<UFadeSubsystem>() : nullptr;
			SkipDetail += FString::Printf(TEXT(", progress %.0f%% (%s), time dilation %.4f, black screen %s"), Fraction * 100.f, *Label.ToString(),
				UGameplayStatics::GetGlobalTimeDilation(Framework.Get()), Fade && Fade->IsHeldBlack() ? TEXT("held") : TEXT("not held"));
		}
		Check(!bSkipping, TEXT("changes: the time skip started by jump_time finishes"), SkipDetail);
		WriteReport(TEXT("changes"));
		BeginTimedSuites();
		break;
	}
	case EPhase::RideSkip:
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
	case EPhase::NightSkip:
	case EPhase::NightSettle:
	case EPhase::NightRun:
		TickNight(DeltaTime);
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
	case EPhase::Shots:
		TickShots(DeltaTime);
		break;
	case EPhase::DetourSettle:
	case EPhase::DetourRun:
		TickDetour();
		break;
	case EPhase::StreamRun:
		TickStreaming();
		break;
	case EPhase::AssetsRun:
		TickAssets();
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
		// 先等建筑LOD收敛(最多60秒)：开局生成/LOD切换的卡顿不算空闲基线，收敛后才开始记帧。
		if (!bPerfSampling) {
			if (Framework.IsValid() && Framework->GetBuildingFramework() && !Framework->GetBuildingFramework()->IsLodSettled()
				&& FPlatformTime::Seconds() - PerfSettleStart < 60.0) break;
			bPerfSampling = true;
			PerfStart = FPlatformTime::Seconds();
			BeginUnits(TEXT("perf.idle"));
			break;
		}
		FrameTimes.Add(DeltaTime);
		if (FPlatformTime::Seconds() - PerfStart >= PerfSeconds) {
			EndPerfSample();
			WriteReport(TEXT("perform"));
			BeginAfterIdle();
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
	if (Suites.Contains(TEXT("shots")) && !bShotsDone) {
		BeginShots();
	}
	else if (WantSuite(TEXT("lights")) && !bLightsDone) {
		BeginLights();
	}
	else if (WantSuite(TEXT("streaming")) && !bStreamDone) {
		BeginStreaming();
	}
	else if (WantSuite(TEXT("assets")) && !bAssetsDone) {
		BeginAssets();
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
	else {
		BeginAfterIdle();
	}
}

void UForeverTestSubsystem::BeginAfterIdle()
{
	if (WantSuite(TEXT("night")) && !bNightDone) {
		BeginNight();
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
		SetTimeFlow(IdleFlow);
		UWorld* World = Actor->GetWorld();
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const ACitizenElement* Element = Controller ? Cast<ACitizenElement>(Controller->GetPawn()) : nullptr;
		const Room* PlayerRoom = Element && Element->GetCitizen() ? Element->GetCitizen()->GetCurrentRoom() : nullptr;
		Check(PlayerRoom != nullptr, TEXT("perf: the player starts inside a room"),
			PlayerRoom ? UTF8_TO_TCHAR(PlayerRoom->GetAddress().c_str()) : (Element ? TEXT("controlled citizen has no current room") : TEXT("player is not a citizen")));
	}
	FrameTimes.Reset();
	bPerfSampling = false;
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

void UForeverTestSubsystem::BeginUnits(const FString& Prefix)
{
	UnitsPrefix = Prefix;
	UnitsStart = FPlatformTime::Seconds();
	DeepStage = 0;
	if (bDeep) {
		// 每段采样单独一份追踪文件：之后用 UnrealInsights -ExecOnAnalysisCompleteCmd="TimingInsights.ExportTimerStatistics ..." 导出各计时器的统计。
		// 游戏线程上各Tick函数的名字要命令行带 -statnamedevents 才会进追踪。
		const FString TracePath = OutDir / (TEXT("trace_") + Prefix + TEXT(".utrace"));
		FTraceAuxiliary::Start(FTraceAuxiliary::EConnectionType::File, *TracePath, TEXT("cpu,gpu,frame,bookmark,region"));
		// 采样段打一个区域：文件开头会混进开始前缓存的一段事件(开局加载等)，导出时用 -region="ForeverTest sample" 只统计这一段。
		TRACE_BEGIN_REGION(TEXT("ForeverTest sample"));
		// 慢帧(游戏线程或渲染线程超过30ms)的统计树打进日志。
		GHitchThresholdMS = 30.f;
		if (GEngine) GEngine->Exec(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr, TEXT("stat dumphitches -start"));
	}
	if (PerfRecorder) PerfRecorder->Begin();
	if (Sampler) Sampler->Start();
}

void UForeverTestSubsystem::TickDeep()
{
	if (!bDeep || DeepStage >= 2 || !PerfRecorder || !PerfRecorder->IsActive()) return;
	const double Since = FPlatformTime::Seconds() - UnitsStart;
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (DeepStage == 0 && Since >= 8.0) {
		DeepStage = 1;
		FScreenshotRequest::RequestScreenshot(OutDir / (TEXT("shot_") + UnitsPrefix + TEXT(".png")), /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
	}
	else if (DeepStage == 1 && Since >= 12.0) {
		DeepStage = 2;
		UE_LOG(LogForeverTest, Display, TEXT("ForeverTest deep: ProfileGPU for %s"), *UnitsPrefix);
		if (GEngine) {
			GEngine->Exec(World, TEXT("r.ProfileGPU.ShowUI 0"));
			GEngine->Exec(World, TEXT("ProfileGPU"));
		}
	}
}

void UForeverTestSubsystem::ReportUnits(const FString& Prefix)
{
	if (!PerfRecorder) return;
	UWorld* GameWorld = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (bDeep) {
		TRACE_END_REGION(TEXT("ForeverTest sample"));
		FTraceAuxiliary::Stop();
		if (GEngine) GEngine->Exec(GameWorld, TEXT("stat dumphitches -stop"));
		WriteSceneCensus(Prefix);
	}
	if (Sampler && Sampler->IsRunning()) Metric(Prefix + TEXT(".sampler.samples"), Sampler->StopAndDump(OutDir / (TEXT("stacks_") + Prefix + TEXT(".txt"))));
	PerfRecorder->SaveCsv(OutDir / (TEXT("frames_") + Prefix + TEXT(".csv")));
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
	Metric(Prefix + TEXT(".scene.uobjects"), GUObjectArray.GetObjectArrayNumMinusAvailable());
	if (GEngine && GEngine->GameViewport) {
		FVector2D Size(0, 0);
		GEngine->GameViewport->GetViewportSize(Size);
		Metric(Prefix + TEXT(".viewport.width"), Size.X, TEXT("px"));
		Metric(Prefix + TEXT(".viewport.height"), Size.Y, TEXT("px"));
	}
	const double MB = 1024.0 * 1024.0;
	const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
	Metric(Prefix + TEXT(".memory.used_physical"), static_cast<double>(Stats.UsedPhysical) / MB, TEXT("MB"));
	Metric(Prefix + TEXT(".memory.peak_used_physical"), static_cast<double>(Stats.PeakUsedPhysical) / MB, TEXT("MB"));
	Metric(Prefix + TEXT(".memory.used_virtual"), static_cast<double>(Stats.UsedVirtual) / MB, TEXT("MB"));
	Metric(Prefix + TEXT(".memory.peak_used_virtual"), static_cast<double>(Stats.PeakUsedVirtual) / MB, TEXT("MB"));
	if (GDynamicRHI) {
		// 贴图显存：流式贴图和非流式贴图各占多少，贴图池多大(-nullrhi 下全是0或-1)。
		FTextureMemoryStats Tex;
		RHIGetTextureMemoryStats(Tex);
		Metric(Prefix + TEXT(".vram.dedicated_total"), static_cast<double>(Tex.DedicatedVideoMemory) / MB, TEXT("MB"));
		Metric(Prefix + TEXT(".vram.texture_streaming"), static_cast<double>(Tex.StreamingMemorySize) / MB, TEXT("MB"));
		Metric(Prefix + TEXT(".vram.texture_non_streaming"), static_cast<double>(Tex.NonStreamingMemorySize) / MB, TEXT("MB"));
		Metric(Prefix + TEXT(".vram.texture_pool"), static_cast<double>(Tex.TexturePoolSize) / MB, TEXT("MB"));
	}
	// 完整内存报告(对象按类统计、RHI资源、贴图/网格清单)，写到 Saved/Profiling/MemReports 下，文件名带前缀。会先做一次GC，所以放在采样结束之后。
	if (GEngine && GDynamicRHI && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))) {
		GEngine->Exec(GameWorld, *FString::Printf(TEXT("memreport -full NAME=%s"), *Prefix.Replace(TEXT("."), TEXT("_"))));
	}
}

// 场景普查(只在 -ForeverTestDeep 时做)：当前世界里所有已注册的图元组件，按(所属Actor类, 组件类, 资产, 是否Nanite, 是否投影, 是否可见, 可移动性, 有无碰撞, 是否用了动态材质实例)分组，
// 写每组的组件数、实例数、单个实例的三角形数(LOD0和Nanite)、最大绘制距离、实例剔除距离；光源另写一份。用来回答"哪些东西没走Nanite/没合成ISM""同屏多少光源"。
void UForeverTestSubsystem::WriteSceneCensus(const FString& Prefix)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World) return;
	struct FGroup {
		int32 Components = 0;
		int64 Instances = 0;
		int32 TrisLod0 = 0, TrisNanite = 0, Lods = 0, Materials = 0;
		float MaxDraw = 0.f;
		int32 EndCull = 0;
	};
	TMap<FString, FGroup> Groups;
	int32 Primitives = 0, Mids = 0, WithCollision = 0, NonNaniteStatic = 0;
	int64 TotalInstances = 0;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It) {
		UPrimitiveComponent* Comp = *It;
		if (!Comp || Comp->GetWorld() != World || !Comp->IsRegistered() || Comp->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) continue;
		FString Asset = TEXT("-");
		bool bNanite = false;
		int32 TrisLod0 = 0, TrisNanite = 0, Lods = 0;
		int64 Instances = 1;
		int32 EndCull = 0;
		if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Comp)) {
			if (const UStaticMesh* Mesh = Static->GetStaticMesh()) {
				Asset = Mesh->GetPathName();
				bNanite = Mesh->HasValidNaniteData();
				Lods = Mesh->GetNumLODs();
				TrisLod0 = Lods > 0 ? Mesh->GetNumTriangles(0) : 0;
				TrisNanite = bNanite ? Mesh->GetNumNaniteTriangles() : 0;
			}
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Comp)) {
				Instances = Instanced->GetInstanceCount();
				EndCull = Instanced->InstanceEndCullDistance;
			}
		}
		else if (const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(Comp)) {
			if (const USkinnedAsset* Mesh = Skinned->GetSkinnedAsset()) {
				Asset = Mesh->GetPathName();
				if (const FSkeletalMeshRenderData* Data = Mesh->GetResourceForRendering()) {
					Lods = Data->LODRenderData.Num();
					TrisLod0 = Lods > 0 ? Data->LODRenderData[0].GetTotalFaces() : 0;
				}
			}
		}
		const int32 NumMaterials = Comp->GetNumMaterials();
		bool bMid = false;
		for (int32 I = 0; I < NumMaterials; I++) if (Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(I))) { bMid = true; Mids++; }
		const bool bCollision = Comp->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
		const AActor* Owner = Comp->GetOwner();
		const FString Key = FString::Printf(TEXT("%s,%s,%s,%d,%d,%d,%d,%d,%d"), Owner ? *Owner->GetClass()->GetName() : TEXT("-"), *Comp->GetClass()->GetName(), *Asset,
			bNanite ? 1 : 0, Comp->CastShadow ? 1 : 0, Comp->IsVisible() ? 1 : 0, static_cast<int32>(Comp->Mobility.GetValue()), bCollision ? 1 : 0, bMid ? 1 : 0);
		FGroup& G = Groups.FindOrAdd(Key);
		G.Components++;
		G.Instances += Instances;
		G.TrisLod0 = TrisLod0;
		G.TrisNanite = TrisNanite;
		G.Lods = Lods;
		G.Materials = NumMaterials;
		G.MaxDraw = FMath::Max(G.MaxDraw, Comp->CachedMaxDrawDistance);
		G.EndCull = FMath::Max(G.EndCull, EndCull);
		Primitives++;
		TotalInstances += Instances;
		if (bCollision) WithCollision++;
		if (Asset != TEXT("-") && !bNanite && Comp->IsVisible() && Cast<UStaticMeshComponent>(Comp)) NonNaniteStatic++;
	}
	FString Text = TEXT("owner_class,component_class,asset,nanite,cast_shadow,visible,mobility,collision,dynamic_material,components,instances,tris_lod0,tris_nanite,lods,materials,max_draw_distance,instance_end_cull\n");
	for (const TPair<FString, FGroup>& Pair : Groups) {
		const FGroup& G = Pair.Value;
		Text += FString::Printf(TEXT("%s,%d,%lld,%d,%d,%d,%d,%.0f,%d\n"), *Pair.Key, G.Components, G.Instances, G.TrisLod0, G.TrisNanite, G.Lods, G.Materials, G.MaxDraw, G.EndCull);
	}
	FFileHelper::SaveStringToFile(Text, *(OutDir / (TEXT("scene_") + Prefix + TEXT(".csv"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Metric(Prefix + TEXT(".census.primitive_components"), Primitives);
	Metric(Prefix + TEXT(".census.instances"), static_cast<double>(TotalInstances));
	Metric(Prefix + TEXT(".census.components_with_collision"), WithCollision);
	Metric(Prefix + TEXT(".census.non_nanite_static_components"), NonNaniteStatic);
	Metric(Prefix + TEXT(".census.dynamic_material_slots"), Mids);

	TMap<FString, int32> Lights;
	int32 LocalVisible = 0, LocalShadowed = 0;
	for (TObjectIterator<ULightComponent> It; It; ++It) {
		ULightComponent* Light = *It;
		if (!Light || Light->GetWorld() != World || !Light->IsRegistered() || Light->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) continue;
		const ULocalLightComponent* Local = Cast<ULocalLightComponent>(Light);
		const bool bOn = Light->IsVisible() && Light->Intensity > 0.f;
		if (Local && bOn) { LocalVisible++; if (Light->CastShadows) LocalShadowed++; }
		const AActor* Owner = Light->GetOwner();
		Lights.FindOrAdd(FString::Printf(TEXT("%s,%s,%d,%d,%d,%.0f,%.1f"), Owner ? *Owner->GetClass()->GetName() : TEXT("-"), *Light->GetClass()->GetName(),
			bOn ? 1 : 0, Light->CastShadows ? 1 : 0, static_cast<int32>(Light->Mobility.GetValue()), Local ? Local->AttenuationRadius : 0.f, Light->Intensity))++;
	}
	FString LightText = TEXT("owner_class,light_class,on,cast_shadows,mobility,attenuation_radius,intensity,count\n");
	for (const TPair<FString, int32>& Pair : Lights) LightText += FString::Printf(TEXT("%s,%d\n"), *Pair.Key, Pair.Value);
	FFileHelper::SaveStringToFile(LightText, *(OutDir / (TEXT("lights_") + Prefix + TEXT(".csv"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Metric(Prefix + TEXT(".census.local_lights_on"), LocalVisible);
	Metric(Prefix + TEXT(".census.local_lights_shadowed"), LocalShadowed);
}

// night = 夜里静息：perform 之后跳到22:00(玩家操控的市民不会被日程挪走，还在自己房间里)，时钟压住，等画面收敛(曝光/Lumen/路灯)后采样。
// 和白天静息比的是夜景的开销：路灯、车灯、亮着的窗、星空月光。
namespace {
	constexpr int32 kNightHour = 22;
	constexpr double kNightSettleSeconds = 15.0;
}

void UForeverTestSubsystem::BeginNight()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPlayer()) {
		Check(false, TEXT("night: framework available"));
		WriteReport(TEXT("night"));
		bNightDone = true;
		BeginAfterIdle();
		return;
	}
	PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 10.0);
	Time Target = *Actor->GetPlayer()->GetTime();
	Target.SetTime(kNightHour, 0, 0, 0);
	if (!(*Actor->GetPlayer()->GetTime() < Target)) Target.AddDays(1);
	Check(Actor->BeginTimeSkip(Target), TEXT("night: time skip to 22:00 started"));
	NightPhaseStart = FPlatformTime::Seconds();
	Phase = EPhase::NightSkip;
}

void UForeverTestSubsystem::TickNight(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPlayer()) { Phase = EPhase::Finish; return; }
	const double Now = FPlatformTime::Seconds();
	switch (Phase) {
	case EPhase::NightSkip:
		if (Actor->IsTimeSkipping()) {
			if (Now - NightPhaseStart < 900.0) return;
			Check(false, TEXT("night: time skip finishes within 900s"));
			WriteReport(TEXT("night"));
			bNightDone = true;
			BeginAfterIdle();
			return;
		}
		Metric(TEXT("night.skip_seconds"), Now - NightPhaseStart, TEXT("s"));
		SetTimeFlow(IdleFlow);
		NightPhaseStart = Now;
		Phase = EPhase::NightSettle;
		return;
	case EPhase::NightSettle: {
		const bool bLodSettled = !Actor->GetBuildingFramework() || Actor->GetBuildingFramework()->IsLodSettled();
		if (Now - NightPhaseStart < kNightSettleSeconds || (!bLodSettled && Now - NightPhaseStart < 60.0)) return;
		UWorld* World = Actor->GetWorld();
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const ACitizenElement* Element = Controller ? Cast<ACitizenElement>(Controller->GetPawn()) : nullptr;
		const Room* PlayerRoom = Element && Element->GetCitizen() ? Element->GetCitizen()->GetCurrentRoom() : nullptr;
		Check(PlayerRoom != nullptr, TEXT("night: the player is inside a room"),
			PlayerRoom ? UTF8_TO_TCHAR(PlayerRoom->GetAddress().c_str()) : (Element ? TEXT("controlled citizen has no current room") : TEXT("player is not a citizen")));
		const float Brightness = Actor->GetLampFramework() ? Actor->GetLampFramework()->GetBrightness() : 0.f;
		Metric(TEXT("night.lamp_brightness"), Brightness);
		Check(Brightness > 0.f, TEXT("night: street lamps are on"), UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()));
		FrameTimes.Reset();
		BeginUnits(TEXT("perf.night"));
		PerfStart = Now;
		Phase = EPhase::NightRun;
		return;
	}
	case EPhase::NightRun: {
		FrameTimes.Add(DeltaTime);
		if (Now - PerfStart < PerfSeconds) return;
		int32 Over100 = 0;
		for (float T : FrameTimes) if (T > 0.1f) Over100++;
		Metric(TEXT("perf.night.over100ms"), Over100);
		Check(Over100 == 0, TEXT("night: no idle frame over 100ms"), FString::Printf(TEXT("%d frames"), Over100));
		ReportUnits(TEXT("perf.night"));
		Metric(TEXT("perf.night.walking_citizens"), CountWalkingCitizens());
		SetTimeFlow(PerfSavedFlow);
		WriteReport(TEXT("night"));
		bNightDone = true;
		BeginAfterIdle();
		return;
	}
	default:
		return;
	}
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
#include "ForeverTestShots.inl"
