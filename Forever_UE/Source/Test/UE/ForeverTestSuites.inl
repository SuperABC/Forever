// 包含在 ForeverTestSubsystem.cpp 末尾：components 与 saveload 套件。

void UForeverTestSubsystem::RunComponentsSuite()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor) return;
	UWorld* World = Actor->GetWorld();

	int32 BuildingActors = 0, CitizenActors = 0, DirectionalLights = 0, MovableLights = 0;
	for (TActorIterator<AActor> It(World); It; ++It) {
		const FString ClassName = It->GetClass()->GetName();
		if (ClassName == TEXT("BuildingElement")) BuildingActors++;
		else if (ClassName == TEXT("CitizenElement")) CitizenActors++;
		if (ADirectionalLight* Light = Cast<ADirectionalLight>(*It)) {
			DirectionalLights++;
			if (Light->GetLightComponent() && Light->GetLightComponent()->Mobility == EComponentMobility::Movable) MovableLights++;
		}
	}
	if (Actor->GetMap()) {
		// 0层且没有自定义模型的建筑(空地/只有植被)按设计不生成Element，同UForeverBuildingFrameworkComponent::GenerateBuildings。
		int32 CoreBuildings = 0, EmptyBuildings = 0;
		for (const auto& [Name, Building] : Actor->GetMap()->GetBuildings()) {
			if (!Building) continue;
			if (Building->GetBasementCount() + Building->GetLayerCount() == 0 && Building->GetDecorations().empty()) EmptyBuildings++;
			else CoreBuildings++;
		}
		Check(BuildingActors == CoreBuildings, TEXT("components: one BuildingElement per Core building with floors or a custom mesh"),
			FString::Printf(TEXT("%d actors vs %d buildings (%d empty skipped)"), BuildingActors, CoreBuildings, EmptyBuildings));
	}
	// 市民按距离流式生成：静止的玩家周围不该堆出大量Actor。
	Check(CitizenActors <= 64, TEXT("components: streamed citizen actors stay bounded"), FString::FromInt(CitizenActors));
	Check(DirectionalLights == 0 || MovableLights == DirectionalLights, TEXT("components: every directional light is Movable"),
		FString::Printf(TEXT("%d of %d"), MovableLights, DirectionalLights));
	// UE导航系统已禁用，全部寻路走Core导航图。
	Check(UNavigationSystemV1::GetCurrent(World) == nullptr, TEXT("components: UE NavigationSystem is disabled"));
	APlayerController* Controller = World->GetFirstPlayerController();
	Check(Controller != nullptr && Controller->GetPawn() != nullptr, TEXT("components: the player controller possesses a pawn"));
	Check(Actor->GetPlayer() != nullptr && Actor->GetPlayer()->GetTime() != nullptr, TEXT("components: Core player clock exists"));
	Check(Actor->GetTerrainFramework() && Actor->GetRoadnetFramework() && Actor->GetTrafficFramework() && Actor->GetPopulaceFramework()
		&& Actor->GetBuildingFramework() && Actor->GetDoorFramework() && Actor->GetStoryFramework() && Actor->GetSkyFramework(),
		TEXT("components: all framework components are present"));

	// 对话语音(UForeverVoiceSubsystem)：UE资产路径能加载、找不到的文件/空串返回空。
	// (文件解码WAV/OGG没有常驻的测试文件，2026-11-27用演示文件在UE里验证过，见ForeverVoiceSubsystem.md。)
	UForeverVoiceSubsystem* Voices = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UForeverVoiceSubsystem>() : nullptr;
	Check(Voices != nullptr, TEXT("components: voice subsystem available"));
	if (Voices) {
		Check(Voices->ResolveVoice(TEXT("/Game/Asset/Sound/camera")) != nullptr, TEXT("components: a voice given as a UE asset path loads"));
		Check(Voices->ResolveVoice(TEXT("voice_does_not_exist.ogg")) == nullptr && Voices->ResolveVoice(FString()) == nullptr,
			TEXT("components: a missing or empty voice resolves to nothing"));
	}

	// 蓝图脚本接口(UForeverChangeLibrary)：任意Actor直接执行Change并读到自己的局部变量；写错的Change文本被拒绝且不崩；
	// 不属于任何脚本的Actor发不出事件。用玩家Pawn当调用者(它不是载具/物品，也不是spawn_actor生成的，所以没有所属脚本)。
	if (Controller && Controller->GetPawn() && Actor->GetStory() && Actor->GetStory()->GetGlobalScript()) {
		APawn* Pawn = Controller->GetPawn();
		UForeverChangeLibrary::SetLocalNumber(Pawn, TEXT("test_value"), 42.f);
		UForeverChangeLibrary::SetLocalVector(Pawn, TEXT("test_point"), FVector(1.f, 2.f, 3.f));
		const bool bApplied = UForeverChangeLibrary::ApplyChange(Pawn, TEXT(
			"[ { \"type\": \"set_value\", \"variable\": \"change_library_number\", \"value\": \"$$local.test_value + 1\" },"
			"  { \"type\": \"set_value\", \"variable\": \"change_library_y\", \"value\": \"$$local.test_point.y\" } ]"));
		const ValueType* Number = Actor->GetStory()->GetGlobalScript()->FindValue("change_library_number");
		const ValueType* PointY = Actor->GetStory()->GetGlobalScript()->FindValue("change_library_y");
		Check(bApplied && Number && ToDouble(*Number) == 43.0 && PointY && ToDouble(*PointY) == 2.0,
			TEXT("components: an actor applies Changes directly and reads its own locals"),
			FString::Printf(TEXT("applied %d number %s y %s"), bApplied ? 1 : 0,
				Number ? UTF8_TO_TCHAR(ToString(*Number).c_str()) : TEXT("missing"), PointY ? UTF8_TO_TCHAR(ToString(*PointY).c_str()) : TEXT("missing")));
		Check(!UForeverChangeLibrary::ApplyChange(Pawn, TEXT("{ \"type\": \"no_such_change\" }"))
			&& !UForeverChangeLibrary::ApplyChange(Pawn, TEXT("not json")),
			TEXT("components: a malformed Change text is rejected without executing anything"));
		Check(!UForeverChangeLibrary::SendScriptEvent(Pawn, TEXT("test")),
			TEXT("components: an actor that belongs to no script cannot send actor_event"));
		UForeverChangeLibrary::ClearLocals(Pawn);
	}

	// 没有mod的pak因为蓝图接口版本不一致被拒绝挂载(只有打包版会挂pak；编辑器下这张表总是空的)。
	if (UForeverModSubsystem* ModSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UForeverModSubsystem>() : nullptr) {
		FString Rejected;
		for (const auto& Pair : ModSubsystem->GetRejectedPaks()) Rejected += Pair.Value + TEXT("; ");
		Check(ModSubsystem->GetRejectedPaks().Num() == 0, TEXT("components: no mod pak was rejected for its blueprint interface version"), Rejected);
	}

	// -ForeverTestLoadClass=<类路径>[,<类路径>...]：这些类(一般是mod插件里的蓝图，如/Test/X/BP_Y.BP_Y_C)能加载；是Actor的还要能生成出来。
	// 用来确认mod的蓝图在这个进程里可用(编辑器下挂的是插件目录，打包版挂的是mod的pak)。不带这个参数就什么都不查。
	for (const FString& ClassPath : LoadClassPaths) {
		UClass* Loaded = LoadObject<UClass>(nullptr, *ClassPath, nullptr, LOAD_NoWarn);
		Check(Loaded != nullptr, FString::Printf(TEXT("components: class %s loads"), *ClassPath));
		if (!Loaded || !Loaded->IsChildOf(AActor::StaticClass())) continue;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Location = (Controller && Controller->GetPawn() ? Controller->GetPawn()->GetActorLocation() : FVector::ZeroVector) + FVector(0.0, 0.0, 5000.0);
		AActor* Spawned = World->SpawnActor<AActor>(Loaded, Location, FRotator::ZeroRotator, Params);
		Check(Spawned != nullptr, FString::Printf(TEXT("components: an actor of class %s spawns"), *ClassPath),
			Spawned ? FString::Printf(TEXT("parent %s"), *GetNameSafe(Loaded->GetSuperClass())) : FString());
		if (Spawned) Spawned->Destroy();
	}
}

void UForeverTestSubsystem::RunSaveLoadSave()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UGameInstance* GameInstance = GetGameInstance();
	UForeverSaveSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UForeverSaveSubsystem>() : nullptr;
	if (!Actor || !SaveSubsystem) {
		Check(false, TEXT("saveload: save subsystem available"));
		WriteReport(TEXT("saveload"));
		Phase = EPhase::Finish;
		return;
	}
	SavedCitizens = static_cast<int32>(Actor->GetPopulace()->GetCitizens().size());
	SavedBuildings = static_cast<int32>(Actor->GetMap()->GetBuildings().size());
	SavedVehicles = static_cast<int32>(Actor->GetTraffic()->GetVehicles().size());
	SavedOrganizations = static_cast<int32>(Actor->GetSociety()->GetOrganizations().size());
	SavedTime = UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str());

	SavePath = OutDir / TEXT("test_save.fsav");
	FString Error;
	const double SaveStart = FPlatformTime::Seconds();
	const bool bSaved = SaveSubsystem->SaveToFile(SavePath, Error);
	Metric(TEXT("saveload.save_seconds"), FPlatformTime::Seconds() - SaveStart, TEXT("s"));
	Check(bSaved, TEXT("saveload: SaveToFile succeeds"), Error);
	if (!bSaved) {
		WriteReport(TEXT("saveload"));
		Phase = EPhase::Finish;
		return;
	}
	Metric(TEXT("saveload.file_bytes"), static_cast<double>(IFileManager::Get().FileSize(*SavePath)), TEXT("B"));

	FrameworkBeforeLoad = Actor;
	LoadStartSeconds = FPlatformTime::Seconds();
	const bool bRequested = SaveSubsystem->RequestLoad(SavePath, Error);
	Check(bRequested, TEXT("saveload: RequestLoad accepts the save"), Error);
	if (!bRequested) {
		WriteReport(TEXT("saveload"));
		Phase = EPhase::Finish;
		return;
	}
	Phase = EPhase::SaveLoadWait;
}

void UForeverTestSubsystem::RunSaveLoadVerify()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	Metric(TEXT("saveload.load_seconds"), FPlatformTime::Seconds() - LoadStartSeconds, TEXT("s"));
	if (!Actor || !Actor->GetPopulace() || !Actor->GetMap() || !Actor->GetTraffic() || !Actor->GetSociety()) {
		Check(false, TEXT("saveload: restored world has all Core domains"));
		return;
	}
	const int32 Citizens = static_cast<int32>(Actor->GetPopulace()->GetCitizens().size());
	Check(Citizens == SavedCitizens, TEXT("saveload: citizen count survives"), FString::Printf(TEXT("%d vs %d"), Citizens, SavedCitizens));
	Check(static_cast<int32>(Actor->GetMap()->GetBuildings().size()) == SavedBuildings, TEXT("saveload: building count survives"));
	Check(static_cast<int32>(Actor->GetTraffic()->GetVehicles().size()) == SavedVehicles, TEXT("saveload: vehicle count survives"));
	Check(static_cast<int32>(Actor->GetSociety()->GetOrganizations().size()) == SavedOrganizations, TEXT("saveload: organization count survives"));
	Check(Actor->GetSociety()->GetLedger().Total() == 0, TEXT("saveload: ledger total is zero after load"));
	const FString RestoredTime = UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str());
	Check(RestoredTime.Left(10) == SavedTime.Left(10), TEXT("saveload: game date survives"), SavedTime + TEXT(" vs ") + RestoredTime);
}

// commute：跳到出门潮前一分钟(08:59，岗位脚本的leave_home计时器在08:00/09:00/10:00整点触发，09:00那一波人最多)，
// 时间流速调到1(现实1秒=游戏1分钟)，采样CommuteSampleSeconds秒：09:00整点一大批市民同时寻路出门，记帧、异步寻路队列峰值、在路上的人数峰值。
// 市民走路按现实时间走(和时间流速无关)，所以采样结束时路上还有大量步行者，junction接着用。
// 以前是07:50出发、流速60(现实1秒=游戏1小时)跑到09:00：实际只采到1秒多，而且在09:00那一波出门之前就结束了。
namespace {
	constexpr int32 kCommuteSkipHour = 8, kCommuteSkipMinute = 59;
	constexpr double kCommuteFlow = 1.0;
	constexpr double kCommuteMinSampleSeconds = 20.0;
	constexpr double kJunctionSettleSeconds = 5.0;
	// 路口采样至少这么久(现实秒)：市民走路按现实时间，约1.4m/s，太短的话附近的人还没走到横道。
	constexpr double kJunctionMinSampleSeconds = 30.0;
	// 选路口时只数路线上这个距离(UE单位，沿路线)以内就要过横道的步行者。
	constexpr double kJunctionApproachDistance = 4000.0;
	constexpr float kTestWorldScale = 1000.f; // 地图单位 -> UE单位(和POPULACE_WORLD_SCALE/ROAD_WORLD_SCALE一致)
}

void UForeverTestSubsystem::SetTimeFlow(double Ratio)
{
	if (AForeverFrameworkActor* Actor = Framework.Get()) {
		if (Actor->GetPlayer()) Actor->GetPlayer()->GetSettings().Set(GlobalSettings::kTimeFlowRatio, ValueType(Ratio));
	}
}

int32 UForeverTestSubsystem::CountWalkingCitizens() const
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPopulace()) return 0;
	UForeverPopulaceFrameworkComponent* PopulaceFramework = Actor->FindComponentByClass<UForeverPopulaceFrameworkComponent>();
	int32 Walking = 0;
	for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
		if (!C) continue;
		if (C->IsWalking()) { Walking++; continue; }
		ACitizenElement* Element = PopulaceFramework ? PopulaceFramework->FindActiveCitizen(C) : nullptr;
		if (Element && Element->GetWalkDestination()) Walking++;
	}
	return Walking;
}

void UForeverTestSubsystem::BeginCommute()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPlayer()) {
		Check(false, TEXT("commute: framework available"));
		WriteReport(TEXT("commute"));
		Phase = EPhase::Finish;
		return;
	}
	Time target = *Actor->GetPlayer()->GetTime();
	target.SetTime(kCommuteSkipHour, kCommuteSkipMinute, 0, 0);
	if (!(*Actor->GetPlayer()->GetTime() < target)) target.AddDays(1);
	CommutePhaseStart = FPlatformTime::Seconds();
	CommuteLastLog = 0.0;
	CommuteLastFraction = 0.f;
	CommuteLastProgress = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Display, TEXT("ForeverTest commute: begin skip %s -> %s"), UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()), UTF8_TO_TCHAR(target.ToString(true, true).c_str()));
	Actor->BeginTimeSkip(target);
	Check(Actor->IsTimeSkipping(), TEXT("commute: time skip to 08:59 started"));
}

void UForeverTestSubsystem::TickCommute(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor) { Phase = EPhase::Finish; return; }
	const double Now = FPlatformTime::Seconds();
	const double CommuteSampleSeconds = FMath::Max(PerfSeconds, kCommuteMinSampleSeconds);
	switch (Phase) {
	case EPhase::CommuteSkip:
		if (Actor->IsTimeSkipping()) {
			UGameInstance* GI = Actor->GetGameInstance();
			UFadeSubsystem* Fade = GI ? GI->GetSubsystem<UFadeSubsystem>() : nullptr;
			float Fraction = 0.f; FText Label;
			Actor->GetTimeSkipProgress(Fraction, Label);
			const bool bHeldBlack = Fade && Fade->IsHeldBlack();
			// 看门狗：进度没动且黑屏没盖上(跳时间在等黑屏，而黑屏没出现)，60秒就判失败并留下现场，不空等到总超时。
			if (Fraction > CommuteLastFraction + 1e-6f || bHeldBlack) { CommuteLastFraction = Fraction; CommuteLastProgress = Now; }
			if (Now - CommuteLastLog >= 10.0) {
				CommuteLastLog = Now;
				UE_LOG(LogTemp, Display, TEXT("ForeverTest commute: skipping %.1f%% after %.0fs, game time %s, frame %.0fms, fade %s, held black %d"),
					Fraction * 100.f, Now - CommutePhaseStart, UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()), DeltaTime * 1000.0,
					Fade ? TEXT("present") : TEXT("missing"), bHeldBlack ? 1 : 0);
			}
			if (Now - CommuteLastProgress > 60.0) {
				Check(false, TEXT("commute: time skip makes progress"), FString::Printf(TEXT("no progress for 60s: %.1f%%, game time %s, fade %s, held black %d"),
					Fraction * 100.f, UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()), Fade ? TEXT("present") : TEXT("missing"), bHeldBlack ? 1 : 0));
				UE_LOG(LogTemp, Error, TEXT("ForeverTest commute: time skip stalled (fade %s, held black %d)"), Fade ? TEXT("present") : TEXT("missing"), bHeldBlack ? 1 : 0);
				WriteReport(TEXT("commute"));
				Phase = EPhase::Finish;
				break;
			}
		}
		if (!Actor->IsTimeSkipping()) {
			Metric(TEXT("commute.skip_seconds"), Now - CommutePhaseStart, TEXT("s"));
			if (!WantSuite(TEXT("commute")) && !WantSuite(TEXT("junction")) && WantSuite(TEXT("traffic"))) { BeginTraffic(); break; }
			SetTimeFlow(kCommuteFlow);
			CommuteFrames.Reset();
			BeginUnits();
			CommutePeakPending = CommutePeakWalking = 0;
			CommuteLastWalkScan = 0.0;
			CommutePhaseStart = Now;
			Phase = EPhase::CommuteRun;
		}
		else if (Now - CommutePhaseStart > 900.0) {
			Check(false, TEXT("commute: time skip finishes within 900s"));
			WriteReport(TEXT("commute"));
			Phase = EPhase::Finish;
		}
		break;
	case EPhase::CommuteRun: {
		CommuteFrames.Add(DeltaTime);
		CommutePeakPending = FMath::Max(CommutePeakPending, UForeverPopulaceFrameworkComponent::GetPendingPathfindingTasks());
		if (Now - CommuteLastWalkScan >= 1.0) {
			CommuteLastWalkScan = Now;
			CommutePeakWalking = FMath::Max(CommutePeakWalking, CountWalkingCitizens());
		}
		if (Now - CommutePhaseStart < CommuteSampleSeconds) break;
		CommuteEndClock = UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str());
		TArray<float> Sorted = CommuteFrames;
		Sorted.Sort();
		if (Sorted.Num() > 0) {
			double Sum = 0;
			int32 Over100 = 0, Over250 = 0;
			for (float T : Sorted) { Sum += T; if (T > 0.1f) Over100++; if (T > 0.25f) Over250++; }
			auto Percentile = [&](double P) { return static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * P))]) * 1000.0; };
			Metric(TEXT("commute.frames"), Sorted.Num());
			Metric(TEXT("commute.avg"), Sum / Sorted.Num() * 1000.0, TEXT("ms"));
			Metric(TEXT("commute.p95"), Percentile(0.95), TEXT("ms"));
			Metric(TEXT("commute.p99"), Percentile(0.99), TEXT("ms"));
			Metric(TEXT("commute.max"), static_cast<double>(Sorted.Last()) * 1000.0, TEXT("ms"));
			Metric(TEXT("commute.over100ms"), Over100);
			Metric(TEXT("commute.over250ms"), Over250);
			Check(Sorted.Last() < 1.0f, TEXT("commute: no frame over 1s during the morning rush"), FString::Printf(TEXT("max %.0fms"), Sorted.Last() * 1000.0));
		}
		ReportUnits(TEXT("commute"));
		Metric(TEXT("commute.peak_pending_pathfinding"), CommutePeakPending);
		Metric(TEXT("commute.peak_walking_citizens"), CommutePeakWalking);
		Time nine = *Actor->GetPlayer()->GetTime();
		nine.SetTime(9, 0, 0, 0);
		Check(!(*Actor->GetPlayer()->GetTime() < nine), TEXT("commute: the sample covers the 09:00 leave-home wave"), CommuteEndClock);
		// 出门潮真的发生了：采样期间同时在路上的人不是0(全城没人出门说明岗位脚本/计时器没生效，这个场景就白测了)。
		Check(CommutePeakWalking > 0, TEXT("commute: citizens are walking during the rush"), FString::Printf(TEXT("peak %d walking"), CommutePeakWalking));
		BeginCommuteDrain();
		break;
	}
	case EPhase::CommuteDrain:
		if (UForeverPopulaceFrameworkComponent::GetPendingPathfindingTasks() == 0 || Now - CommutePhaseStart > 60.0) {
			const int32 Left = UForeverPopulaceFrameworkComponent::GetPendingPathfindingTasks();
			Metric(TEXT("commute.drain_seconds"), Now - CommutePhaseStart, TEXT("s"));
			Check(Left == 0, TEXT("commute: async pathfinding queue drains after the rush"), FString::Printf(TEXT("%d tasks left"), Left));
			Check(Actor->GetSociety()->GetLedger().Total() == 0, TEXT("commute: ledger total is zero after the rush"));
			WriteReport(TEXT("commute"));
			if (WantSuite(TEXT("junction"))) BeginJunction();
			else if (WantSuite(TEXT("ride"))) BeginRide();
			else Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
		}
		break;
	case EPhase::JunctionSettle:
	case EPhase::JunctionRun:
		TickJunction(DeltaTime);
		break;
	default:
		break;
	}
}

void UForeverTestSubsystem::BeginCommuteDrain()
{
	SetTimeFlow(10.0);
	CommutePhaseStart = FPlatformTime::Seconds();
	Phase = EPhase::CommuteDrain;
}

// junction：出门潮之后(路上还有大量步行者)，用每个在走的市民的剩余路线找出"接下来要过它的人行横道的人数"最多的路口，
// 把玩家放到这个路口人数最多的那条横道的一端(人行道上)，等kJunctionSettleSeconds秒让附近的市民Actor流式生成出来，
// 再采样PerfSeconds秒。采样期间数持有这个路口横道的行人(JunctionTraffic::GetCrosswalkHolders)：见过的不同行人数、同时在横道上的峰值。
void UForeverTestSubsystem::BeginJunction()
{
	auto Fail = [this](const FString& Name, const FString& Detail) {
		Check(false, Name, Detail);
		WriteReport(TEXT("junction"));
		if (WantSuite(TEXT("ride"))) BeginRide();
		else Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
	};
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	UForeverPopulaceFrameworkComponent* PopulaceFramework = Actor ? Actor->FindComponentByClass<UForeverPopulaceFrameworkComponent>() : nullptr;
	JunctionTraffic* Junctions = Actor && Actor->GetTrafficFramework() ? Actor->GetTrafficFramework()->GetJunctionTraffic() : nullptr;
	if (!Actor || !Controller || !Controller->GetPawn() || !PopulaceFramework || !Junctions || !Actor->GetPopulace()) {
		Fail(TEXT("junction: framework, player pawn and junction traffic available"), FString());
		return;
	}

	// 每个在走的市民，沿剩余路线往前kJunctionApproachDistance以内，第一段正好是人行横道的，给那个路口和那条横道各记一人。
	// 只数"快走到横道的人"：路线更远处才过横道的人，采样的这点时间里走不到；而且只有玩家附近的市民有Actor，Actor才真的按横道放行过马路。
	TMap<int32, int32> WalkersByJunction;
	TMap<const Connection*, int32> WalkersByCrosswalk;
	TArray<FVector> Path;
	for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
		if (!C || !PopulaceFramework->GetRoutePath(C, Path)) continue;
		double Along = 0.0;
		for (int32 I = 0; I + 1 < Path.Num() && Along <= kJunctionApproachDistance; I++) {
			const Connection* Crosswalk = Junctions->FindCrosswalk(Path[I].X / kTestWorldScale, Path[I].Y / kTestWorldScale,
				Path[I + 1].X / kTestWorldScale, Path[I + 1].Y / kTestWorldScale);
			Along += FVector::Dist2D(Path[I], Path[I + 1]);
			if (!Crosswalk) continue;
			const int32 Id = Junctions->GetJunctionId(Crosswalk);
			if (Id < 0) continue;
			WalkersByJunction.FindOrAdd(Id)++;
			WalkersByCrosswalk.FindOrAdd(Crosswalk)++;
			break;
		}
	}
	JunctionId = -1;
	JunctionRoutedWalkers = 0;
	for (const TPair<int32, int32>& Pair : WalkersByJunction) {
		if (Pair.Value > JunctionRoutedWalkers) { JunctionRoutedWalkers = Pair.Value; JunctionId = Pair.Key; }
	}
	Metric(TEXT("junction.candidate_junctions"), WalkersByJunction.Num());
	Metric(TEXT("junction.routed_walkers"), JunctionRoutedWalkers);
	if (JunctionId < 0) {
		Fail(TEXT("junction: some walking citizen's route crosses a crosswalk"), FString::Printf(TEXT("%d walking citizens"), CountWalkingCitizens()));
		return;
	}
	const Connection* Best = nullptr;
	int32 BestCount = -1;
	for (const JunctionTraffic::CrosswalkHolders& Item : Junctions->GetCrosswalkHolders(JunctionId, 0.0)) {
		const int32* Count = WalkersByCrosswalk.Find(Item.connection);
		if (Count && *Count > BestCount) { BestCount = *Count; Best = Item.connection; }
	}
	if (!Best) {
		Fail(TEXT("junction: the chosen junction has a crosswalk"), FString::FromInt(JunctionId));
		return;
	}
	// 横道起点是人行道上的锚点(带路面高度)，玩家脚底放在这里，胶囊中心再抬半高。
	const Node Anchor = Best->GetStart();
	APawn* Pawn = Controller->GetPawn();
	float HalfHeight = 100.f;
	if (ACharacter* Character = Cast<ACharacter>(Pawn)) HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet(Anchor.GetX() * kTestWorldScale, Anchor.GetY() * kTestWorldScale, Anchor.GetZ() * kTestWorldScale);
	Pawn->SetActorLocation(Feet + FVector(0.f, 0.f, HalfHeight + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogTemp, Display, TEXT("ForeverTest junction: junction %d, %d walkers routed through it, player at %s"), JunctionId, JunctionRoutedWalkers, *Feet.ToString());

	JunctionCrossers.Reset();
	JunctionPeakCrossing = 0;
	JunctionFrames.Reset();
	JunctionStart = JunctionLastScan = FPlatformTime::Seconds();
	Phase = EPhase::JunctionSettle;
}

void UForeverTestSubsystem::TickJunction(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	JunctionTraffic* Junctions = Actor && Actor->GetTrafficFramework() ? Actor->GetTrafficFramework()->GetJunctionTraffic() : nullptr;
	if (!Actor || !Junctions) {
		Check(false, TEXT("junction: junction traffic still available"));
		WriteReport(TEXT("junction"));
		Phase = EPhase::Finish;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Phase == EPhase::JunctionSettle) {
		if (Now - JunctionStart < kJunctionSettleSeconds) return;
		BeginUnits();
		JunctionStart = JunctionLastScan = Now;
		Phase = EPhase::JunctionRun;
		return;
	}
	JunctionFrames.Add(DeltaTime);
	if (Now - JunctionLastScan >= 0.2) {
		JunctionLastScan = Now;
		int32 OnCrosswalks = 0;
		for (const JunctionTraffic::CrosswalkHolders& Item : Junctions->GetCrosswalkHolders(JunctionId, Actor->GetTrafficFramework()->GetTrafficClock())) {
			OnCrosswalks += Item.pedestrians.size();
			for (int64_t Entity : Item.pedestrians) JunctionCrossers.Add(Entity);
		}
		JunctionPeakCrossing = FMath::Max(JunctionPeakCrossing, OnCrosswalks);
	}
	if (Now - JunctionStart < FMath::Max(PerfSeconds, kJunctionMinSampleSeconds)) return;

	TArray<float> Sorted = JunctionFrames;
	Sorted.Sort();
	if (Sorted.Num() > 0) {
		double Sum = 0;
		for (float T : Sorted) Sum += T;
		Metric(TEXT("junction.frames"), Sorted.Num());
		Metric(TEXT("junction.avg"), Sum / Sorted.Num() * 1000.0, TEXT("ms"));
		Metric(TEXT("junction.p99"), static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * 0.99))]) * 1000.0, TEXT("ms"));
		Metric(TEXT("junction.max"), static_cast<double>(Sorted.Last()) * 1000.0, TEXT("ms"));
		Check(Sorted.Last() < 1.0f, TEXT("junction: no frame over 1s while citizens cross"), FString::Printf(TEXT("max %.0fms"), Sorted.Last() * 1000.0));
	}
	ReportUnits(TEXT("junction"));
	Metric(TEXT("junction.crossing_pedestrians"), JunctionCrossers.Num());
	Metric(TEXT("junction.peak_on_crosswalks"), JunctionPeakCrossing);
	Metric(TEXT("junction.signal_active"), Junctions->IsSignalActive(JunctionId) ? 1 : 0);
	// 这个场景要测的就是"有人在过马路"：一个都没看到说明选的路口/时间不对，或市民Actor没有走横道。
	Check(JunctionCrossers.Num() > 0, TEXT("junction: citizens crossed the junction during the sample"),
		FString::Printf(TEXT("junction %d, %d routed walkers"), JunctionId, JunctionRoutedWalkers));
	WriteReport(TEXT("junction"));
	if (WantSuite(TEXT("ride"))) BeginRide();
	else Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
}

// ride：把玩家放上飞机/火车(搭乘模式，车自己按Core时刻表跑)，实时采样PerfSeconds秒的帧时间，再下车。
// 世界里没有这类可搭乘载具(config没启用对应mod)判失败。
void UForeverTestSubsystem::BeginRide()
{
	RideCategories = { TEXT("plane"), TEXT("train") };
	RideIndex = 0;
	Phase = EPhase::RideBoard;
}

void UForeverTestSubsystem::TickRide(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Actor || !Controller || !Actor->GetTrafficFramework() || !Actor->GetTraffic()) {
		Check(false, TEXT("ride: framework and player controller available"));
		WriteReport(TEXT("ride"));
		Phase = EPhase::Finish;
		return;
	}
	if (Phase == EPhase::RideBoard) {
		if (RideIndex >= RideCategories.Num()) {
			WriteReport(TEXT("ride"));
			Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
			return;
		}
		const FString Category = RideCategories[RideIndex];
		FString Found;
		for (const auto& [Name, Vehicle] : Actor->GetTraffic()->GetVehicles()) {
			if (!Vehicle || FString(UTF8_TO_TCHAR(Vehicle->GetCategory().c_str())) != Category) continue;
			const FString VehicleName = UTF8_TO_TCHAR(Name.c_str());
			ATransitVehicleElement* Element = Actor->GetTrafficFramework()->FindTransitElement(VehicleName);
			if (Element && Element->CanBoard()) { Found = VehicleName; break; }
		}
		if (Found.IsEmpty()) {
			// 搭乘火车/飞机是要覆盖的场景之一：config里没有可搭乘的这类载具就判失败，不悄悄跳过。
			Metric(TEXT("ride.") + Category + TEXT(".available"), 0);
			Check(false, TEXT("ride: a boardable ") + Category + TEXT(" exists"));
			RideIndex++;
			return;
		}
		Actor->GetTrafficFramework()->ApplyBoardVehicle(Found, Controller);
		const bool bOnBoard = Cast<ATransitVehicleElement>(Controller->GetPawn()) != nullptr;
		Check(bOnBoard, TEXT("ride: boarded a ") + Category, Found);
		if (!bOnBoard) { RideIndex++; return; }
		Metric(TEXT("ride.") + Category + TEXT(".available"), 1);
		RideFrames.Reset();
		BeginUnits();
		RideStart = FPlatformTime::Seconds();
		Phase = EPhase::RideRun;
		return;
	}
	// RideRun
	RideFrames.Add(DeltaTime);
	if (FPlatformTime::Seconds() - RideStart < PerfSeconds) return;
	const FString Category = RideCategories[RideIndex];
	TArray<float> Sorted = RideFrames;
	Sorted.Sort();
	double Sum = 0;
	for (float T : Sorted) Sum += T;
	if (Sorted.Num() > 0) {
		Metric(TEXT("ride.") + Category + TEXT(".avg"), Sum / Sorted.Num() * 1000.0, TEXT("ms"));
		Metric(TEXT("ride.") + Category + TEXT(".p99"), static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * 0.99))]) * 1000.0, TEXT("ms"));
		Metric(TEXT("ride.") + Category + TEXT(".max"), static_cast<double>(Sorted.Last()) * 1000.0, TEXT("ms"));
		Check(Sorted.Last() < 1.0f, TEXT("ride: no frame over 1s while riding a ") + Category, FString::Printf(TEXT("max %.0fms"), Sorted.Last() * 1000.0));
	}
	ReportUnits(TEXT("ride.") + Category);
	Check(Cast<ATransitVehicleElement>(Controller->GetPawn()) != nullptr, TEXT("ride: still aboard the ") + Category + TEXT(" after the sample"));
	Actor->GetTrafficFramework()->ApplyLeaveVehicle(FString(), Controller, true);
	Check(Cast<ATransitVehicleElement>(Controller->GetPawn()) == nullptr, TEXT("ride: left the ") + Category);
	RideIndex++;
	Phase = EPhase::RideBoard;
}

// changes：对每一种Change在主线程上同步执行并计时(AForeverFrameworkActor::ApplyChange)，每种执行10次，记首次(冷)、除首次外的平均和除首次外的最大耗时。
// 参数尽量用世界里取得到的真实市民/房间/载具/建筑；取不到的用占位值，这种情况走的是"找不到目标"的快速失败路径，
// 耗时只代表入口开销，指标里用 .real_args=0 标出。会修改世界状态，建议单独跑或放在其它套件之后。
static std::string Q(const std::string& s) { return std::string("\"") + s + "\""; }

void UForeverTestSubsystem::RunChangesSuite()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetStory() || !Actor->GetPopulace() || !Actor->GetMap()) {
		Check(false, TEXT("changes: framework and Core domains available"));
		return;
	}
	Citizen* A = nullptr; Citizen* B = nullptr;
	for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
		if (!C || !C->GetRoom()) continue;
		if (!A) A = C; else if (!B) { B = C; break; }
	}
	const bool bCitizens = A && B;
	const std::string NameA = A ? A->GetName() : "nobody";
	const std::string NameB = B ? B->GetName() : "nobody";
	const std::string AddrA = A ? A->GetRoom()->GetAddress() : "none";
	const std::string AddrB = B ? B->GetRoom()->GetAddress() : "none";
	std::string CarName = "none";
	if (Actor->GetTraffic()) for (const auto& [Name, Vehicle] : Actor->GetTraffic()->GetVehicles()) {
		if (Vehicle && Vehicle->GetCategory() == "car") { CarName = Name; break; }
	}
	std::string BuildingName = "none";
	// 计时器要挂在有脚本的实体上才有意义(没脚本的会走"找不到目标"快速失败)，所以挑有脚本的建筑和门。
	for (const auto& [Name, Building] : Actor->GetMap()->GetBuildings()) { BuildingName = Name; if (Building && Building->GetScript()) break; }
	std::string DoorName = "none";
	for (Door* D : Actor->GetMap()->GetAllDoors()) { if (D && D->GetScript() && !D->GetInteractName().empty()) { DoorName = D->GetInteractName(); break; } }

	ScriptContext Context;
	Context.self = Actor->GetStory()->GetMainScript();
	Context.system = Actor->GetStory()->GetSystemScript();
	Context.global = Actor->GetStory()->GetGlobalScript();
	Check(Context.self != nullptr, TEXT("changes: main script exists to run Changes against"));
	if (!Context.self) return;

	// 执行脚本是主线脚本(没有所有者)；Self非空时改用那份脚本当self，测"对自己操作"的直达路径(不查找)。
	Script* VehicleScript = nullptr;
	if (Actor->GetTraffic()) for (const auto& [Name, Vehicle] : Actor->GetTraffic()->GetVehicles()) {
		if (Vehicle && Vehicle->GetScript()) { VehicleScript = Vehicle->GetScript(); break; }
	}
	Script* CitizenScript = (A && A->GetScheduler()) ? A->GetScheduler()->GetScript() : nullptr;
	struct FEntry { const char* Type; bool bRealArgs; TFunction<Change*()> Make; Container* Self = nullptr; int32 Repeats = 10; };
	TArray<FEntry> Entries;
	auto Add = [&](const char* Type, bool bReal, TFunction<Change*()> Make) { Entries.Add({ Type, bReal, MoveTemp(Make) }); };
	// 位置类Change(特效/音效/放Actor/范围伤害)用玩家脚下附近的点；单体伤害挑一个已经有Actor、不是玩家的市民(没Actor的目标直接跳过，测不到)。
	FVector PlayerAt = FVector::ZeroVector;
	UWorld* ChangesWorld = Actor->GetWorld();
	APlayerController* ChangesController = ChangesWorld ? ChangesWorld->GetFirstPlayerController() : nullptr;
	if (ChangesController && ChangesController->GetPawn()) PlayerAt = ChangesController->GetPawn()->GetActorLocation();
	const std::string Here = Q(TCHAR_TO_UTF8(*FString::Printf(TEXT("(%.1f, %.1f, %.1f)"), PlayerAt.X + 300.f, PlayerAt.Y, PlayerAt.Z)));
	const std::string Above = Q(TCHAR_TO_UTF8(*FString::Printf(TEXT("(%.1f, %.1f, %.1f)"), PlayerAt.X, PlayerAt.Y, PlayerAt.Z + 500.f)));
	std::string Victim = "nobody";
	if (UForeverPopulaceFrameworkComponent* PopulaceFramework = Actor->FindComponentByClass<UForeverPopulaceFrameworkComponent>()) {
		PopulaceFramework->ForEachActiveCitizen([&](ACitizenElement* Element) {
			if (Victim == "nobody" && Element && !Element->IsPlayerControlled() && Element->GetCitizen()) Victim = Element->GetCitizen()->GetName();
		});
	}
	auto AddSelf = [&](const char* Type, Container* Self, TFunction<Change*()> Make) { Entries.Add({ Type, Self != nullptr, MoveTemp(Make), Self }); };
	// ---- 纯数据/脚本变量类 ----
	Add("place_holder", true, [] { return new PlaceHolderChange("x"); });
	Add("debug_print", true, [] { return new DebugPrintChange("changes test"); });
	Add("global_message", true, [] { return new GlobalMessageChange("changes_test"); }); // 不带category：发给全部脚本(旧行为)
	Add("global_message_main", true, [] { return new GlobalMessageChange("changes_test", "main"); });
	Add("global_message_job", true, [] { return new GlobalMessageChange("changes_test", "job,organization"); });
	Add("global_message_citizen", true, [] { return new GlobalMessageChange("changes_test", "citizen"); });
	Add("set_value", true, [] { return new SetValueChange("self.changes_test", "1"); });
	Add("remove_value", true, [] { return new RemoveValueChange("self.changes_test"); });
	Add("global_setting", true, [] { return new GlobalSettingChange("time_flow_ratio", "10"); });
	Add("request_get", true, [] { return new RequestGetChange("random citizen", "", "self.changes_request"); });
	Add("request_post", true, [] { return new RequestPostChange("global setting", "{\"key\":\"'time_flow_ratio'\",\"value\":\"10\"}", "self.changes_request"); });
	Add("add_option", true, [&] { return new AddOptionChange(Q(NameA), Q("changes_test_option")); }); // 不带category：每个域各找一遍(旧行为)
	Add("remove_option", true, [&] { return new RemoveOptionChange(Q(NameA), Q("changes_test_option")); });
	Add("add_option_citizen", bCitizens, [&] { return new AddOptionChange(Q(NameA), Q("changes_test_option"), "citizen"); });
	Add("add_option_vehicle", CarName != "none", [&] { return new AddOptionChange(Q(CarName), Q("changes_test_option"), "vehicle"); });
	Add("add_option_asset", true, [&] { return new AddOptionChange(Q("changes_no_such_asset"), Q("changes_test_option"), "asset"); }); // 找不到的资产名：量遍历房间的开销
	Add("remove_option_citizen", bCitizens, [&] { return new RemoveOptionChange(Q(NameA), Q("changes_test_option"), "citizen"); });
	Add("deactivate_milestone", false, [] { return new DeactivateMilestoneChange("changes_test"); });
	Add("create_timer", true, [] { return new CreateTimerChange("changes_test_timer", "23:00:00", "", "", "next"); });
	Add("remove_timer", true, [] { return new RemoveTimerChange("changes_test_timer"); });
	// 对自己操作：脚本记着所有者/稳定键，不应该有任何查找。
	AddSelf("add_option_self_vehicle", VehicleScript, [] { return new AddOptionChange("$$self.name", Q("changes_self_option")); });
	AddSelf("remove_option_self_vehicle", VehicleScript, [] { return new RemoveOptionChange("$$self.name", Q("changes_self_option")); });
	AddSelf("add_option_self_citizen", CitizenScript, [] { return new AddOptionChange("$$self.name", Q("changes_self_option")); });
	AddSelf("create_timer_self_vehicle", VehicleScript, [] { return new CreateTimerChange("changes_self_timer", "23:00:00", "", "", "next"); });
	AddSelf("remove_timer_self_vehicle", VehicleScript, [] { return new RemoveTimerChange("changes_self_timer"); });
	// 其它归属类别：归属脚本换算成稳定键走的是不同的路径(曾经每次重建全城脚本，30ms+)。
	Add("create_timer_building", BuildingName != "none", [&] { return new CreateTimerChange("changes_test_timer_b", "23:00:00", "building", Q(BuildingName), "next"); });
	Add("create_timer_room", bCitizens, [&] { return new CreateTimerChange("changes_test_timer_r", "23:00:00", "room", Q(AddrA), "next"); });
	Add("create_timer_door", DoorName != "none", [&] { return new CreateTimerChange("changes_test_timer_d", "23:00:00", "door", Q(DoorName), "next"); });
	Add("create_timer_vehicle", CarName != "none", [&] { return new CreateTimerChange("changes_test_timer_v", "23:00:00", "vehicle", Q(CarName), "next"); });
	Add("create_timer_citizen", bCitizens, [&] { return new CreateTimerChange("changes_test_timer_c", "23:00:00", "citizen", Q(NameA), "next"); });
	Add("record_object", true, [&] { return new RecordObjectChange(Q("building"), Q("building_empty"), Q("first"), "changes_obj"); });
	// for_range：容器本身的开销(10次循环，每次一个debug_print)。子Change归for_range持有，随它一起删。
	Add("for_range", true, [] { return new ForRangeChange("self.changes_i", "0", "9", "1", { new DebugPrintChange("changes for_range") }); });
	// ---- 市民 ----
	Add("npc_teleport", bCitizens, [&] { return new NPCTeleportChange(Q(NameA), Q(AddrB)); });
	Add("npc_navigate", bCitizens, [&] { return new NPCNavigateChange(Q(NameA), Q(AddrB)); });
	Add("citizen_flee", bCitizens, [&] { return new CitizenFleeChange(Q(NameA), Q(NameB)); });
	Add("send_sms", bCitizens, [&] { return new SendSmsChange(Q(NameA), Q(NameB), Q("changes test"), { Q("ok"), Q("no") }, Q("changes_test")); });
	Add("npc_revive", false, [&] { return new NPCReviveChange(Q(NameA), "50"); });
	Add("assign_task", false, [&] { return new AssignTaskChange(Q("deliver"), Q(AddrB), { Q("") }, ""); });
	Add("pay_wage", false, [] { return new PayWageChange("0"); });
	Add("spawn_npc", true, [] { return new SpawnNpcChange("", Q("changes_npc"), Q("male"), Q("2000-01-01"), "", "", "", "", "", "", {}, "", ""); });
	// ---- 玩家/世界 ----
	Add("teleport_player", bCitizens, [&] { return new TeleportPlayerChange(Q(AddrB)); });
	Add("change_control", bCitizens, [&] { return new ChangeControlChange(Q(NameB)); });
	Add("change_weather", true, [] { return new ChangeWeatherChange(Q("rain")); });
	Add("player_sleep", true, [] { return new PlayerSleepChange("0"); });
	Add("add_satiety", true, [] { return new AddSatietyChange("", "0.01"); }); // 空target=玩家当前操控的市民
	// ---- 武器/特效/音效(脚本统一的开火和爆炸，见weapon_script_unification) ----
	Add("spawn_effect", true, [&] { return new SpawnEffectChange(Q("/Game/Asset/Effects/BP_BulletImpact"), "1", "", Here); });
	Add("sound_effect", true, [&] { return new SoundEffectChange(Q("/Game/Asset/Sound/camera"), Here); });
	// 火箭弹朝正上方飞走，不打到人；撞击后的actor_event(hit)发回主线脚本(没人响应)。
	Add("spawn_actor", true, [&] { return new SpawnActorChange(Q("/Game/Asset/Projectile/BP_RPG7Rocket"), Above, Q("(0, 0, 1)")); });
	Add("single_damage", Victim != "nobody", [&] { return new SingleDamageChange(Q(Victim), "1", "", "", Q("body")); });
	Add("area_damage", true, [&] { return new AreaDamageChange(Here, "300", "1", "true", "1", "", ""); });
	// 找不到的资产名：只走"查找并登记"的入口(真正销毁在下一帧)。
	Add("destroy_asset", false, [] { return new DestroyAssetChange(Q("changes_no_such_asset")); });
	// ---- 背包 ----
	Add("grant_asset", true, [] { return new GrantAssetChange(Q("asset_ammo_pistol"), "1"); });
	Add("deduct_asset", true, [] { return new DeductAssetChange(Q("asset_ammo_pistol"), "1"); });
	Add("drop_asset", true, [] { return new DropAssetChange(Q("asset_ammo_pistol"), "1"); });
	Add("pick_asset", false, [] { return new PickAssetChange(Q("none")); });
	// ---- 载具 ----
	Add("vehicle_navigate", CarName != "none", [&] { return new VehicleNavigateChange(Q(CarName), Q(AddrB)); });
	Add("vehicle_command", CarName != "none", [&] { return new VehicleCommandChange(Q(CarName), Q("stop")); });
	Add("show_route", false, [] { return new ShowRouteChange(Q("none")); });
	Add("enter_vehicle", CarName != "none", [&] { return new EnterVehicleChange(Q(CarName)); });
	Add("leave_vehicle", true, [] { return new LeaveVehicleChange(""); });
	Add("board_vehicle", false, [] { return new BoardVehicleChange(Q("none")); });
	Add("force_leave", true, [] { return new ForceLeaveChange(""); });
	// ---- 门/电梯/界面 ----
	Add("set_door", false, [] { return new SetDoorChange(Q("none"), "true"); });
	Add("register_door", false, [&] { return new RegisterDoorChange(Q("none"), Q(NameA), "true"); });
	Add("launch_elevator", false, [&] { return new LaunchElevatorChange(Q(BuildingName), Q("none"), Q("up"), ""); });
	Add("open_shop", true, [] { return new OpenShopChange(""); });
	// 默认config没启用任何puzzle mod：用未启用的id验证"静默忽略并打日志、不崩溃"的路径(UPuzzleWidget::StartPuzzle)。
	Add("start_puzzle", false, [] { return new StartPuzzleChange(Q("puzzle_not_enabled")); });
	// 资产不存在：UE音乐组件下一帧报出错，只记一次警告。stop删掉轨道。
	Add("music_play", false, [] { return new MusicChange(Q("changes_test"), Q("play"), Q("none.mp3"), "", ""); });
	Add("music_stop", true, [] { return new MusicChange(Q("changes_test"), Q("stop"), "", "", ""); });
	// 最后做会删掉测试市民的：
	Add("remove_npc", true, [] { return new RemoveNpcChange(Q("changes_npc")); });
	// visualize_navigation会留下一条活动导航线，之后每次换Pawn(上下车)都要按新Pawn重新规划路线(几十毫秒)，所以放在最后。
	Add("visualize_navigation", bCitizens, [&] { return new VisualizeNavigationChange(Q(AddrB)); });
	// jump_time 只执行一次(启动一次跳时间，往后跳1小时)：这里计的是启动的开销；跳时间本身在后面的帧里跑，
	// Tick 的 ChangesSkipWait 等它结束(change.jump_time.skip_seconds)。跳时间期间其它Change不该再执行，所以放最后。
	Entries.Add({ "jump_time", true, [] { return new JumpTimeChange("01:00:00", "relative"); }, nullptr, 1 });

	constexpr double LimitMs = 100.0;
	int32 Slow = 0;
	for (const FEntry& Entry : Entries) {
		double First = 0, Max = 0, Sum = 0;
		for (int32 I = 0; I < Entry.Repeats; I++) {
			std::unique_ptr<Change> Item(Entry.Make());
			const double Start = FPlatformTime::Seconds();
			ScriptContext RunContext = Context;
			if (Entry.Self) RunContext.self = Entry.Self;
			Actor->ApplyChange(Item.get(), RunContext);
			const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
			if (I == 0) { First = Ms; if (Entry.Repeats == 1) Max = Ms; continue; }
			Max = FMath::Max(Max, Ms);
			Sum += Ms;
		}
		const FString Key = FString(TEXT("change.")) + UTF8_TO_TCHAR(Entry.Type);
		Metric(Key + TEXT(".first_ms"), First, TEXT("ms"));
		Metric(Key + TEXT(".max_ms"), Max, TEXT("ms"));
		Metric(Key + TEXT(".avg_ms"), Entry.Repeats > 1 ? Sum / (Entry.Repeats - 1) : First, TEXT("ms"));
		Metric(Key + TEXT(".real_args"), Entry.bRealArgs ? 1 : 0);
		const double Worst = FMath::Max(First, Max);
		if (Worst > LimitMs) Slow++;
		Check(Worst <= LimitMs, FString::Printf(TEXT("change %s stays under %.0fms on the main thread"), UTF8_TO_TCHAR(Entry.Type), LimitMs),
			FString::Printf(TEXT("first %.2fms max %.2fms%s"), First, Max, Entry.bRealArgs ? TEXT("") : TEXT(" (placeholder args)")));
	}
	Metric(TEXT("changes.tested"), Entries.Num());
	Metric(TEXT("changes.over_limit"), Slow);
}

// traffic：跳到早高峰，时间加速，让步行的玩家每隔几秒被传到一辆正在行驶的车旁边，
// 反复触发载具Actor的流式生成/销毁和Chaos物理(打包版在路边走路时被过路车辆崩溃过)。进程崩溃由外层脚本按退出码判失败。
void UForeverTestSubsystem::BeginTraffic()
{
	Framework->GetPlayer()->GetSettings().Set(GlobalSettings::kTimeFlowRatio, ValueType(30.0));
	double Seconds = 300.0;
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestTrafficSeconds="), Seconds);
	TrafficSeconds = Seconds;
	TrafficStart = TrafficLastHop = FPlatformTime::Seconds();
	TrafficHops = TrafficPeakVehicles = TrafficCursor = 0;
	TrafficFrames.Reset();
	BeginUnits();
	Phase = EPhase::TrafficRun;
}

void UForeverTestSubsystem::TickTraffic(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Actor || !Controller || !Controller->GetPawn() || !Actor->GetTraffic()) {
		Check(false, TEXT("traffic: framework, player controller and pawn available"));
		WriteReport(TEXT("traffic"));
		Phase = EPhase::Finish;
		return;
	}
	const double Now = FPlatformTime::Seconds();
	TrafficFrames.Add(DeltaTime);
	if (Now - TrafficLastHop >= 6.0) {
		TrafficLastHop = Now;
		TArray<Vehicle*> Driving;
		for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
			if (V && V->GetCategory() == "car" && V->IsDriving()) Driving.Add(V);
		}
		if (Driving.Num() > 0) {
			Vehicle* Target = Driving[TrafficCursor++ % Driving.Num()];
			float X, Y, Z, Yaw;
			Target->GetTransform(X, Y, Z, Yaw);
			Controller->GetPawn()->SetActorLocation(FVector(X, Y, Z + 150.f), false, nullptr, ETeleportType::TeleportPhysics);
			TrafficHops++;
		}
		int32 Spawned = 0;
		for (TActorIterator<AVehicleElement> It(World); It; ++It) Spawned++;
		TrafficPeakVehicles = FMath::Max(TrafficPeakVehicles, Spawned);
		UE_LOG(LogTemp, Display, TEXT("ForeverTest traffic: %.0fs, %d driving cars, %d vehicle actors, %d hops"), Now - TrafficStart, Driving.Num(), Spawned, TrafficHops);
	}
	if (Now - TrafficStart < TrafficSeconds) return;
	TArray<float> Sorted = TrafficFrames;
	Sorted.Sort();
	Metric(TEXT("traffic.hops"), TrafficHops);
	Metric(TEXT("traffic.peak_vehicle_actors"), TrafficPeakVehicles);
	if (Sorted.Num() > 0) {
		Metric(TEXT("traffic.p99"), static_cast<double>(Sorted[FMath::Min(Sorted.Num() - 1, static_cast<int32>(Sorted.Num() * 0.99))]) * 1000.0, TEXT("ms"));
		Metric(TEXT("traffic.max"), static_cast<double>(Sorted.Last()) * 1000.0, TEXT("ms"));
	}
	ReportUnits(TEXT("traffic"));
	Check(TrafficHops > 0, TEXT("traffic: found driving cars to follow"), FString::Printf(TEXT("%d hops"), TrafficHops));
	WriteReport(TEXT("traffic"));
	Phase = EPhase::Finish;
}

// skip：等建筑LOD收敛后跳SkipDays天(默认15，同死亡复活的"继续游戏")，记录总耗时和FrameworkActor统计的分段耗时，看跳时间慢在哪里。
void UForeverTestSubsystem::BeginSkip()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPlayer()) {
		Check(false, TEXT("skip: framework available"));
		WriteReport(TEXT("skip"));
		Phase = EPhase::Finish;
		return;
	}
	SkipStart = 0.0;
	PerfSettleStart = FPlatformTime::Seconds();
	Phase = EPhase::SkipRun;
}

void UForeverTestSubsystem::TickSkip()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor) { Phase = EPhase::Finish; return; }
	const double Now = FPlatformTime::Seconds();
	if (SkipStart <= 0.0) {
		// 先等开局的建筑LOD切换做完(最多60秒)，免得把它算进跳时间。
		if (Actor->GetBuildingFramework() && !Actor->GetBuildingFramework()->IsLodSettled() && Now - PerfSettleStart < 60.0) return;
		Time Target = *Actor->GetPlayer()->GetTime();
		Target.AddDays(SkipDays);
		SkipStart = Now;
		UE_LOG(LogTemp, Display, TEXT("ForeverTest skip: begin %d days from %s"), SkipDays, UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()));
		Check(Actor->BeginTimeSkip(Target), TEXT("skip: time skip started"));
		return;
	}
	if (Actor->IsTimeSkipping()) {
		if (Now - SkipStart > 1800.0) {
			Check(false, TEXT("skip: finishes within 1800s"));
			WriteReport(TEXT("skip"));
			Phase = EPhase::Finish;
		}
		return;
	}
	Metric(TEXT("skip.total_seconds"), Now - SkipStart, TEXT("s"));
	for (const TPair<FString, double>& Pair : Actor->GetLastTimeSkipMetrics()) Metric(Pair.Key, Pair.Value);
	Check(Actor->GetLastTimeSkipMetrics().Num() > 0, TEXT("skip: time skip reported its stats"));
	WriteReport(TEXT("skip"));
	Phase = EPhase::Finish;
}

// drive：-ForeverTest=drive -ForeverTestDriveVehicle=<载具mod id>。在世界里找一辆这种载具(停着的优先)，玩家上车，把车挪到附近最开阔的方向，
// 然后按固定序列给输入(调AVehicleElement::ControlMove/ControlPrimary，和玩家按键走同一个入口)：静置、前进、松开、原地右转、松开、前进+右转、
// 松开、镜头转到右侧并按一下左键、倒车、下车。每一步记位移/转角/速度/最大倾斜，关键时刻截图(带画面跑才有)。
// 不认识任何具体车型：检查只有"能上车、不翻、给前进会往前走、前进+右转会往右转、能下车"，其余都是指标，供人看和调参。
namespace {
	struct FDriveStepInfo { const TCHAR* Name; double Seconds; FVector2D Move; };
	const FDriveStepInfo GDriveSteps[] = {
		{ TEXT("approach"), 3.0, FVector2D(0, 0) },     // 玩家已经传到车旁边，等流式生成
		{ TEXT("settle"), 3.0, FVector2D(0, 0) },
		{ TEXT("forward"), 5.0, FVector2D(0, 1) },
		{ TEXT("stop1"), 3.0, FVector2D(0, 0) },
		{ TEXT("pivot"), 4.0, FVector2D(1, 0) },
		{ TEXT("stop2"), 2.0, FVector2D(0, 0) },
		{ TEXT("arc"), 4.0, FVector2D(1, 1) },
		{ TEXT("stop3"), 2.0, FVector2D(0, 0) },
		{ TEXT("look"), 5.0, FVector2D(0, 0) },
		{ TEXT("reverse"), 3.0, FVector2D(0, -1) },
		{ TEXT("stop4"), 2.0, FVector2D(0, 0) },
	};
	const int32 GDriveStepCount = UE_ARRAY_COUNT(GDriveSteps);
}

void UForeverTestSubsystem::BeginDrive()
{
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestDriveVehicle="), DriveVehicleId);
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	Vehicle* Chosen = nullptr;
	int32 Total = 0;
	if (Actor && Actor->GetTraffic() && !DriveVehicleId.IsEmpty()) {
		const std::string WantedType = TCHAR_TO_UTF8(*DriveVehicleId);
		for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
			if (!V || V->GetType() != WantedType) continue;
			Total++;
			if (!Chosen || (Chosen->IsDriving() && !V->IsDriving())) Chosen = V;
		}
	}
	Metric(TEXT("drive.vehicles_of_type"), Total);
	Check(Chosen != nullptr && Controller && Controller->GetPawn(), TEXT("drive: a vehicle of the requested type exists"),
		DriveVehicleId.IsEmpty() ? FString(TEXT("pass -ForeverTestDriveVehicle=<vehicle mod id>")) : DriveVehicleId);
	if (!Chosen || !Controller || !Controller->GetPawn()) {
		WriteReport(TEXT("drive"));
		Phase = EPhase::Finish;
		return;
	}
	DriveVehicleName = UTF8_TO_TCHAR(Chosen->GetName().c_str());
	DrivePlayerStart = Controller->GetPawn()->GetActorLocation();
	float X, Y, Z, Yaw;
	Chosen->GetTransform(X, Y, Z, Yaw);
	Controller->GetPawn()->SetActorLocation(FVector(X + 400.f, Y, Z + 200.f), false, nullptr, ETeleportType::TeleportPhysics);
	DriveStep = 0;
	DriveStepTime = 0.0;
	bDriveFired = bDriveFireShot = false;
	Phase = EPhase::DriveRun;
}

void UForeverTestSubsystem::DriveNextStep()
{
	DriveStep++;
	DriveStepTime = 0.0;
	DriveStepYaw = 0.0;
	DriveMaxTilt = 0.0;
	UWorld* World = Framework.IsValid() ? Framework->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (APawn* Pawn = Controller ? Controller->GetPawn() : nullptr) {
		DriveStepLocation = Pawn->GetActorLocation();
		DriveStepForward = Pawn->GetActorForwardVector();
		DriveLastYaw = Pawn->GetActorRotation().Yaw;
	}
}

void UForeverTestSubsystem::TickDrive(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Actor || !Controller || !Controller->GetPawn() || !Actor->GetTrafficFramework()) {
		Check(false, TEXT("drive: framework, player controller and pawn available"));
		WriteReport(TEXT("drive"));
		Phase = EPhase::Finish;
		return;
	}
	DriveStepTime += DeltaTime;
	const FDriveStepInfo& Step = GDriveSteps[DriveStep];
	const FString Prefix = FString(TEXT("drive.")) + Step.Name;
	AVehicleElement* Element = Cast<AVehicleElement>(Controller->GetPawn());

	// 第0步结束：上车，把车挪到开阔处、车头朝最空的方向。
	if (DriveStep == 0) {
		if (DriveStepTime < Step.Seconds) return;
		Actor->GetTrafficFramework()->ApplyEnterVehicle(DriveVehicleName, Controller, true);
		Element = Cast<AVehicleElement>(Controller->GetPawn());
		Check(Element != nullptr, TEXT("drive: the player entered the vehicle"), DriveVehicleName);
		if (!Element) {
			WriteReport(TEXT("drive"));
			Phase = EPhase::Finish;
			return;
		}
		// 候选位置：车现在停的地方、玩家开局站的地方。各朝16个方向水平扫一个半径100的球(球心离地150，能扫到旁边停着的车和柱子)，
		// 取能走得最远的那个位置和方向；
		// 头顶没有遮挡(露天)的位置优先于有遮挡的(地下车库里镜头会被天花板挤进车里，截图没法看)。
		FCollisionQueryParams Params(FName(TEXT("ForeverTestDrive")), false, Element);
		Params.AddIgnoredActor(Controller->GetPawn());
		FVector BestOrigin = Element->GetActorLocation();
		FVector BestDirection = Element->GetActorForwardVector();
		double BestFree = -1.0;
		for (const FVector& Origin : { Element->GetActorLocation(), DrivePlayerStart }) {
			FHitResult SkyHit;
			const bool bOpenSky = !World->LineTraceSingleByChannel(SkyHit, Origin + FVector(0.0, 0.0, 400.0), Origin + FVector(0.0, 0.0, 6000.0), ECC_WorldStatic, Params);
			for (int32 i = 0; i < 16; i++) {
				const FVector Direction = FRotator(0.0, i * 22.5, 0.0).Vector();
				const FVector Start = Origin + FVector(0.0, 0.0, 150.0);
				FHitResult Hit;
				const bool bHit = World->SweepSingleByChannel(Hit, Start, Start + Direction * 8000.0, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(100.f), Params);
				const double Free = (bHit ? Hit.Distance : 8000.0) + (bOpenSky ? 10000.0 : 0.0);
				if (Free > BestFree) { BestFree = Free; BestOrigin = Origin; BestDirection = Direction; }
			}
		}
		Metric(TEXT("drive.open_sky"), BestFree >= 10000.0 ? 1 : 0);
		if (BestFree >= 10000.0) BestFree -= 10000.0;
		DriveFreeDistance = BestFree;
		Metric(TEXT("drive.free_distance"), BestFree, TEXT("cm"));
		if (!BestOrigin.Equals(Element->GetActorLocation(), 1.0) || !BestDirection.Equals(Element->GetActorForwardVector(), 0.01)) {
			Element->SetActorLocationAndRotation(BestOrigin + FVector(0.0, 0.0, 30.0), BestDirection.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		}
		Controller->SetControlRotation(BestDirection.Rotation());
		if (Element->GetCarMesh()) Metric(TEXT("drive.mass"), Element->GetCarMesh()->GetMass(), TEXT("kg"));
		if (Element->GetVehicleMovement()) Metric(TEXT("drive.wheels"), Element->GetVehicleMovement()->GetNumWheels());
		DriveNextStep();
		return;
	}
	if (!Element) {
		Check(false, TEXT("drive: the player is still in the vehicle"), Step.Name);
		WriteReport(TEXT("drive"));
		Phase = EPhase::Finish;
		return;
	}

	// 每帧：给这一步的输入，累计转角和最大倾斜。
	Element->ControlMove(Step.Move);
	const FRotator Rotation = Element->GetActorRotation();
	DriveStepYaw += FMath::FindDeltaAngleDegrees(DriveLastYaw, Rotation.Yaw);
	DriveLastYaw = Rotation.Yaw;
	DriveMaxTilt = FMath::Max(DriveMaxTilt, static_cast<double>(FMath::Max(FMath::Abs(Rotation.Pitch), FMath::Abs(Rotation.Roll))));
	const bool bLook = FCString::Strcmp(Step.Name, TEXT("look")) == 0;
	if (bLook) {
		// 镜头转到车身右侧90度并略朝下(同玩家转鼠标)；3.5秒后按一下左键，记下之后新出现的、Instigator是这辆车的Actor数；
		// 再过0.6秒截一张图(有武器的载具这时候打出去的东西该落在镜头前面的地上了)。
		Controller->SetControlRotation(FRotator(-15.0, Rotation.Yaw + 90.0, 0.0));
		if (bDriveFired && !bDriveFireShot && DriveStepTime >= 4.1) {
			bDriveFireShot = true;
			FScreenshotRequest::RequestScreenshot(OutDir / TEXT("drive_fire.png"), false, false);
		}
		if (!bDriveFired && DriveStepTime >= 3.5) {
			bDriveFired = true;
			DriveActorsBeforeFire = 0;
			for (TActorIterator<AActor> It(World); It; ++It) if (It->GetInstigator() == Element && *It != Element) DriveActorsBeforeFire++;
			FScreenshotRequest::RequestScreenshot(OutDir / TEXT("drive_look.png"), false, false);
			Element->ControlPrimary(true);
			Element->ControlPrimary(false);
		}
	}
	if (DriveStepTime < Step.Seconds) return;

	// 这一步结束：记指标。
	const FVector Delta = Element->GetActorLocation() - DriveStepLocation;
	Metric(Prefix + TEXT(".forward"), FVector::DotProduct(Delta, DriveStepForward), TEXT("cm"));
	Metric(Prefix + TEXT(".sideways"), FVector::DotProduct(Delta, FVector::CrossProduct(FVector::UpVector, DriveStepForward)), TEXT("cm"));
	Metric(Prefix + TEXT(".yaw"), DriveStepYaw, TEXT("deg"));
	Metric(Prefix + TEXT(".end_speed"), Element->GetForwardSpeed(), TEXT("cm/s"));
	Metric(Prefix + TEXT(".max_tilt"), DriveMaxTilt, TEXT("deg"));
	// 载具身上正在发射的特效组件数(Niagara/Cascade；排气烟、尾迹这类随驾驶开关的特效靠它看有没有打开)。
	{
		TInlineComponentArray<UFXSystemComponent*> Effects(Element);
		int32 ActiveEffects = 0;
		for (UFXSystemComponent* Effect : Effects) if (Effect && Effect->IsActive()) ActiveEffects++;
		Metric(Prefix + TEXT(".active_effects"), ActiveEffects);
	}
	// 轮子：第0个轮子的轮缘线速度、着地的轮子数(原地打滑/悬空/没出力时靠它们分辨)。
	if (UChaosWheeledVehicleMovementComponent* Movement = Element->GetVehicleMovement()) {
		int32 Contact = 0;
		for (int32 i = 0; i < Movement->GetNumWheels(); i++) if (Movement->GetWheelState(i).bInContact) Contact++;
		Metric(Prefix + TEXT(".wheel0_speed"), Element->GetWheelSpeed(0), TEXT("cm/s"));
		Metric(Prefix + TEXT(".wheels_in_contact"), Contact);
	}
	const bool bFinite = !Element->GetActorLocation().ContainsNaN() && Element->GetActorLocation().Size() < 1.0e8;
	Check(bFinite && DriveMaxTilt < 45.0, FString::Printf(TEXT("drive: the vehicle stays upright and in the world during %s"), Step.Name),
		FString::Printf(TEXT("max tilt %.1f deg, z %.0f -> %.0f"), DriveMaxTilt, DriveStepLocation.Z, Element->GetActorLocation().Z));
	if (FCString::Strcmp(Step.Name, TEXT("forward")) == 0) {
		const double Forward = FVector::DotProduct(Delta, DriveStepForward);
		Check(Forward > FMath::Min(300.0, DriveFreeDistance * 0.3), TEXT("drive: forward input moves the vehicle forward"), FString::Printf(TEXT("%.0f cm in %.0fs"), Forward, Step.Seconds));
		FScreenshotRequest::RequestScreenshot(OutDir / TEXT("drive_forward.png"), false, false);
	}
	if (FCString::Strcmp(Step.Name, TEXT("pivot")) == 0) FScreenshotRequest::RequestScreenshot(OutDir / TEXT("drive_pivot.png"), false, false);
	if (FCString::Strcmp(Step.Name, TEXT("arc")) == 0) {
		// 车被东西顶住没走起来(场地不够)时不判：只有确实开出去了才要求往右转。
		const double Travelled = Delta.Size2D();
		if (Travelled > 300.0) Check(DriveStepYaw > 3.0, TEXT("drive: forward + right input turns the vehicle to the right"), FString::Printf(TEXT("%.1f deg over %.0f cm"), DriveStepYaw, Travelled));
	}
	if (bLook) {
		int32 After = 0;
		for (TActorIterator<AActor> It(World); It; ++It) if (It->GetInstigator() == Element && *It != Element) After++;
		Metric(TEXT("drive.primary_spawned_actors"), After - DriveActorsBeforeFire);
	}

	if (DriveStep + 1 < GDriveStepCount) {
		DriveNextStep();
		return;
	}
	// 全部走完：下车。
	Element->ControlMove(FVector2D::ZeroVector);
	Actor->GetTrafficFramework()->ExitVehicle(Controller, true);
	Check(Cast<AVehicleElement>(Controller->GetPawn()) == nullptr, TEXT("drive: the player left the vehicle"));

	// 再让AI开这辆车：用载具自己的脚本身份执行vehicle_navigate(随机找一个空车位开过去，同车辆选项"测试寻路")，观察25秒。
	// 只记指标不做检查：从任意位置出发不一定找得到路，找不到时AI不会动。
	DriveAiElement = Element;
	bDriveAiStarted = UForeverChangeLibrary::ApplyChange(Element, TEXT("{ \"type\": \"vehicle_navigate\", \"vehicle\": \"$$self.name\", \"destination\": \"random\" }"));
	Metric(TEXT("drive.ai.navigate_applied"), bDriveAiStarted ? 1 : 0);
	DriveStepTime = 0.0;
	DriveAiDistance = DriveAiMaxSpeed = DriveMaxTilt = DriveStepYaw = 0.0;
	DriveStepLocation = Element->GetActorLocation();
	DriveLastYaw = Element->GetActorRotation().Yaw;
	Phase = EPhase::DriveAi;
}

void UForeverTestSubsystem::TickDriveAi(float DeltaTime)
{
	AVehicleElement* Element = DriveAiElement.Get();
	DriveStepTime += DeltaTime;
	if (Element) {
		const FVector Location = Element->GetActorLocation();
		DriveAiDistance += FVector::Dist2D(Location, DriveStepLocation);
		DriveStepLocation = Location;
		const FRotator Rotation = Element->GetActorRotation();
		DriveStepYaw += FMath::Abs(FMath::FindDeltaAngleDegrees(DriveLastYaw, Rotation.Yaw));
		DriveLastYaw = Rotation.Yaw;
		DriveMaxTilt = FMath::Max(DriveMaxTilt, static_cast<double>(FMath::Max(FMath::Abs(Rotation.Pitch), FMath::Abs(Rotation.Roll))));
		DriveAiMaxSpeed = FMath::Max(DriveAiMaxSpeed, static_cast<double>(FMath::Abs(Element->GetForwardSpeed())));
	}
	if (Element && bDriveAiStarted && DriveStepTime < 25.0) return;
	Metric(TEXT("drive.ai.distance"), DriveAiDistance, TEXT("cm"));
	Metric(TEXT("drive.ai.max_speed"), DriveAiMaxSpeed, TEXT("cm/s"));
	Metric(TEXT("drive.ai.total_turn"), DriveStepYaw, TEXT("deg"));
	Metric(TEXT("drive.ai.max_tilt"), DriveMaxTilt, TEXT("deg"));
	Metric(TEXT("drive.ai.vehicle_alive"), Element ? 1 : 0);
	// 车开远了会被按距离流式回收(Actor没了不算错，vehicle_alive指标里看得出来)，所以只看它还在的那段时间有没有翻。
	if (bDriveAiStarted) {
		Check(DriveMaxTilt < 45.0, TEXT("drive: the vehicle stays upright while the AI drives it"), FString::Printf(TEXT("max tilt %.1f deg"), DriveMaxTilt));
	}
	WriteReport(TEXT("drive"));
	Phase = EPhase::Finish;
}
