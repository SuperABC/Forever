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

	// 水面(Water/WaterQuery.h)：水面高度=基准水位+浪幅×波浪。对地图通用的性质：贴着陆地的角点浪幅是0(浪不从岸上穿出来)；
	// 水面在相邻两个有水格的公共边两侧是连续的(基准水位和浪幅都按角点双线性插值)；波浪的值有界，层数为0时是平的。
	if (Map* WaterMap = Actor->GetMap()) {
		const auto [MapWidth, MapHeight] = WaterMap->GetSize();
		float Dummy0 = 0.f, Dummy1 = 0.f;
		ForeverWater::QuerySurface(WaterMap, FVector::ZeroVector, 0.0, Dummy0, Dummy1); // 没建水面场的话(无界面跑)在这里建
		int32 ShoreCorners = 0, ShoreWithWaves = 0, Borders = 0, Jumps = 0;
		float WorstJump = 0.f;
		const double Seconds = 12.34;
		for (int32 Y = 0; Y < MapHeight; Y++) {
			for (int32 X = 0; X < MapWidth; X++) {
				if (ForeverWater::CellHasWater(X, Y)) {
					// 和右边、上边的有水格比公共边两侧(各离边0.01厘米)的水面高度
					for (int32 Side = 0; Side < 2; Side++) {
						const int32 NX = X + (Side == 0 ? 1 : 0), NY = Y + (Side == 0 ? 0 : 1);
						if (!ForeverWater::CellHasWater(NX, NY) || Borders >= 4000) continue;
						const FVector Mid((Side == 0 ? X + 1.f : X + 0.37f) * ForeverWater::kMapUnitCm, (Side == 0 ? Y + 0.37f : Y + 1.f) * ForeverWater::kMapUnitCm, 0.f);
						const FVector Offset = Side == 0 ? FVector(0.01f, 0, 0) : FVector(0, 0.01f, 0);
						float SurfaceA = 0.f, SurfaceB = 0.f, Bed = 0.f;
						if (!ForeverWater::QuerySurface(WaterMap, Mid - Offset, Seconds, SurfaceA, Bed) || !ForeverWater::QuerySurface(WaterMap, Mid + Offset, Seconds, SurfaceB, Bed)) continue;
						Borders++;
						WorstJump = FMath::Max(WorstJump, FMath::Abs(SurfaceA - SurfaceB));
						if (FMath::Abs(SurfaceA - SurfaceB) > 0.5f) Jumps++;
					}
					continue;
				}
				// 陆地格的4个角：都贴着陆地
				for (int32 Corner = 0; Corner < 4; Corner++) {
					ShoreCorners++;
					if (ForeverWater::CornerAmplitude(X + (Corner & 1), Y + (Corner >> 1)) > 0.f) ShoreWithWaves++;
				}
			}
		}
		Check(ShoreWithWaves == 0, TEXT("components: water has no waves at corners touching land"), FString::Printf(TEXT("%d of %d"), ShoreWithWaves, ShoreCorners));
		Check(Jumps == 0, TEXT("components: water surface is continuous across cell borders"),
			FString::Printf(TEXT("%d of %d borders jump, worst %.3f cm"), Jumps, Borders, WorstJump));
		float WaveMin = 0.f, WaveMax = 0.f;
		for (int32 Sample = 0; Sample < 20000; Sample++) {
			const float Wave = ForeverWater::WaveHeight(Sample * 137.31f, Sample * 71.77f, Sample * 0.213f);
			WaveMin = FMath::Min(WaveMin, Wave);
			WaveMax = FMath::Max(WaveMax, Wave);
		}
		Check(WaveMin > -1.2f && WaveMax < 1.2f && WaveMax > 0.2f && WaveMin < -0.1f, TEXT("components: wave height stays in its unit range"), FString::Printf(TEXT("%.3f..%.3f"), WaveMin, WaveMax));
		Check(ForeverWater::WaveHeight(1234.f, 5678.f, 9.f, 0.f) == 0.f, TEXT("components: zero wave octaves means flat water"));
		Metric(TEXT("components.water_borders_checked"), Borders);
	}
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
	Check(Voices->ResolveVoice(TEXT("/Game/Asset/Core/Sound/camera")) != nullptr, TEXT("components: a voice given as a UE asset path loads"));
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

	// mod界面读脚本变量(UModWidget::EvaluateXxx)：直接用C++基类开一个界面，$$self=主线脚本，$$local=玩家Pawn登记的局部变量。
	AForeverPlayerController* ForeverController = Cast<AForeverPlayerController>(Controller);
	Script* MainScript = Actor->GetStory() ? Actor->GetStory()->GetMainScript() : nullptr;
	if (ForeverController && ForeverController->GetPawn() && MainScript && Actor->GetStory()->GetGlobalScript()) {
		APawn* Pawn = ForeverController->GetPawn();
		UModWidget* Widget = ForeverController->ShowModWidget(Pawn, UModWidget::StaticClass(), false, TEXT("story.main"));
		Check(Widget != nullptr, TEXT("components: a mod widget opens with a script key"));
		if (Widget) {
			Script* GlobalScript = Actor->GetStory()->GetGlobalScript();
			GlobalScript->SetValue("widget_test_max", ValueType(8));
			MainScript->SetValue("widget_test_hp", ValueType(6));
			MainScript->SetValue("widget_test_name", ValueType(std::string("abc")));
			UForeverChangeLibrary::SetLocalNumber(Pawn, TEXT("widget_bonus"), 2.f);
			const double Ratio = Widget->EvaluateNumber(TEXT("($$self.widget_test_hp + $$local.widget_bonus) / $$widget_test_max"));
			Check(Ratio == 1.0 && Widget->EvaluateString(TEXT("$$self.widget_test_name")) == TEXT("abc")
				&& Widget->EvaluateBool(TEXT("$$self.widget_test_hp >= 6")) && !Widget->EvaluateBool(TEXT("$$self.widget_test_hp > 6")),
				TEXT("components: a mod widget reads self, local and global script variables"), FString::Printf(TEXT("ratio %.3f"), Ratio));
			MainScript->SetValue("widget_test_hp", ValueType(14));
			Check(Widget->EvaluateNumber(TEXT("($$self.widget_test_hp + $$local.widget_bonus) / $$widget_test_max")) == 2.0,
				TEXT("components: a mod widget reads the new value after the variable changed"));
			Check(Widget->EvaluateNumber(TEXT("$$self.widget_test_missing")) == 0.0 && Widget->EvaluateNumber(TEXT("(1 +")) == 0.0
				&& Widget->EvaluateString(TEXT("(1 +")).IsEmpty() && !Widget->EvaluateBool(TEXT("(1 +"))
				&& Widget->EvaluateNumber(TEXT("1 / $$self.widget_test_missing")) == 0.0,
				TEXT("components: a missing variable, a malformed expression and a division by zero read as the default"));
			UForeverChangeLibrary::SetLocalString(Pawn, TEXT("name"), TEXT("x")); // 名字被事件名占用：警告并忽略
			Check(Widget->EvaluateString(TEXT("$$local.name")).IsEmpty(), TEXT("components: a local registered as \"name\" is ignored"));
			Widget->CloseSelf();
			GlobalScript->RemoveValue("widget_test_max", false);
			MainScript->RemoveValue("widget_test_hp", false);
			MainScript->RemoveValue("widget_test_name", false);
			UForeverChangeLibrary::ClearLocals(Pawn);
		}
	}

	// 没有mod的pak因为蓝图接口版本不一致被拒绝挂载(只有打包版会挂pak；编辑器下这张表总是空的)。
	if (UForeverModSubsystem* ModSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UForeverModSubsystem>() : nullptr) {
		FString Rejected;
		for (const auto& Pair : ModSubsystem->GetRejectedPaks()) Rejected += Pair.Value + TEXT("; ");
		Check(ModSubsystem->GetRejectedPaks().Num() == 0, TEXT("components: no mod pak was rejected for its blueprint interface version"), Rejected);
	}

	// 玩家设置和键位：改一个键马上进映射、写进设置并能从盘上读回来；恢复默认回到默认键；移动的四个键映射到IA_Move；
	// 声音类别按Core音轨的类别取音量(空和不认识的都是世界)。测完把玩家原来的设置原样还回去。
	UForeverGameUserSettings* Settings = UForeverGameUserSettings::Get();
	Check(Settings != nullptr, TEXT("settings: the project GameUserSettings class is UForeverGameUserSettings (DefaultEngine.ini)"));
	UForeverKeyBindingSubsystem* Keys = GetGameInstance() ? GetGameInstance()->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (Settings && Keys && Keys->GetBindingContext()) {
		auto MappedTo = [Keys](const UInputAction* Action, const FKey& Key) {
			for (const FEnhancedActionKeyMapping& Mapping : Keys->GetBindingContext()->GetMappings()) {
				if (Mapping.Action == Action && Mapping.Key == Key) return true;
			}
			return false;
		};
		const FName Jump(TEXT("Jump"));
		const FKey Original = Keys->GetKey(Jump);
		FKey Default = EKeys::Invalid;
		for (const FForeverKeyBindingInfo& Info : Keys->GetBindings()) if (Info.name == Jump) Default = Info.defaultKey;
		const FKey Probe = Original == EKeys::K ? EKeys::L : EKeys::K;
		Keys->SetKey(Jump, Probe);
		FKey Stored;
		Check(Keys->GetKey(Jump) == Probe && MappedTo(Keys->GetAction(Jump), Probe) && !MappedTo(Keys->GetAction(Jump), Original),
			TEXT("keys: a changed key replaces the old mapping right away"));
		Settings->LoadSettings(true); // 从GameUserSettings.ini读回来
		Check(Settings->FindKeyOverride(Jump, Stored) && Stored == Probe, TEXT("settings: a changed key is saved to disk and loads back"));
		Keys->ResetKey(Jump);
		Check(Keys->GetKey(Jump) == Default && !Settings->FindKeyOverride(Jump, Stored), TEXT("keys: reset restores the default key and drops the override"));
		Keys->SetKey(Jump, Original); // 还原(原来是默认键就不留改动)
		int32 MoveKeys = 0;
		for (const FEnhancedActionKeyMapping& Mapping : Keys->GetBindingContext()->GetMappings()) {
			if (Mapping.Action && Mapping.Action->GetName() == TEXT("IA_Move")) MoveKeys++;
		}
		Check(MoveKeys == 4, TEXT("keys: the four move keys are mapped to IA_Move"), FString::Printf(TEXT("%d"), MoveKeys));
	}
	if (Settings) {
		const float WorldVolume = Settings->GetSoundVolume(UForeverGameUserSettings::kWorld);
		const float PhoneVolume = Settings->GetSoundVolume(TEXT("phone"));
		Settings->SetSoundVolume(TEXT("phone"), WorldVolume > 0.5f ? 0.25f : 0.75f);
		Check(Settings->GetSoundVolume(TEXT("phone")) != WorldVolume && Settings->GetSoundVolume(TEXT("")) == WorldVolume
			&& Settings->GetSoundVolume(TEXT("no_such_category")) == WorldVolume,
			TEXT("settings: a track's category picks its volume; empty and unknown categories use the world volume"));
		Settings->SetSoundVolume(TEXT("phone"), PhoneVolume);
	}

	// 音乐流式解码：资源里的一首音乐，流式解码的总帧数和整首解码一样；跳到中间读出来的和顺序读到那里的完全一样。
	// 用工程自带的测试音乐(Forever_UE/Resource/Audio/Music)，不依赖配置的resource_paths。
	TArray<FString> MusicFiles;
	const FString MusicDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Resource/Audio/Music")));
	IFileManager::Get().FindFiles(MusicFiles, *FPaths::Combine(MusicDir, TEXT("*.mp3")), true, false);
	Check(MusicFiles.Num() > 0, TEXT("audio stream: the project has test music under Resource/Audio/Music"), MusicDir);
	if (MusicFiles.Num() > 0) {
		const FString Path = FPaths::Combine(MusicDir, MusicFiles[0]);
		TSharedPtr<TArray<uint8>, ESPMode::ThreadSafe> Bytes = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
		FFileHelper::LoadFileToArray(*Bytes, *Path);
		ForeverAudioDecode::EnsureDecodersLoaded();
		FString Error;
		FForeverAudioStreamPtr Stream = FForeverAudioStream::Open(Bytes, FPaths::GetExtension(Path), 0, Error);
		FForeverDecodedAudio Whole;
		FString WholeError;
		const bool bWhole = ForeverAudioDecode::DecodeBytes(*Bytes, FPaths::GetExtension(Path), Whole, WholeError);
		Check(Stream.IsValid() && bWhole && Stream->GetTotalFrames() * Stream->GetChannels() == Whole.NumSamples(),
			TEXT("audio stream: total frames match the whole-file decode"), Path + TEXT(" ") + Error + WholeError);
		if (Stream.IsValid() && bWhole && Stream->GetTotalFrames() > 20000) {
			const int64 At = Stream->GetTotalFrames() / 2;
			const int32 Count = 4096, Channels = Stream->GetChannels();
			TArray<int16> Read;
			Read.SetNumZeroed(Count * Channels);
			Stream->Seek(At);
			const int32 Got = Stream->Read(Read.GetData(), Count);
			const int16* Expected = reinterpret_cast<const int16*>(Whole.pcm.GetData()) + At * Channels;
			Check(Got == Count && FMemory::Memcmp(Read.GetData(), Expected, Count * Channels * sizeof(int16)) == 0,
				TEXT("audio stream: seeking to the middle reads the same samples as decoding up to there"), Path);
		}
	}

	// 打碎窗户(Framework/ForeverWindowFrameworkComponent)：对任何地图、任何mod的窗都成立的性质——没碎的窗挡子弹，打中就碎，
	// 碎了以后不再挡、也不能再碎一次；爆炸把半径内的窗打碎；Core里记的碎窗数和UE一致。
	if (UForeverWindowFrameworkComponent* Windows = Actor->GetWindowFramework(); Windows && Windows->GetWindowCount() > 0) {
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
		const FVector Origin = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		FVector Center, Outward;
		if (Windows->FindNearestIntactWindow(Origin, 1.0e7f, Center, Outward)) {
			const FVector From = Center + Outward * 80.f, To = Center - Outward * 80.f;
			FHitResult Hit;
			const bool bBlocked = World->LineTraceSingleByChannel(Hit, From, To, ECC_Pawn);
			Check(bBlocked && FVector::Dist(Hit.ImpactPoint, Center) < 40.f, TEXT("window: an intact window blocks a shot through its centre"),
				bBlocked ? FString::Printf(TEXT("hit %.0f cm from the centre"), FVector::Dist(Hit.ImpactPoint, Center)) : TEXT("nothing hit"));
			const int32 Before = Windows->GetBrokenCount();
			const bool bBroke = bBlocked && Windows->BreakWindowAt(Hit.GetComponent(), Hit.ImpactPoint, -Outward);
			Check(bBroke && Windows->GetBrokenCount() == Before + 1, TEXT("window: a shot that lands on a window breaks it"));
			FHitResult After;
			const bool bStill = World->LineTraceSingleByChannel(After, From, To, ECC_Pawn);
			Check(!bStill || FVector::Dist(After.ImpactPoint, Center) > 40.f, TEXT("window: a broken window no longer blocks the shot"),
				bStill ? FString::Printf(TEXT("still hit %.0f cm from the centre"), FVector::Dist(After.ImpactPoint, Center)) : FString());
			Check(!bBlocked || !Windows->BreakWindowAt(Hit.GetComponent(), Hit.ImpactPoint, -Outward), TEXT("window: a broken window cannot be broken again"));
		}
		if (Windows->FindNearestIntactWindow(Origin, 1.0e7f, Center, Outward)) {
			const int32 Before = Windows->GetBrokenCount();
			const int32 Broken = Windows->BreakWindowsInRadius(Center + Outward * 100.f, 250.f, /*bOcclusion=*/true);
			Check(Broken >= 1 && Windows->GetBrokenCount() == Before + Broken, TEXT("window: an explosion in front of a window breaks it"), FString::FromInt(Broken));
			FHitResult After;
			const bool bStill = World->LineTraceSingleByChannel(After, Center + Outward * 80.f, Center - Outward * 80.f, ECC_Pawn);
			Check(!bStill || FVector::Dist(After.ImpactPoint, Center) > 40.f, TEXT("window: a window broken by an explosion no longer blocks a shot"));
		}
		if (Actor->GetMap()) {
			int32 CoreBroken = 0;
			for (const auto& [Name, Building] : Actor->GetMap()->GetBuildings()) {
				if (!Building) continue;
				for (size_t Index = 0; Index < Building->GetWindowInstances().size(); Index++) if (Building->IsWindowBroken(Index)) CoreBroken++;
			}
			Check(CoreBroken == Windows->GetBrokenCount(), TEXT("window: Core records every broken window"),
				FString::Printf(TEXT("%d in Core vs %d in UE"), CoreBroken, Windows->GetBrokenCount()));
		}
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

	// 坐在多节载具的最后一节上存档，读档后要还在那一节。
	APlayerController* Controller = Actor->GetWorld()->GetFirstPlayerController();
	for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
		if (!V || !V->IsBoardable() || V->GetTransitCars().empty() || !Controller || !Cast<ACitizenElement>(Controller->GetPawn())) continue;
		const FString VehicleName = UTF8_TO_TCHAR(Name.c_str());
		Actor->GetTrafficFramework()->ApplyBoardVehicle(VehicleName, Controller, true, static_cast<int32>(V->GetTransitCars().size()));
		if (const AVehicleElement* Ridden = Cast<AVehicleElement>(Controller->GetPawn())) {
			SavedRideVehicle = VehicleName;
			SavedRideCar = Ridden->GetCarIndex();
			Check(SavedRideCar == static_cast<int32>(V->GetTransitCars().size()), TEXT("saveload: boarded the last car of a multi-car vehicle"));
		}
		break;
	}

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
	if (!SavedRideVehicle.IsEmpty()) {
		const APlayerController* Controller = Actor->GetWorld()->GetFirstPlayerController();
		const AVehicleElement* Ridden = Controller ? Cast<AVehicleElement>(Controller->GetPawn()) : nullptr;
		Check(Ridden && Ridden->IsRideMode() && Ridden->GetVehicle() && SavedRideVehicle == UTF8_TO_TCHAR(Ridden->GetVehicle()->GetName().c_str()) && Ridden->GetCarIndex() == SavedRideCar,
			TEXT("saveload: the rider is back in the same car"), FString::Printf(TEXT("%s car %d, now %d"), *SavedRideVehicle, SavedRideCar, Ridden ? Ridden->GetCarIndex() : -1));
	}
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
			BeginUnits(TEXT("commute"));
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
		BeginUnits(TEXT("junction"));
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

static std::string Q(const std::string& s) { return std::string("\"") + s + "\""; } // 字符串字面量表达式

// ride：把玩家放上飞机/火车(搭乘模式，车自己按Core时刻表跑)，实时采样PerfSeconds秒的帧时间，再下车。
// 世界里没有这类可搭乘载具(config没启用对应mod)判失败。
void UForeverTestSubsystem::BeginRide()
{
	// 默认先飞机后火车；-ForeverTestRide=plane 或 train 只搭一种(性能基线每种单独一个进程跑，配 -ForeverTestRideHour=10 保证是白天)。
	FString List = TEXT("plane,train");
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestRide="), List, false);
	RideCategories.Reset();
	List.ParseIntoArray(RideCategories, TEXT(","));
	RideHour = -1;
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestRideHour="), RideHour);
	RideSkippedIndex = -1;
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
	if (Phase == EPhase::RideSkip) {
		// 等跳时间结束，再等3秒让黑屏淡出、附近的东西生成出来。
		if (Actor->IsTimeSkipping()) {
			if (FPlatformTime::Seconds() - RideStart < 900.0) return;
			Check(false, TEXT("ride: time skip to the ride hour finishes within 900s"));
		}
		if (RideSkipDone <= 0.0) { RideSkipDone = FPlatformTime::Seconds(); return; }
		if (FPlatformTime::Seconds() - RideSkipDone < 3.0) return;
		Phase = EPhase::RideBoard;
		return;
	}
	if (Phase == EPhase::RideBoard) {
		if (RideIndex < RideCategories.Num() && RideHour >= 0 && RideSkippedIndex != RideIndex && Actor->GetPlayer()) {
			RideSkippedIndex = RideIndex;
			Time Target = *Actor->GetPlayer()->GetTime();
			Target.SetTime(RideHour, 0, 0, 0);
			if (!(*Actor->GetPlayer()->GetTime() < Target)) Target.AddDays(1);
			Check(Actor->BeginTimeSkip(Target), TEXT("ride: time skip to the ride hour started"));
			RideStart = FPlatformTime::Seconds();
			RideSkipDone = 0.0;
			Phase = EPhase::RideSkip;
			return;
		}
		if (RideIndex >= RideCategories.Num()) {
			if (RideSwitchTime > 0.0) {
				if (FPlatformTime::Seconds() - RideSwitchTime < 3.0) return; // 寻路是异步的
				// 原来的角色：重新显示、开了碰撞(或已经因为离玩家远交回Core)，正在回家或已经到家。
				const ACitizenElement* Former = RideCitizenElement.Get();
				Room* Home = RideCitizen->GetRoom();
				Room* Heading = Former ? Former->GetWalkDestination() : RideCitizen->GetWalkDestination();
				Check(!Former || (!Former->IsHidden() && Former->GetActorEnableCollision()), TEXT("ride: the former rider is visible and solid again"));
				Check(Home && (Heading == Home || RideCitizen->GetCurrentRoom() == Home), TEXT("ride: the former rider is heading home"),
					FString::Printf(TEXT("%s, %s"), Former ? TEXT("in the scene") : TEXT("handed to Core"), Heading ? TEXT("walking") : TEXT("not walking")));
				RideSwitchTime = 0.0;
			}
			WriteReport(TEXT("ride"));
			Phase = WantSuite(TEXT("saveload")) ? EPhase::SaveLoadSave : EPhase::Finish;
			return;
		}
		const FString Category = RideCategories[RideIndex];
		FString Found;
		for (const auto& [Name, Vehicle] : Actor->GetTraffic()->GetVehicles()) {
			if (!Vehicle || FString(UTF8_TO_TCHAR(Vehicle->GetCategory().c_str())) != Category) continue;
			const FString VehicleName = UTF8_TO_TCHAR(Name.c_str());
			if (Vehicle->IsBoardable() && Actor->GetTrafficFramework()->FindRouteElement(VehicleName)) { Found = VehicleName; break; }
		}
		if (Found.IsEmpty()) {
			// 搭乘火车/飞机是要覆盖的场景之一：config里没有可搭乘的这类载具就判失败，不悄悄跳过。
			Metric(TEXT("ride.") + Category + TEXT(".available"), 0);
			Check(false, TEXT("ride: a boardable ") + Category + TEXT(" exists"));
			RideIndex++;
			return;
		}
		RideCitizen = Actor->GetControlledCitizen();
		RideCitizenElement = Cast<ACitizenElement>(Controller->GetPawn());
		RideCitizenRoom = RideCitizen ? RideCitizen->GetCurrentRoom() : nullptr;
		// 多节车厢：站在哪节旁边上的就是哪节，下车也在那节旁边。每节上下一次，再照常上车采样。
		if (AVehicleElement* Head = Actor->GetTrafficFramework()->FindRouteElement(Found); Head && Head->GetCar(1) && RideCitizenElement.IsValid()) {
			ACitizenElement* Walker = RideCitizenElement.Get();
			const FTransform Before = Walker->GetActorTransform();
			int32 Cars = 0, RightCar = 0, RightExit = 0;
			for (int32 Index = 0; AVehicleElement* Car = Head->GetCar(Index); Index++) {
				Cars++;
				const Vehicle* Core = Car->GetVehicle();
				const FVector Beside = Car->GetActorTransform().TransformPositionNoScale(FVector(Core->GetExitOffsetX(), Core->GetExitOffsetY(), Core->GetExitOffsetZ()));
				Walker->SetActorLocation(Beside, false, nullptr, ETeleportType::TeleportPhysics);
				Actor->GetTrafficFramework()->ApplyBoardVehicle(Found, Controller, true);
				if (Controller->GetPawn() == Car) RightCar++;
				Actor->GetTrafficFramework()->ApplyLeaveVehicle(FString(), Controller, true);
				if (Controller->GetPawn() == Walker && FVector::Dist(Walker->GetActorLocation(), Beside) < 10.f) RightExit++;
			}
			Walker->SetActorTransform(Before, false, nullptr, ETeleportType::TeleportPhysics);
			Metric(TEXT("ride.") + Category + TEXT(".cars"), Cars);
			Check(RightCar == Cars, TEXT("ride: boarding picks the nearest car of the ") + Category, FString::Printf(TEXT("%d of %d"), RightCar, Cars));
			Check(RightExit == Cars, TEXT("ride: leaving puts the rider beside the same car of the ") + Category, FString::Printf(TEXT("%d of %d"), RightExit, Cars));
		}
		Actor->GetTrafficFramework()->ApplyBoardVehicle(Found, Controller);
		const AVehicleElement* Ridden = Cast<AVehicleElement>(Controller->GetPawn());
		const bool bOnBoard = Ridden && Ridden->IsRideMode();
		Check(bOnBoard, TEXT("ride: boarded a ") + Category, Found);
		if (!bOnBoard) { RideIndex++; return; }
		// 坐车期间他仍然是玩家操控的市民：这时来的调度(走路)和瞬移都不能动他，不然下车时人就不在了。
		Check(RideCitizen && Actor->GetControlledCitizen() == RideCitizen, TEXT("ride: the rider still counts as player-controlled on the ") + Category);
		if (ACitizenElement* Rider = RideCitizenElement.Get(); Rider && RideCitizen && Actor->GetPopulaceFramework()) {
			RideCitizenLocation = Rider->GetActorLocation();
			Room* Other = nullptr;
			for (const auto& [Name, B] : Actor->GetMap()->GetBuildings()) {
				if (Other || !B) continue;
				for (Room* R : B->GetRooms()) if (R && R != RideCitizenRoom) { Other = R; break; }
			}
			if (Other) {
				Actor->GetPopulaceFramework()->TeleportCitizen(RideCitizen, Other);
				Actor->GetPopulaceFramework()->RequestWalk(RideCitizen, Other);
			}
		}
		Metric(TEXT("ride.") + Category + TEXT(".available"), 1);
		RideFrames.Reset();
		RideCamera.Reset();
		RideWorldDt.Reset();
		RideStaleFrames = RideFollowFrames = 0;
		BeginUnits(TEXT("ride.") + Category);
		RideStart = FPlatformTime::Seconds();
		Phase = EPhase::RideRun;
		return;
	}
	// RideRun
	RideFrames.Add(DeltaTime);
	// 测试用的是引擎核心Ticker，在整个世界Tick(含物理和相机更新)之后跑：这时运动学载具应该正好摆在Core这一帧的时刻表位置上。
	// 对不上说明它的刚体还在模拟(摆好后又被重力/地面挤动)，或者比推进时刻表的Framework先Tick读到了上一帧的位置，镜头都会抖。
	if (const AVehicleElement* Riding = Cast<AVehicleElement>(Controller->GetPawn())) {
		const Vehicle* Core = Riding->GetVehicle();
		if (Core && Core->GetRoute() && !Core->IsPhysicsDriven()) {
			float X, Y, Z, Yaw;
			Core->GetTransform(X, Y, Z, Yaw);
			// 多节车厢：坐的可能是后面某一节，它的位姿在GetCarPoses里。
			if (const int32 CarIndex = Riding->GetCarIndex(); CarIndex > 0) {
				const Vehicle::CarPose& Pose = Core->GetCarPoses()[CarIndex - 1];
				X = Pose.x; Y = Pose.y; Z = Pose.z;
			}
			RideFollowFrames++;
			if (FVector::Dist(Riding->GetActorLocation(), FVector(X, Y, Z) * 1000.f) > 1.f) RideStaleFrames++;
		}
	}
	if (Controller->PlayerCameraManager) {
		RideCamera.Add(Controller->PlayerCameraManager->GetCameraLocation());
		RideWorldDt.Add(World->GetDeltaSeconds());
	}
	if (FPlatformTime::Seconds() - RideStart < PerfSeconds) return;
	const FString Category = RideCategories[RideIndex];
	// 相机世界速度相邻两帧相差超过30%(且不是几乎停着)记一次跳变：载具在平稳走时刻表时应该接近0。
	int32 CameraJumps = 0, CameraMoving = 0;
	for (int32 i = 2; i < RideCamera.Num(); i++) {
		const float Dt0 = RideWorldDt[i - 1], Dt1 = RideWorldDt[i];
		if (Dt0 <= 0.f || Dt1 <= 0.f) continue;
		const float V0 = FVector::Dist(RideCamera[i - 1], RideCamera[i - 2]) / Dt0;
		const float V1 = FVector::Dist(RideCamera[i], RideCamera[i - 1]) / Dt1;
		const float VMax = FMath::Max(V0, V1);
		if (VMax < 100.f) continue;
		CameraMoving++;
		if (FMath::Abs(V1 - V0) > 0.3f * VMax) CameraJumps++;
	}
	Metric(TEXT("ride.") + Category + TEXT(".follow_frames"), RideFollowFrames);
	Metric(TEXT("ride.") + Category + TEXT(".stale_frames"), RideStaleFrames);
	Metric(TEXT("ride.") + Category + TEXT(".camera_moving_frames"), CameraMoving);
	Metric(TEXT("ride.") + Category + TEXT(".camera_jumps"), CameraJumps);
	Check(RideStaleFrames == 0, TEXT("ride: the ridden ") + Category + TEXT(" sits on this frame's schedule pose every frame"),
		FString::Printf(TEXT("%d of %d frames stale"), RideStaleFrames, RideFollowFrames));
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
	const AVehicleElement* Ridden = Cast<AVehicleElement>(Controller->GetPawn());
	Check(Ridden && Ridden->IsRideMode(), TEXT("ride: still aboard the ") + Category + TEXT(" after the sample"));
	const ACitizenElement* Rider = RideCitizenElement.Get();
	Check(Rider && RideCitizen && RideCitizen->GetCurrentRoom() == RideCitizenRoom && FVector::Dist(Rider->GetActorLocation(), RideCitizenLocation) < 50.f,
		TEXT("ride: walk and teleport requests left the rider of the ") + Category + TEXT(" alone"),
		Rider ? FString::Printf(TEXT("moved %.0fcm"), FVector::Dist(Rider->GetActorLocation(), RideCitizenLocation)) : FString(TEXT("the rider's actor is gone")));
	if (RideIndex + 1 < RideCategories.Num()) {
		Actor->GetTrafficFramework()->ApplyLeaveVehicle(FString(), Controller, true);
		Check(Controller->GetPawn() && Controller->GetPawn() == RideCitizenElement.Get(), TEXT("ride: left the ") + Category + TEXT(" as the same citizen"));
	}
	else {
		// 最后一辆：不下车，直接换一个人操控。
		Citizen* Next = nullptr;
		for (Citizen* C : Actor->GetPopulace()->GetCitizens()) if (C && C != RideCitizen && C->IsActive() && C->GetCurrentRoom()) { Next = C; break; }
		if (Next && RideCitizen) {
			ChangeControlChange Switch(Q(Next->GetName()));
			Actor->ApplyChange(&Switch, ScriptContext());
			RideSwitchTime = FPlatformTime::Seconds();
		}
		Check(Next && Actor->GetControlledCitizen() == Next, TEXT("ride: switched to another citizen while riding the ") + Category);
	}
	RideIndex++;
	Phase = EPhase::RideBoard;
}

// changes：对每一种Change在主线程上同步执行并计时(AForeverFrameworkActor::ApplyChange)，每种执行10次，记首次(冷)、除首次外的平均和除首次外的最大耗时。
// 参数尽量用世界里取得到的真实市民/房间/载具/建筑；取不到的用占位值，这种情况走的是"找不到目标"的快速失败路径，
// 耗时只代表入口开销，指标里用 .real_args=0 标出。会修改世界状态，建议单独跑或放在其它套件之后。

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
	Add("set_value", true, [] { return new SetValueChange("self.user.changes_test", "1"); });
	Add("remove_value", true, [] { return new RemoveValueChange("self.user.changes_test"); });
	Add("global_setting", true, [] { return new GlobalSettingChange("time_flow_ratio", "10"); });
	Add("request_get", true, [] { return new RequestGetChange("random citizen", "", "self.user.changes_request"); });
	Add("request_post", true, [] { return new RequestPostChange("global setting", "{\"key\":\"'time_flow_ratio'\",\"value\":\"10\"}", "self.user.changes_request"); });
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
	Add("for_range", true, [] { return new ForRangeChange("self.user.changes_i", "0", "9", "1", { new DebugPrintChange("changes for_range") }); });
	// ---- 市民 ----
	Add("npc_teleport", bCitizens, [&] { return new NPCTeleportChange(Q(NameA), Q(AddrB)); });
	Add("npc_navigate", bCitizens, [&] { return new NPCNavigateChange(Q(NameA), Q(AddrB)); });
	Add("citizen_flee", bCitizens, [&] { return new CitizenFleeChange(Q(NameA), Q(NameB)); });
	Add("send_sms", bCitizens, [&] { return new SendSmsChange(Q(NameA), Q(NameB), Q("changes test"), { Q("ok"), Q("no") }, Q("changes_test")); });
	Add("npc_revive", false, [&] { return new NPCReviveChange(Q(NameA), "50"); });
	Add("assign_task", false, [&] { return new AssignTaskChange(Q("deliver"), Q(AddrB), { Q("") }, ""); });
	Add("pay_wage", false, [] { return new PayWageChange("0"); });
	Add("hire_npc", false, [&] { return new HireNpcChange(Q(NameA), Q(AddrB)); }); // AddrB是住宅，没有公司：量查找，打一条警告
	Add("transfer_money", bCitizens, [&] { return new TransferMoneyChange("government", "", "citizen", Q(NameA), "100"); });
	Add("spawn_npc", true, [] { return new SpawnNpcChange("", Q("changes_npc"), Q("male"), Q("2000-01-01"), "", "", "", "", "", "", {}, "", ""); });
	// ---- 玩家/世界 ----
	Add("teleport_player", bCitizens, [&] { return new TeleportPlayerChange(Q(AddrB)); });
	Add("change_control", bCitizens, [&] { return new ChangeControlChange(Q(NameB)); });
	Add("change_weather", true, [] { return new ChangeWeatherChange(Q("rain"), "0.5"); });
	Add("change_wind", true, [] { return new ChangeWindChange("0.6"); });
	Add("player_sleep", true, [] { return new PlayerSleepChange("0"); });
	Add("satisfy_service", true, [] { return new SatisfyServiceChange("", "\"food\"", "0.01"); }); // 空target=玩家当前操控的市民
	// ---- 武器/特效/音效(脚本统一的开火和爆炸，见weapon_script_unification) ----
		Add("spawn_effect", true, [&] { return new SpawnEffectChange(Q("/Game/Asset/Basic/Effects/Weapon/BP_BulletImpact"), "1", "", Here); });
		Add("sound_effect", true, [&] { return new SoundEffectChange(Q("/Game/Asset/Core/Sound/camera"), Here); });
	// 找不到的界面类(主程序自己没有UModWidget蓝图)：只走"求值路径、加载类"的入口，打一条Warning，不显示。
	Add("open_widget", false, [] { return new OpenWidgetChange(Q("/Game/changes_no_such_widget")); });
	Add("close_widget", false, [] { return new CloseWidgetChange(Q("/Game/changes_no_such_widget")); });
	// 主程序自带的蓝图Actor(枪击特效，自己会消失)；火箭弹蓝图2026-12-11搬进了Sample mod，测试不依赖具体mod。
		Add("spawn_actor", true, [&] { return new SpawnActorChange(Q("/Game/Asset/Basic/Effects/Weapon/BP_BulletImpact"), Above, Q("(0, 0, 1)")); });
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
	BeginUnits(TEXT("traffic"));
	TRACE_BEGIN_REGION(TEXT("ForeverTest traffic")); // 用 -trace=cpu 跑时，Insights 里按这段区域看耗时(TimingInsights.ExportTimerStatistics -region=)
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
	TRACE_END_REGION(TEXT("ForeverTest traffic"));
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

// lights：车灯(VehicleElement.md"车灯")。跳到晚上，时间流速1(现实1秒=游戏1分钟，车流照常按现实时间开；别用traffic的30倍，几十秒就天亮了)，
// 玩家每隔几秒被放到一辆行驶中的车前方面朝它，检查每辆载具Actor传给SetLightBrightness的亮度 = 路灯组件那一刻的亮度 × 在用(玩家在开、
// 有司机且没停在车位里、或者是线路车)；然后展示环节(BeginLightsShowcase)给每种实现了SetLightBrightness的载具蓝图拍车头/车尾两张图，
// 再拍一辆主程序拼出来的线路车(只给网格，灯罩常亮)。再跳到白天，检查亮度都是0。只测通用行为，不认具体车型。
namespace
{
	constexpr int32 kLightsNightHour = 20;
	constexpr int32 kLightsDayHour = 10;
	constexpr double kLightsHopSeconds = 6.0;
	constexpr double kLightsCheckDelay = 2.0;   // 传送后等载具Actor生成、车灯Tick过再查
	constexpr float kLightsViewDistance = 1500.f; // 传送时玩家站在车前方多远(UE单位)
	constexpr float kLightsShotDistance = 650.f;  // 展示截图相机离车身中心多远(沿车头/车尾方向)
}

void UForeverTestSubsystem::BeginLights()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	if (!Actor || !Actor->GetPlayer() || !Actor->GetLampFramework()) {
		Check(false, TEXT("lights: framework, player and lamp framework available"));
		WriteReport(TEXT("lights"));
		bLightsDone = true;
		BeginTimedSuites();
		return;
	}
		PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
	Time Target = *Actor->GetPlayer()->GetTime();
	Target.SetTime(kLightsNightHour, 0, 0, 0);
	if (!(*Actor->GetPlayer()->GetTime() < Target)) Target.AddDays(1);
	Check(Actor->BeginTimeSkip(Target), TEXT("lights: time skip to night started"));
	LightsPhaseStart = FPlatformTime::Seconds();
	LightsHops = LightsPeakLit = LightsMismatches = 0;
	LightsShots = 0;
	bLightsShowSpot = false;
	LightsShowMeshOnly = nullptr;
	bLightsRecheck = false;
	LightsSuspects.Reset();
	Phase = EPhase::LightsNightSkip;
}

int32 UForeverTestSubsystem::CheckVehicleLights(TMap<FString, FString>& outBad)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!World || !Actor->GetLampFramework()) return 0;
	const float Night = Actor->GetLampFramework()->GetBrightness();
	int32 Lit = 0;
	for (TActorIterator<AVehicleElement> It(World); It; ++It) {
		AVehicleElement* Element = *It;
		if (!Element || Element->IsHidden() || Element->IsActorBeingDestroyed()) continue; // 正在拆的车(隐藏着等销毁)
		const float Expect = Element->IsInUse() ? Night : 0.f;
		if (Element->GetLightBrightness() != Expect) {
			AController* Owner = Element->GetController();
			outBad.Add(Element->GetName(), FString::Printf(TEXT("%s(brightness %.2f expect %.2f; kinematic %d begun %d tick %d core %d controller %s)"), *Element->GetClass()->GetName(),
				Element->GetLightBrightness(), Expect, Element->IsKinematicMode() ? 1 : 0,
				Element->HasActorBegunPlay() ? 1 : 0, Element->IsActorTickEnabled() ? 1 : 0, Element->GetVehicle() ? 1 : 0,
				Owner ? *Owner->GetClass()->GetName() : TEXT("none")));
		}
		if (Element->GetLightBrightness() > 0.f) Lit++;
	}
	return Lit;
}

void UForeverTestSubsystem::ConfirmLightMismatches(const FString& Stage)
{
	bLightsRecheck = false;
	if (LightsSuspects.Num() == 0) return;
	TMap<FString, FString> Now;
	CheckVehicleLights(Now);
	TArray<FString> Confirmed;
	for (const TPair<FString, FString>& Pair : Now) {
		if (LightsSuspects.Contains(Pair.Key)) Confirmed.Add(Pair.Value);
	}
	LightsSuspects.Reset();
	if (Confirmed.Num() == 0) return;
	LightsMismatches += Confirmed.Num();
	UE_LOG(LogTemp, Warning, TEXT("ForeverTest lights %s: %d vehicle(s) with wrong light state: %s"), *Stage, Confirmed.Num(), *FString::Join(Confirmed, TEXT(", ")));
}

void UForeverTestSubsystem::TickLights(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Actor || !Controller || !Controller->GetPawn() || !Actor->GetTraffic() || !Actor->GetLampFramework()) {
		Check(false, TEXT("lights: framework, player controller and pawn available"));
		WriteReport(TEXT("lights"));
		bLightsDone = true;
		BeginTimedSuites();
		return;
	}
	const double Now = FPlatformTime::Seconds();
	switch (Phase) {
	case EPhase::LightsNightSkip:
	case EPhase::LightsDaySkip:
		if (Actor->IsTimeSkipping()) {
			if (Now - LightsPhaseStart > 900.0) {
				Check(false, TEXT("lights: time skip finishes within 900s"));
				WriteReport(TEXT("lights"));
				bLightsDone = true;
				BeginTimedSuites();
			}
			return;
		}
		LightsPhaseStart = Now;
		if (Phase == EPhase::LightsNightSkip) {
			SetTimeFlow(1.0); // 现实1秒=游戏1分钟：车流照常按现实时间开，跑完整段都还是夜里
			LightsLastHop = 0.0;
			Phase = EPhase::LightsNightRun;
		}
		else {
			Phase = EPhase::LightsDayCheck;
		}
		return;
	case EPhase::LightsNightRun: {
		if (bLightsRecheck) ConfirmLightMismatches(TEXT("night"));
		double RunSeconds = 90.0;
		FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestLightsSeconds="), RunSeconds);
		if (LightsLastHop <= 0.0 || Now - LightsLastHop >= kLightsHopSeconds) {
			LightsLastHop = Now;
			TArray<Vehicle*> Driving;
			for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
				if (V && V->IsDriving()) Driving.Add(V);
			}
			if (Driving.Num() > 0) {
				Vehicle* Target = Driving[LightsHops++ % Driving.Num()];
				float X, Y, Z, Yaw;
				Target->GetTransform(X, Y, Z, Yaw);
				LightsShowSpot = FVector(X, Y, Z);   // 行驶中的车所在处一定是路面，后面展示环节把车摆在这里
				LightsShowYaw = Yaw;
				bLightsShowSpot = true;
				const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
				Controller->GetPawn()->SetActorLocation(FVector(X, Y, Z) + Forward * kLightsViewDistance + FVector(0.f, 0.f, 150.f), false, nullptr, ETeleportType::TeleportPhysics);
				Controller->SetControlRotation(FRotator(-8.f, Yaw + 180.f, 0.f));
			}
			return;
		}
		if (Now - LightsLastHop < kLightsCheckDelay) return;
		if (Now - LightsLastHop < kLightsCheckDelay + DeltaTime + 0.001) {
			LightsSuspects.Reset();
			const int32 Lit = CheckVehicleLights(LightsSuspects);
			bLightsRecheck = LightsSuspects.Num() > 0;
			LightsPeakLit = FMath::Max(LightsPeakLit, Lit);
		}
		if (Now - LightsPhaseStart < RunSeconds) return;
		Metric(TEXT("lights.hops"), LightsHops);
		Metric(TEXT("lights.peak_lit_vehicles"), LightsPeakLit);
		Check(Actor->GetLampFramework()->GetBrightness() > 0.f, TEXT("lights: still night at the end of the night stage"), UTF8_TO_TCHAR(Actor->GetPlayer()->GetTime()->ToString(true, true).c_str()));
		Check(LightsHops > 0, TEXT("lights: found driving vehicles at night"), FString::Printf(TEXT("%d hops"), LightsHops));
		Check(LightsPeakLit > 0, TEXT("lights: some vehicle has its lights on at night"), FString::Printf(TEXT("peak %d"), LightsPeakLit));
		BeginLightsShowcase();
		return;
	}
	case EPhase::LightsShowcase:
		TickLightsShowcase();
		return;
	case EPhase::LightsDayCheck: {
		if (Now - LightsPhaseStart < kLightsCheckDelay) return;
		if (!bLightsRecheck) {
			// 第一帧：记下可疑的车，下一帧复查后再出结论。
			LightsSuspects.Reset();
			CheckVehicleLights(LightsSuspects);
			bLightsRecheck = true;
			return;
		}
		ConfirmLightMismatches(TEXT("day"));
		TMap<FString, FString> Ignored;
		const int32 Lit = CheckVehicleLights(Ignored);
		Check(Actor->GetLampFramework()->GetBrightness() == 0.f, TEXT("lights: day brightness is off"));
		Check(Lit == 0, TEXT("lights: no vehicle lights during the day"), FString::Printf(TEXT("%d lit"), Lit));
		Metric(TEXT("lights.mismatches"), LightsMismatches);
		Check(LightsMismatches == 0, TEXT("lights: every vehicle's light brightness matches night x in use"), FString::Printf(TEXT("%d mismatches, see log"), LightsMismatches));
		SetTimeFlow(PerfSavedFlow);
		WriteReport(TEXT("lights"));
		bLightsDone = true;
		BeginTimedSuites();
		return;
	}
	default:
		return;
	}
}

// lights的展示环节：夜里在路上(传送时记下的行驶中车辆位置)把每种实现了SetLightBrightness的载具蓝图各生成一辆，给它一个默认AI控制器
// (没有Core车+有控制器=在用)，隐藏玩家，用专用相机(ACameraActor，拍完切回玩家)对着它拍两张：车头、车尾，截图名 lights_<类名>_front/rear.png。
// 生成后先查亮度，再拍。最后对准一辆主程序拼出来的线路车(只给网格，灯罩在网格里常亮)拍一张 lights_meshonly_<载具名>.png。
// 只认"实现了SetLightBrightness的AVehicleElement蓝图"和IsMeshOnly，不认具体车型。
void UForeverTestSubsystem::BeginLightsShowcase()
{
	LightsShowClasses.Reset();
	static const FName LightEvent(TEXT("SetLightBrightness"));
	for (TObjectIterator<UClass> It; It; ++It) {
		UClass* Class = *It;
		if (!Class->IsChildOf(AVehicleElement::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists | CLASS_Deprecated)) continue;
		if (Class->GetName().StartsWith(TEXT("SKEL_")) || Class->GetName().StartsWith(TEXT("REINST_"))) continue;
		if (Class->IsFunctionImplementedInScript(LightEvent)) LightsShowClasses.Add(Class);
	}
	LightsShowClasses.Sort([](const UClass& A, const UClass& B) { return A.GetName() < B.GetName(); });
	Metric(TEXT("lights.showcase_classes"), LightsShowClasses.Num());
	LightsShowIndex = 0;
	LightsShowStep = 0;
	LightsShowAt = FPlatformTime::Seconds();
	Phase = EPhase::LightsShowcase;
	if (!bLightsShowSpot || LightsShowClasses.Num() == 0) {
		Check(false, TEXT("lights: showcase has a road spot and vehicle classes that implement SetLightBrightness"), FString::Printf(TEXT("spot %d, classes %d"), bLightsShowSpot ? 1 : 0, LightsShowClasses.Num()));
		LightsShowIndex = LightsShowClasses.Num();
	}
}

void UForeverTestSubsystem::TickLightsShowcase()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const double Now = FPlatformTime::Seconds();
	if (Now < LightsShowAt) return;

	// 专用相机(玩家相机有弹簧臂，会被墙/树挡得缩回去，构图不确定)：放在目标车头/车尾斜前方，对准车身中心。
	auto Aim = [&](const AActor* Target, bool bFront, float Distance) {
		// 大的载具(船、飞机)按包围盒拉远，整车都进画面。
		if (Target) {
			FVector Origin, Extent;
			Target->GetActorBounds(true, Origin, Extent);
			Distance = FMath::Max(Distance, Extent.Size2D() * 1.4f);
		}
		const FVector CarForward = Target ? Target->GetActorForwardVector().GetSafeNormal2D() : FRotator(0.f, LightsShowYaw, 0.f).Vector();
		const FVector CarRight(-CarForward.Y, CarForward.X, 0.f);
		const FVector Center = (Target ? Target->GetActorLocation() : LightsShowSpot) + FVector(0.f, 0.f, 80.f);
		const FVector Eye = Center + CarForward * (bFront ? Distance : -Distance) + CarRight * (Distance * 0.4f) + FVector(0.f, 0.f, 60.f + Distance * 0.1f);
		if (!LightsShowCamera.IsValid()) {
			FActorSpawnParameters CameraParams;
			CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			LightsShowCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, FRotator::ZeroRotator, CameraParams);
		}
		if (ACameraActor* Camera = LightsShowCamera.Get()) {
			Camera->SetActorLocationAndRotation(Eye, (Center - Eye).Rotation());
			Controller->SetViewTarget(Camera);
		}
	};
	auto Shot = [&](const FString& Name) {
		FScreenshotRequest::RequestScreenshot(OutDir / FString::Printf(TEXT("lights_%s.png"), *Name), /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
		LightsShots++;
	};

	if (World && Pawn && LightsShowIndex >= LightsShowClasses.Num() && LightsShowStep < 100) LightsShowStep = 100; // 蓝图拍完：拍拼出来的线路车
	if (!World || !Pawn || LightsShowStep >= 200) {
		Check(LightsShowClasses.Num() > 0 && LightsShots == LightsShowClasses.Num() * 2 + (LightsShowMeshOnly.IsValid() ? 1 : 0), TEXT("lights: showcase screenshots taken (front and rear per vehicle class, one mesh-only route vehicle)"),
			FString::Printf(TEXT("%d shots for %d classes in %s"), LightsShots, LightsShowClasses.Num(), *OutDir));
		if (Pawn) Pawn->SetActorHiddenInGame(false);
		if (Controller && Pawn) Controller->SetViewTarget(Pawn);
		if (LightsShowCamera.IsValid()) LightsShowCamera->Destroy();
		if (LightsShowActor.IsValid()) LightsShowActor->Destroy();
		Time Target = *Actor->GetPlayer()->GetTime();
		Target.SetTime(kLightsDayHour, 0, 0, 0);
		if (!(*Actor->GetPlayer()->GetTime() < Target)) Target.AddDays(1);
		Check(Actor->BeginTimeSkip(Target), TEXT("lights: time skip to day started"));
		LightsSuspects.Reset();
		bLightsRecheck = false;
		LightsPhaseStart = Now;
		Phase = EPhase::LightsDaySkip;
		return;
	}

	if (LightsShowStep >= 100) {
		// 主程序拼出来的线路车(只给网格)：在开着，对准它此刻的位置，隔一帧再对一次就拍。
		AVehicleElement* MeshOnly = LightsShowMeshOnly.Get();
		if (LightsShowStep == 100) {
			for (TActorIterator<AVehicleElement> It(World); It; ++It) {
				if (It->IsMeshOnly() && It->GetVehicle()) { MeshOnly = *It; break; }
			}
			LightsShowMeshOnly = MeshOnly;
			Metric(TEXT("lights.mesh_only_found"), MeshOnly ? 1 : 0);
			if (!MeshOnly) { LightsShowStep = 200; return; }
			Pawn->SetActorHiddenInGame(true);
			Aim(MeshOnly, true, 2200.f);
			LightsShowAt = Now + 1.5; // 等远处的地形/网格加载
			LightsShowStep = 101;
			return;
		}
		if (LightsShowStep == 101) {
			Aim(MeshOnly, true, 2200.f);
			LightsShowAt = Now + 0.1;
			LightsShowStep = 102;
			return;
		}
		Aim(MeshOnly, true, 2200.f);
		Shot(TEXT("meshonly_") + (MeshOnly && MeshOnly->GetVehicle() ? FString(UTF8_TO_TCHAR(MeshOnly->GetVehicle()->GetName().c_str())) : FString(TEXT("gone"))));
		LightsShowAt = Now + 0.3;
		LightsShowStep = 200;
		return;
	}

	UClass* Class = LightsShowClasses[LightsShowIndex];
	const FString ClassName = Class->GetName();
	const FVector Forward = FRotator(0.f, LightsShowYaw, 0.f).Vector();
	switch (LightsShowStep) {
	case 0: { // 生成，空挡停着(不能踩刹车：bReverseAsBrake下低速踩刹车是倒挡，车会倒着开走)
		Pawn->SetActorHiddenInGame(true);
		// 沿路往前找一个8米内没有别的车的位置(路上的车会把它撞开)。
		FVector Place = LightsShowSpot;
		for (int32 Try = 0; Try < 8; Try++) {
			const FVector Candidate = LightsShowSpot + Forward * (Try * 1500.f);
			bool bClear = true;
			for (TActorIterator<AVehicleElement> It(World); It; ++It) {
				if (FVector::Dist2D(It->GetActorLocation(), Candidate) < 800.f) { bClear = false; break; }
			}
			if (bClear) { Place = Candidate; break; }
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AVehicleElement* Element = World->SpawnActor<AVehicleElement>(Class, Place + FVector(0.f, 0.f, 50.f), FRotator(0.f, LightsShowYaw, 0.f), Params);
		LightsShowActor = Element;
		if (Element) {
			Element->SpawnDefaultController();
			Element->ApplyDriveInput(0.f, 0.f, 0.f);
		}
		LightsShowAt = Now + 1.0;
		break;
	}
	case 1: // 车落地停稳后对准车头(按车的实际位置算)
		Aim(LightsShowActor.Get(), true, kLightsShotDistance);
		LightsShowAt = Now + 1.2;
		break;
	case 2: { // 查亮度，再对一次，下一步拍车头
		AVehicleElement* Element = LightsShowActor.Get();
		Check(Element && Element->GetLightBrightness() == 1.f, FString::Printf(TEXT("lights: showcase %s has light brightness 1 at night"), *ClassName),
			Element ? FString::Printf(TEXT("brightness %.2f"), Element->GetLightBrightness()) : TEXT("spawn failed"));
		Aim(Element, true, kLightsShotDistance);
		LightsShowAt = Now + 0.2;
		break;
	}
	case 3:
		Shot(ClassName + TEXT("_front"));
		LightsShowAt = Now + 0.2;
		break;
	case 4: // 转到车尾
		Aim(LightsShowActor.Get(), false, kLightsShotDistance);
		LightsShowAt = Now + 1.2;
		break;
	case 5:
		Aim(LightsShowActor.Get(), false, kLightsShotDistance);
		Shot(ClassName + TEXT("_rear"));
		LightsShowAt = Now + 0.3;
		break;
	default: // 删掉这辆车，下一种
		if (LightsShowActor.IsValid()) LightsShowActor->Destroy();
		LightsShowActor = nullptr;
		LightsShowIndex++;
		LightsShowStep = -1;
		LightsShowAt = Now + 0.2;
		break;
	}
	LightsShowStep++;
}

// streaming：流式收回的条件和渐显渐隐(2026-12-15)。时钟几乎停住，依次：
//   飞机  玩家在空中下来，飞机继续滑翔；离相机再远，只要还高又还在飞就不收回；挪到远处很低的地方才渐隐收回。
//   车    刚生成从透明开始、2秒后换回原材质；离相机100米不收回；170米先渐隐，途中回到100米就淡回来；再到170米淡完收回。
//   市民  走路途中玩家走远，渐隐后交还Core，目的地不丢。
namespace {
	constexpr float kStreamPlaneHeight = 60000.f, kStreamPlaneSpeed = 7000.f;
	constexpr float kStreamNear = 10000.f, kStreamFar = 17000.f; // 默认的收回距离160米，各留余量
	constexpr float kStreamClose = 1000.f; // 停车替身换回真车的距离(20米)以内；这时只抬高1.5米(交通组件的距离把高度差放大5倍，抬5米就算25米了)

	bool HasFadeMaterial(const UMeshComponent* Mesh)
	{
		const UMaterialInstanceDynamic* Dynamic = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
		return Dynamic && Dynamic->Parent && Dynamic->Parent->GetName().StartsWith(TEXT("MI_Fade_"));
	}

	// 身上每个看得见的网格都换上了渐变材质、并收到了透明程度；返回没做到的那些(空串=全做到了)。
	FString UnfadedMeshes(const AActor* Target)
	{
		FString Result;
		TInlineComponentArray<UMeshComponent*> Meshes;
		Target->GetComponents(Meshes, true);
		for (const UMeshComponent* Mesh : Meshes) {
			if (Mesh->bHiddenInGame || Mesh->GetNumMaterials() == 0 || (!Mesh->IsA<USkinnedMeshComponent>() && !Mesh->IsA<UStaticMeshComponent>())) continue;
			const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
			const float Hidden = Data.IsValidIndex(UStreamFadeComponent::kHiddenDataIndex) ? Data[UStreamFadeComponent::kHiddenDataIndex] : 0.f;
			if (!HasFadeMaterial(Mesh) || Hidden <= 0.f) Result += FString::Printf(TEXT(" %s(%s, %.2f)"), *Mesh->GetName(), *GetNameSafe(Mesh->GetMaterial(0)), Hidden);
		}
		return Result;
	}
}

void UForeverTestSubsystem::BeginStreaming()
{
	bStreamDone = true;
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && Actor->GetTraffic() && Actor->GetTrafficFramework()) {
		for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
			if (!V || V->GetCategory() != "plane" || V->GetRoute()) continue;
			Actor->GetTrafficFramework()->ApplyEnterVehicle(UTF8_TO_TCHAR(Name.c_str()), Controller, true);
			StreamVehicle = Cast<AVehicleElement>(Controller->GetPawn());
			if (StreamVehicle.IsValid()) break;
		}
	}
	AVehicleElement* Plane = StreamVehicle.Get();
	Check(Plane != nullptr, TEXT("streaming: entered a parked plane"));
	if (!Plane) { EndStreaming(); return; }
		PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
	bStreamFlowChanged = true;
	SetTimeFlow(0.001);
	Check(Plane->GetStreamFade()->GetHidden() == 0.f && !HasFadeMaterial(Plane->GetCarMesh()), TEXT("streaming: the vehicle the player drives is fully visible at once"));
	Plane->SetActorLocationAndRotation(Plane->GetActorLocation() + FVector(0.f, 0.f, kStreamPlaneHeight), FRotator(0.f, Plane->GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Plane->GetCarMesh()->SetPhysicsLinearVelocity(Plane->GetActorForwardVector() * kStreamPlaneSpeed);
	StreamStep = EStreamStep::PlaneFly;
	StreamStepStart = World->GetTimeSeconds();
	Phase = EPhase::StreamRun;
}

// streaming的最后几步：被打死的市民变成尸体、尸体按距离销毁和重新出现、复活时清掉(Framework/ForeverPopulaceFrameworkComponent.md"尸体")。
// 只测通用规则：这几步不走DamageCitizen(它会广播citizen_decease，日程脚本可能马上把人复活)，直接调它里面的步骤；完整入口最后单独打一个人。
bool UForeverTestSubsystem::BeginStreamCorpse()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UForeverPopulaceFrameworkComponent* Populace = Actor->GetPopulaceFramework();
	StreamVictim = nullptr;
	for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
		if (!C || !C->IsActive() || !C->IsInSimulation() || C == Actor->GetControlledCitizen() || C == StreamCitizen) continue;
		if (!C->GetCurrentRoom() || !C->GetHousehold() || C->IsWalking()) continue;
		StreamVictim = C;
		break;
	}
	ACitizenElement* Element = StreamVictim ? Populace->FindOrSpawnCitizenByName(UTF8_TO_TCHAR(StreamVictim->GetName().c_str())) : nullptr;
	Check(Element != nullptr, TEXT("streaming: a citizen to kill"));
	if (!Element) return false;
	StreamWalker = Element;
	StreamFrom = Element->GetActorLocation();
	PlaceStreamPlayer(StreamFrom + FVector(600.f, 0.f, 100.f));
	StreamStep = EStreamStep::CorpseKill;
	StreamStepStart = Actor->GetWorld()->GetTimeSeconds();
	bStreamSawFade = false;
	return true;
}

void UForeverTestSubsystem::NextStreamStep()
{
	StreamStep = static_cast<EStreamStep>(static_cast<uint8>(StreamStep) + 1);
	StreamStepStart = Framework->GetWorld()->GetTimeSeconds();
	bStreamSawFade = false;
}

// 把玩家操控的人停在一个地方(不往下掉)，相机跟着过去。
void UForeverTestSubsystem::PlaceStreamPlayer(const FVector& Location)
{
	ACharacter* Player = Cast<ACharacter>(Framework->GetWorld()->GetFirstPlayerController()->GetPawn());
	if (!Player) return;
	Player->GetCharacterMovement()->StopMovementImmediately();
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
}

void UForeverTestSubsystem::TickStreaming()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!World) { EndStreaming(); return; }
	UForeverTrafficFrameworkComponent* Traffic = Actor->GetTrafficFramework();
	AVehicleElement* Car = StreamVehicle.Get();
	// 停着的小汽车那几步：真车和停车替身会互换(见Forever/Element/ParkedVehicleProxy.md)，每帧按车名重新找。
	AParkedVehicleProxy* Proxy = nullptr;
	if (StreamStep >= EStreamStep::CarAppear && StreamStep <= EStreamStep::CarGone && !StreamVehicleName.IsEmpty() && Traffic) {
		Car = Traffic->FindVehicleElement(StreamVehicleName);
		StreamVehicle = Car;
		Proxy = Traffic->FindParkedProxy(StreamVehicleName);
		StreamProxy = Proxy;
	}
	const USkeletalMeshComponent* ProxyMesh = Proxy ? Proxy->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	const double Elapsed = World->GetTimeSeconds() - StreamStepStart;
	const FVector Side(1.f, 0.f, 0.f);
	if (Car && Car->GetStreamFade()->GetHidden() > 0.3f && Car->GetStreamFade()->GetHidden() < 0.9f && HasFadeMaterial(Car->GetCarMesh())) bStreamSawFade = true;
	if (Proxy && Proxy->GetStreamFade()->GetHidden() > 0.3f && Proxy->GetStreamFade()->GetHidden() < 0.9f && HasFadeMaterial(ProxyMesh)) bStreamSawFade = true;

	switch (StreamStep) {
	case EStreamStep::PlaneFly:
		if (Elapsed < 2.5) return; // 过了"刚生成的车不收回"的时间再下来
		Traffic->ApplyLeaveVehicle(FString(), World->GetFirstPlayerController(), true);
		StreamFrom = Car ? Car->GetActorLocation() : FVector::ZeroVector;
		break;
	case EStreamStep::PlaneGlide: {
		if (Car && Elapsed < 5.0) return;
		// 自由落体5秒会掉120米；滑翔应该往前飞出远得多的距离。
		const FVector Moved = Car ? Car->GetActorLocation() - StreamFrom : FVector::ZeroVector;
		Check(Car && Moved.Size2D() > 10000.0 && -Moved.Z < Moved.Size2D() * 0.5, TEXT("streaming: the plane keeps gliding after the player gets out in the air"),
			Car ? FString::Printf(TEXT("%.0fm forward, %.0fm down in %.1fs"), Moved.Size2D() * 0.01, -Moved.Z * 0.01, Elapsed) : FString::Printf(TEXT("gone after %.1fs"), Elapsed));
		if (!Car) { EndStreaming(); return; }
		const FVector Velocity = Car->GetCarMesh()->GetPhysicsLinearVelocity();
		const FVector Camera = Car->GetActorLocation() + Side * 50000.f;
		Check(!Car->ShouldStreamOut(Camera), TEXT("streaming: a far plane that is high and flying is not removed"));
		Car->GetCarMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Check(Car->ShouldStreamOut(Camera), TEXT("streaming: a far plane that stands still high up is removed"));
		Check(!Car->ShouldStreamOut(Car->GetActorLocation() + Side * kStreamNear), TEXT("streaming: a near plane is not removed"));
		// 挪到离玩家最远的角上空很低的地方，还在飞。
		const auto Size = Actor->GetMap()->GetSize();
		const FVector Player = World->GetFirstPlayerController()->GetPawn()->GetActorLocation();
		Car->SetActorLocation(FVector(Player.X > Size.first * 500.f ? 5000.f : Size.first * 1000.f - 5000.f, Player.Y > Size.second * 500.f ? 5000.f : Size.second * 1000.f - 5000.f, 900.f), false, nullptr, ETeleportType::TeleportPhysics);
		Car->GetCarMesh()->SetPhysicsLinearVelocity(Velocity);
		break;
	}
	case EStreamStep::PlaneLow: {
		if (Car && Elapsed < 6.0) return;
		Check(!Car && bStreamSawFade && Elapsed > 1.5, TEXT("streaming: a low far plane fades out and is then removed"),
			FString::Printf(TEXT("%s after %.1fs, fade seen %d"), Car ? TEXT("still there") : TEXT("removed"), Elapsed, bStreamSawFade));
		// 找一辆停着的、现在没有Actor的小汽车。
		for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
			if (!V || V->GetCategory() != "car" || V->GetRoute() || V->IsDriving()) continue;
			StreamVehicleName = UTF8_TO_TCHAR(Name.c_str());
			if (Traffic->FindVehicleElement(StreamVehicleName)) continue;
			StreamVehicle = Car = Traffic->FindOrSpawnVehicle(StreamVehicleName);
			if (Car) break;
		}
		Check(Car && Car->GetStreamFade()->GetHidden() > 0.95f && HasFadeMaterial(Car->GetCarMesh()), TEXT("streaming: a new car starts fully transparent"));
		if (!Car) { EndStreaming(); return; }
		StreamFrom = Car->GetActorLocation();
		PlaceStreamPlayer(StreamFrom + Side * kStreamClose + FVector(0.f, 0.f, 150.f)); // 先站在旁边：停着的车在替身换回的距离以内保持真车
		break;
	}
	case EStreamStep::CarAppear:
		if (Elapsed < 4.0) return;
		Check(Car && bStreamSawFade && Car->GetStreamFade()->GetHidden() == 0.f && Car->GetCarMesh()->GetMaterial(0) == Car->GetCarMesh()->GetSkeletalMeshAsset()->GetMaterials()[0].MaterialInterface,
			TEXT("streaming: the car fades in and gets its own materials back"), FString::Printf(TEXT("hidden %.2f, fade seen %d"), Car ? Car->GetStreamFade()->GetHidden() : -1.f, bStreamSawFade));
		if (!Car) { EndStreaming(); return; }
		StreamFrom = Car->GetActorLocation();
		PlaceStreamPlayer(StreamFrom + Side * kStreamNear + FVector(0.f, 0.f, 500.f));
		break;
	case EStreamStep::CarProxy:
		// 停稳、没人用、玩家走远了：换成停车替身，在原地、直接可见。
		if (!Proxy && Elapsed < 8.0) return;
		Check(!Car && Proxy && Proxy->GetStreamFade()->GetHidden() == 0.f && FVector::Dist(Proxy->GetActorLocation(), StreamFrom) < 100.f,
			TEXT("streaming: a parked car 100m away turns into a stand-in in place"),
			FString::Printf(TEXT("car %d, stand-in %d, moved %.0fcm"), Car ? 1 : 0, Proxy ? 1 : 0, Proxy ? FVector::Dist(Proxy->GetActorLocation(), StreamFrom) : -1.f));
		if (!Proxy) { EndStreaming(); return; }
		PlaceStreamPlayer(StreamFrom + Side * kStreamFar + FVector(0.f, 0.f, 500.f));
		break;
	case EStreamStep::CarFadeOut:
		if (Elapsed < 1.2) return;
		Check(Proxy && bStreamSawFade, TEXT("streaming: a stand-in 170m away fades out before it is removed"), FString::Printf(TEXT("hidden %.2f"), Proxy ? Proxy->GetStreamFade()->GetHidden() : -1.f));
		if (!Proxy) { EndStreaming(); return; }
		PlaceStreamPlayer(StreamFrom + Side * kStreamNear + FVector(0.f, 0.f, 500.f));
		break;
	case EStreamStep::CarFadeBack:
		if (Elapsed < 3.0) return;
		Check(Proxy && Proxy->GetStreamFade()->GetHidden() == 0.f && !HasFadeMaterial(ProxyMesh), TEXT("streaming: coming back while it fades out brings the stand-in back"));
		PlaceStreamPlayer(StreamFrom + Side * kStreamClose + FVector(0.f, 0.f, 150.f));
		break;
	case EStreamStep::CarPromote:
		// 走到旁边：替身换回真车。
		if (!Car && Elapsed < 3.0) return;
		Check(Car && !Proxy, TEXT("streaming: walking up to a stand-in turns it back into a real car"),
			FString::Printf(TEXT("car %d, stand-in %d after %.1fs"), Car ? 1 : 0, Proxy ? 1 : 0, Elapsed));
		// 替身本来就看得见：换成真车时直接完全显示，不先消失再渐显。
		Check(Car && Car->GetStreamFade()->GetHidden() == 0.f && !HasFadeMaterial(Car->GetCarMesh()),
			TEXT("streaming: the real car that replaces a stand-in is fully visible at once"),
			FString::Printf(TEXT("hidden %.2f"), Car ? Car->GetStreamFade()->GetHidden() : -1.f));
		PlaceStreamPlayer(StreamFrom + Side * kStreamFar + FVector(0.f, 0.f, 500.f));
		break;
	case EStreamStep::CarGone: {
		if ((Car || Proxy) && Elapsed < 10.0) return; // 先停稳换成替身，再渐隐收回
		Check(!Car && !Proxy && Elapsed > 1.5, TEXT("streaming: the car is removed after the fade"), FString::Printf(TEXT("%s after %.1fs"), (Car || Proxy) ? TEXT("still there") : TEXT("removed"), Elapsed));
		// 一个在房间里的市民，走去另一栋楼。
		for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
			if (!C || !C->IsActive() || !C->GetCurrentRoom() || !C->GetCurrentRoom()->GetNavigationNode() || C == Actor->GetControlledCitizen()) continue;
			bool bOwnsCar = !C->GetAssets().empty(); // 有车的可能改成开车去
			if (bOwnsCar) continue;
			StreamCitizen = C;
			break;
		}
		for (const auto& [Name, B] : Actor->GetMap()->GetBuildings()) {
			if (!StreamCitizen || StreamDestination || !B || B == StreamCitizen->GetCurrentRoom()->GetParentBuilding()) continue;
			for (Room* R : B->GetRooms()) if (R && R->GetNavigationNode()) { StreamDestination = R; break; }
		}
		ACitizenElement* Walker = StreamCitizen ? Actor->GetPopulaceFramework()->FindOrSpawnCitizenByName(UTF8_TO_TCHAR(StreamCitizen->GetName().c_str())) : nullptr;
		Check(Walker && StreamDestination, TEXT("streaming: a citizen to walk"));
		if (!Walker || !StreamDestination) { EndStreaming(); return; }
		StreamWalker = Walker;
		StreamFrom = Walker->GetActorLocation();
		PlaceStreamPlayer(StreamFrom + Side * 1000.f);
		Actor->GetPopulaceFramework()->RequestWalk(StreamCitizen, StreamDestination);
		break;
	}
	case EStreamStep::CitizenWalk: {
		if (Elapsed < 3.5) return;
		const ACitizenElement* Walker = StreamWalker.Get();
		Check(Walker && Walker->GetWalkDestination() == StreamDestination && Walker->GetStreamFade()->GetHidden() == 0.f && !HasFadeMaterial(Walker->GetMesh()),
			TEXT("streaming: the citizen faded in and walks"));
		const ACitizenElement* Player = Cast<ACitizenElement>(World->GetFirstPlayerController()->GetPawn());
		Check(Player && Player->GetStreamFade()->GetHidden() == 0.f && !HasFadeMaterial(Player->GetMesh()), TEXT("streaming: the player's citizen is never faded"));
		if (!Walker) { EndStreaming(); return; }
		PlaceStreamPlayer(StreamFrom + Side * kStreamFar);
		break;
	}
	case EStreamStep::CitizenGone: {
		const ACitizenElement* Walker = StreamWalker.Get();
		if (Walker && Walker->GetStreamFade()->GetHidden() > 0.3f && HasFadeMaterial(Walker->GetMesh()) && !bStreamSawFade) {
			bStreamSawFade = true;
			const FString Unfaded = UnfadedMeshes(Walker);
			Check(Unfaded.IsEmpty(), TEXT("streaming: every mesh of the citizen fades"), Unfaded);
		}
		if (Walker && Elapsed < 8.0) return;
		Check(!Walker && bStreamSawFade && Elapsed > 1.5 && StreamCitizen->GetWalkDestination() == StreamDestination,
			TEXT("streaming: the walking citizen fades out and goes on in Core"), FString::Printf(TEXT("%s after %.1fs, fade seen %d"), Walker ? TEXT("still there") : TEXT("removed"), Elapsed, bStreamSawFade));
		// 找同一层共用一面墙的两个房间，站到A里靠墙的地方等房间盒建出来。
		for (const auto& [Name, B] : Actor->GetMap()->GetBuildings()) {
			const std::vector<Room*>& Rooms = B->GetRooms();
			for (size_t I = 0; I < Rooms.size() && !StreamRoomA; I++) for (size_t K = I + 1; K < Rooms.size() && !StreamRoomA; K++) {
				const Room* A = Rooms[I]; const Room* C = Rooms[K];
				if (A->GetLayer() != 0 || C->GetLayer() != 0 || A->IsOpenAir() || C->IsOpenAir()) continue;
				const float Dx = C->GetPosX() - A->GetPosX(), Gap = FMath::Abs(Dx) - (A->GetSizeX() + C->GetSizeX()) * 0.5f;
				const float Low = FMath::Max(A->GetPosY() - A->GetSizeY() * 0.5f, C->GetPosY() - C->GetSizeY() * 0.5f), High = FMath::Min(A->GetPosY() + A->GetSizeY() * 0.5f, C->GetPosY() + C->GetSizeY() * 0.5f);
				if (FMath::Abs(Gap) > 0.002f || High - Low < 0.3f) continue;
				const float Sign = Dx > 0.f ? 1.f : -1.f, WallX = A->GetPosX() + Sign * A->GetSizeX() * 0.5f, WallY = (Low + High) * 0.5f;
				const auto [X0, Y0] = B->LocalToWorld(WallX, WallY); const auto [X1, Y1] = B->LocalToWorld(WallX + Sign, WallY);
				StreamRoomA = Rooms[I]; StreamRoomB = Rooms[K];
				StreamFrom = FVector(X0 * kTestWorldScale, Y0 * kTestWorldScale, B->GetFloorWorldZ(0) * kTestWorldScale + 150.f);
				StreamRoomDirection = FVector(X1 - X0, Y1 - Y0, 0.f).GetSafeNormal();
			}
			if (StreamRoomA) break;
		}
		if (!StreamRoomA) { // 这张图没有相邻的房间：直接进尸体那几步
			if (!BeginStreamCorpse()) EndStreaming();
			return;
		}
		PlaceStreamPlayer(StreamFrom - StreamRoomDirection * 150.f);
		break;
	}
	case EStreamStep::RoomSwitch: {
		Player* Core = Actor->GetPlayer();
		if (Core->GetCurrentRoom() != StreamRoomA && Elapsed < 20.0) return;
		Check(Core->GetCurrentRoom() == StreamRoomA, TEXT("streaming: the player is in the first room"));
		// 人有宽度：过墙那一刻同时碰着两个房间，先碰到新的、后离开旧的。
		PlaceStreamPlayer(StreamFrom);
		PlaceStreamPlayer(StreamFrom + StreamRoomDirection * 150.f);
		Check(Core->GetCurrentRoom() == StreamRoomB, TEXT("streaming: walking into the next room switches the player's room"), Core->GetCurrentRoom() ? UTF8_TO_TCHAR(Core->GetCurrentRoom()->GetAddress().c_str()) : TEXT("no room"));
		// 探过去一点又退回来，还在原来的房间。
		PlaceStreamPlayer(StreamFrom);
		PlaceStreamPlayer(StreamFrom + StreamRoomDirection * 150.f);
		Check(Core->GetCurrentRoom() == StreamRoomB, TEXT("streaming: stepping back from the doorway keeps the player's room"), Core->GetCurrentRoom() ? UTF8_TO_TCHAR(Core->GetCurrentRoom()->GetAddress().c_str()) : TEXT("no room"));
		if (!BeginStreamCorpse()) EndStreaming();
		return;
	}
	case EStreamStep::CorpseKill: {
		if (Elapsed < 1.5) return; // 等他渐显完
		ACitizenElement* Element = StreamWalker.Get();
		Citizen* Victim = StreamVictim;
		UForeverPopulaceFrameworkComponent* Populace = Actor->GetPopulaceFramework();
		Check(Element && Victim && Victim->IsActive(), TEXT("streaming: the citizen to kill is still there"));
		if (!Element || !Victim || !Victim->IsActive()) { EndStreaming(); return; }
		Ledger& Money = Actor->GetSociety()->GetLedger();
		Money.Transfer(Holder::Outside(), Holder::Of(Victim), 123456, Flow::INJECTION);
		StreamFrom = Element->GetActorLocation();
		// FForeverDamage::DamageCitizen里的那几步，只少了广播citizen_decease：日程脚本可能在事件里把人复活(这里不认具体mod的脚本)。
		Victim->TakeDamage(Victim->GetMaxHealth() + 1.f);
		Populace->CancelCitizenActivities(Victim);
		Demography::SettleKilled(*Actor->GetMap(), *Actor->GetSociety(), Victim);
		Populace->HandleCitizenKilled(Victim);
		Check(Victim->IsDead() && Victim->HasCorpse() && Victim->HasPosition() && !Victim->GetHousehold() && !Victim->GetJob() && Money.Balance(Holder::Of(Victim)) == 0,
			TEXT("streaming: a killed citizen is settled at once and leaves a corpse in Core"));
		Check(Populace->FindCorpse(Victim) == Element && !Populace->FindActiveCitizen(Victim) && Element->IsCorpse() && !Element->GetCitizenController() &&
			Element->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
			TEXT("streaming: his actor becomes the corpse (no live actor, no controller, capsule out of the way)"));
		Check(Element->GetMesh()->IsSimulatingPhysics(), TEXT("streaming: the corpse is a ragdoll"));
		break;
	}
	case EStreamStep::CorpseFall: {
		if (Elapsed < 3.0) return;
		ACitizenElement* Element = Actor->GetPopulaceFramework()->FindCorpse(StreamVictim);
		// 站着时骨盆在Actor中心附近；倒下以后贴近地面，比站着的中心低了小半个身高。
		const float HalfHeight = Element ? Element->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
		Check(Element && Element->GetCorpseLocation().Z < StreamFrom.Z - HalfHeight * 0.4f, TEXT("streaming: the corpse falls to the ground"),
			Element ? FString::Printf(TEXT("pelvis %.0f cm below the standing centre"), StreamFrom.Z - Element->GetCorpseLocation().Z) : FString(TEXT("no corpse actor")));
		if (!Element) { EndStreaming(); return; }
		StreamCorpseRest = Element->GetCorpseLocation();
		PlaceStreamPlayer(StreamFrom + Side * kStreamFar + FVector(0.f, 0.f, 500.f));
		break;
	}
	case EStreamStep::CorpseGone: {
		ACitizenElement* Element = Actor->GetPopulaceFramework()->FindCorpse(StreamVictim);
		if (Element && Element->GetStreamFade()->GetHidden() > 0.3f && HasFadeMaterial(Element->GetMesh())) bStreamSawFade = true;
		if (Element && Elapsed < 10.0) return;
		float X = 0.f, Y = 0.f, Z = 0.f;
		StreamVictim->GetPosition(X, Y, Z);
		const FVector Stored(X * kTestWorldScale, Y * kTestWorldScale, Z * kTestWorldScale);
		Check(!Element && bStreamSawFade && StreamVictim->IsDead() && StreamVictim->HasCorpse(), TEXT("streaming: a far corpse fades out and its actor is removed, Core keeps the corpse"),
			FString::Printf(TEXT("%s after %.1fs, fade seen %d"), Element ? TEXT("still there") : TEXT("removed"), Elapsed, bStreamSawFade));
		Check(FVector::Dist2D(Stored, StreamCorpseRest) < 150.f && Stored.Z < StreamCorpseRest.Z + 10.f, TEXT("streaming: where the corpse came to rest is written back to Core"),
			FString::Printf(TEXT("%.0f cm away, ground %.0f cm below the pelvis"), FVector::Dist2D(Stored, StreamCorpseRest), StreamCorpseRest.Z - Stored.Z));
		StreamCorpseRest = Stored;
		PlaceStreamPlayer(Stored + FVector(600.f, 0.f, 150.f));
		break;
	}
	case EStreamStep::CorpseBack: {
		UForeverPopulaceFrameworkComponent* Populace = Actor->GetPopulaceFramework();
		Citizen* Victim = StreamVictim;
		ACitizenElement* Element = Populace->FindCorpse(Victim);
		if ((!Element || Elapsed < 3.0) && Elapsed < 10.0) return; // 等它重新生成，再留点时间塌稳
		Check(Element && Element->IsCorpse() && !Populace->FindActiveCitizen(Victim), TEXT("streaming: coming back brings the corpse back (still no live actor)"),
			FString::Printf(TEXT("%s after %.1fs"), Element ? TEXT("corpse actor") : TEXT("no corpse actor"), Elapsed));
		if (Element) {
			const FVector Pelvis = Element->GetCorpseLocation();
			Check(FVector::Dist2D(Pelvis, StreamCorpseRest) < 150.f && Pelvis.Z - StreamCorpseRest.Z < 60.f, TEXT("streaming: the corpse reappears lying where it was"),
				FString::Printf(TEXT("%.0f cm away, pelvis %.0f cm above the ground"), FVector::Dist2D(Pelvis, StreamCorpseRest), Pelvis.Z - StreamCorpseRest.Z));
		}
		// 复活(npc_revive)：尸体撤掉；之后不管把他放到哪，同一个人最多一个Actor，而且不是尸体。
		const std::string Quote(1, '"');
		auto Revive = [&](Citizen* Who) {
			const std::string Name = Quote + Who->GetName() + Quote;
			if (Who->IsDead()) {
				NPCReviveChange Change(Name, "");
				Actor->ApplyChange(&Change, ScriptContext());
			}
			if (Who->GetRoom()) {
				NPCTeleportChange Change(Name, Quote + Who->GetRoom()->GetAddress() + Quote);
				Actor->ApplyChange(&Change, ScriptContext());
			}
		};
		Revive(Victim);
		Check(Victim->IsActive() && !Victim->HasCorpse() && !Populace->FindCorpse(Victim), TEXT("streaming: npc_revive removes the corpse"));
		Check(Actor->GetSociety()->GetLedger().Balance(Holder::Of(Victim)) == 0 && !Victim->GetJob() && Victim->GetHousehold() != nullptr,
			TEXT("streaming: the revived citizen has no money or job and is back in a household"));
		int32 Actors = 0, Corpses = 0;
		for (TActorIterator<ACitizenElement> It(World); It; ++It) {
			if (It->GetCitizen() != Victim) continue;
			Actors++;
			if (It->IsCorpse()) Corpses++;
		}
		Check(Actors <= 1 && Corpses == 0, TEXT("streaming: after a revival there is at most one actor of him and it is not a corpse"),
			FString::Printf(TEXT("%d actors, %d corpses"), Actors, Corpses));

		// 完整入口FForeverDamage::DamageCitizen打另一个人。日程脚本可能在citizen_decease里当场把人复活，也可能过一会儿才复活，
		// 两种都要成立：只要还死着，就一定是结算过的尸体。
		Citizen* Second = nullptr;
		for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
			if (!C || !C->IsActive() || !C->IsInSimulation() || C == Actor->GetControlledCitizen() || C == Victim || C == StreamCitizen) continue;
			if (!C->GetCurrentRoom() || !C->GetHousehold() || C->IsWalking()) continue;
			Second = C;
			break;
		}
		ACitizenElement* SecondElement = Second ? Populace->FindOrSpawnCitizenByName(UTF8_TO_TCHAR(Second->GetName().c_str())) : nullptr;
		if (SecondElement) {
			FForeverDamage::DamageCitizen(World, SecondElement, Second->GetMaxHealth() + 1.f, std::string(), "test", "body");
			Check(!Second->IsDead() || (Second->HasCorpse() && Populace->FindCorpse(Second) == SecondElement && !Populace->FindActiveCitizen(Second) && !Second->GetHousehold()),
				TEXT("streaming: lethal weapon damage settles the citizen and turns his actor into a corpse"));
			Revive(Second); // 别把死人留给后面的套件
			Check(Second->IsActive() && !Populace->FindCorpse(Second), TEXT("streaming: the second citizen is alive again without a corpse"));
		}
		EndStreaming();
		return;
	}
	default:
		EndStreaming();
		return;
	}
	NextStreamStep();
}

void UForeverTestSubsystem::EndStreaming()
{
	if (bStreamFlowChanged) SetTimeFlow(PerfSavedFlow);
	// 玩家回到自己的房间，别的套件从那里开始。
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (ACitizenElement* Player = World ? Cast<ACitizenElement>(World->GetFirstPlayerController()->GetPawn()) : nullptr) {
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		if (Player->GetCitizen() && Player->GetCitizen()->GetCurrentRoom()) Player->TeleportToRoom(Player->GetCitizen()->GetCurrentRoom());
	}
	WriteReport(TEXT("streaming"));
	BeginTimedSuites();
}

// ---------------------------------------------------------------- assets
// mod资产路径规则(2026-12-20，Dependence/common/mod.md"资产路径规则")：加载入口、三种类型的摆放和按距离生成、骨骼网格/Actor物品的物理、门Actor。
// 用主程序自带的资产当样本，不认具体mod。
namespace {
	const TCHAR* const kAssetStatic = TEXT("/Engine/BasicShapes/Cube");
	const TCHAR* const kAssetSkeletal = TEXT("/Game/Asset/Basic/Animal/Cow/SKM_Cow");
	const TCHAR* const kAssetAnim = TEXT("/Game/Asset/Basic/Animal/Cow/A_Cow_Graze");
	const TCHAR* const kAssetActor = TEXT("/Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp");
	constexpr float kAssetItemScale = 0.1f; // 牛、路灯缩小了当物品

	// 只在这个套件里存在的物品mod：模型由id决定。
	class TestItemMod : public AssetMod {
	public:
		explicit TestItemMod(bool bActor) : actor(bActor), name((bActor ? "test_item_actor" : "test_item_skeletal") + std::to_string(++serial)) {}
		const char* GetType() const override { return actor ? "test_item_actor" : "test_item_skeletal"; }
		const char* GetName() override { return name.c_str(); }
		bool UnitTest(TestPrintFn) override { return true; }
		void SetProperty() override {
			assetPath = TCHAR_TO_UTF8(actor ? kAssetActor : kAssetSkeletal);
			if (!actor) animPath = TCHAR_TO_UTF8(kAssetAnim);
			meshScale = kAssetItemScale;
		}
	private:
		bool actor;
		std::string name;
		static int serial;
	};
	int TestItemMod::serial = 0;

	AssetFactory& TestItemFactory() {
		static AssetFactory Factory;
		static bool bReady = false;
		if (!bReady) {
			bReady = true;
			const auto Destroy = [](AssetMod* Mod) { delete static_cast<TestItemMod*>(Mod); };
			Factory.SetModArgs({ { "test_item_skeletal", "" }, { "test_item_actor", "" } });
			Factory.RegisterAsset("test_item_skeletal", [](const std::string&) -> AssetMod* { return new TestItemMod(false); }, Destroy);
			Factory.RegisterAsset("test_item_actor", [](const std::string&) -> AssetMod* { return new TestItemMod(true); }, Destroy);
		}
		return Factory;
	}

	int32 CountDoorsAt(UWorld* World, const FVector& Location) {
		int32 Count = 0;
		for (TActorIterator<ADoorElement> It(World); It; ++It) if (FVector::Dist(It->GetActorLocation(), Location) < 1.f) Count++;
		return Count;
	}
}

void UForeverTestSubsystem::BeginAssets()
{
	bAssetsDone = true;
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	UForeverPropFrameworkComponent* Props = Actor ? Actor->GetPropFramework() : nullptr;
	UModAssetSubsystem* Loader = World ? World->GetSubsystem<UModAssetSubsystem>() : nullptr;
	Check(Controller && Controller->GetPawn() && Props && Loader, TEXT("assets: loader and prop streaming are available"));
	if (!Controller || !Controller->GetPawn() || !Props || !Loader) { EndAssets(); return; }

	// ---- 加载入口：按实际类型认，后缀可省，错误只报一次
	const TCHAR* Who = TEXT("测试");
	const FModAsset Static = UModAssetSubsystem::Load(World, kAssetStatic, FString(), Who);
	const FModAsset Skeletal = UModAssetSubsystem::Load(World, kAssetSkeletal, kAssetAnim, Who);
	const FModAsset Scene = UModAssetSubsystem::Load(World, kAssetActor, FString(), Who);
	Check(Static.kind == EModAssetKind::StaticMesh && Static.staticMesh, TEXT("assets: a static mesh path loads without the object name"));
	Check(Skeletal.kind == EModAssetKind::SkeletalMesh && Skeletal.skeletalMesh && Skeletal.animation && !Skeletal.animClass, TEXT("assets: a skeletal mesh path loads with its animation"));
	Check(Scene.kind == EModAssetKind::Actor && Scene.actorClass, TEXT("assets: a blueprint path loads its class without _C"));
	const FString ActorPath = kAssetActor, ActorName = FPackageName::GetShortName(ActorPath);
	Check(UModAssetSubsystem::Load(World, ActorPath + TEXT(".") + ActorName, FString(), Who).actorClass == Scene.actorClass
		&& UModAssetSubsystem::Load(World, ActorPath + TEXT(".") + ActorName + TEXT("_C"), FString(), Who).actorClass == Scene.actorClass,
		TEXT("assets: every way to write a blueprint path gives the same class"));
	Check(!UModAssetSubsystem::Load(World, FString(), FString(), Who).IsValid(), TEXT("assets: an empty path is nothing"));
	auto WarnsOnce = [&](const TCHAR* Name, TFunctionRef<bool()> LoadsNothing) {
		const int32 Before = Loader->GetWarningCount();
		const bool bNothing = LoadsNothing() && LoadsNothing();
		Check(bNothing && Loader->GetWarningCount() == Before + 1, FString::Printf(TEXT("assets: %s is refused with one warning"), Name),
			FString::Printf(TEXT("%d warnings"), Loader->GetWarningCount() - Before));
	};
	WarnsOnce(TEXT("a missing path"), [&] { return !UModAssetSubsystem::Load(World, FString(TEXT("/Game/NoSuchFolder/NoSuchAsset")), FString(), Who).IsValid(); });
	WarnsOnce(TEXT("an asset of an unsupported type"), [&] { return !UModAssetSubsystem::Load(World, FString(kAssetAnim), FString(), Who).IsValid(); });
	WarnsOnce(TEXT("a blueprint where only a static mesh fits"), [&] { return UModAssetSubsystem::LoadStaticMesh(World, ActorPath, Who) == nullptr; });
	WarnsOnce(TEXT("a door blueprint with the wrong parent class"), [&] { return UModAssetSubsystem::LoadClassOf(World, ActorPath, ADoorElement::StaticClass(), Who) == nullptr; });
	WarnsOnce(TEXT("an animation on a static mesh"), [&] { return UModAssetSubsystem::Load(World, FString(kAssetStatic), FString(kAssetAnim), Who).animation == nullptr; });
	const FVector LampSize = UModAssetSubsystem::GetLocalBounds(World, Scene).GetSize();
	Check(LampSize.Z > 300.f && LampSize.Z < 1500.f, TEXT("assets: the bounds of a blueprint cover its meshes"), LampSize.ToString());

		PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
	bAssetsFlowChanged = true;
	SetTimeFlow(0.001); // 没人走动，门不会被别人推开

	// ---- 摆放：三种各登记一件，物品各放一件在玩家身边的半空
	const FVector At = Controller->GetPawn()->GetActorLocation();
	AssetPropIds.Reset();
	for (const FModAsset& Asset : { Static, Skeletal, Scene }) AssetPropIds.Add(Props->AddProp(Asset, FTransform(At + FVector(0.f, 0.f, 3000.f + 1000.f * AssetPropIds.Num()))));
	// 自己定了显示距离的Actor(ASceneElement)：距离是类默认值，没填销毁距离时取加载距离的1.15倍。
	AssetScenePropIds.Reset();
	for (UClass* Class : { AForeverTestFarActor::StaticClass(), AForeverTestAlwaysActor::StaticClass(), AForeverTestCloseActor::StaticClass() }) {
		FModAsset Asset;
		Asset.kind = EModAssetKind::Actor;
		Asset.actorClass = Class;
		AssetScenePropIds.Add(Props->AddProp(Asset, FTransform(At + FVector(0.f, 0.f, 6000.f + 1000.f * AssetScenePropIds.Num()))));
	}
	const FSceneElementRange FarRange = ASceneElement::GetRange(AForeverTestFarActor::StaticClass()), CloseRange = ASceneElement::GetRange(AForeverTestCloseActor::StaticClass());
	Check(FarRange.bCustom && !FarRange.bAlways && FMath::IsNearlyEqual(FarRange.unload, FarRange.load * 1.15f, 1.f) && CloseRange.unload == 50.f
		&& ASceneElement::GetRange(AForeverTestAlwaysActor::StaticClass()).bAlways && !ASceneElement::GetRange(Scene.actorClass).bCustom && !ASceneElement::GetRange(ADoorElement::StaticClass()).bCustom,
		TEXT("assets: an actor class carries its own load and unload distance"));
	AssetItems.Reset();
	for (const char* Id : { "test_item_skeletal", "test_item_actor" }) {
		Asset* Item = new Asset(&TestItemFactory(), Id);
		const FVector Location = At + FVector(0.f, 0.f, 60.f + 90.f * AssetItems.Num());
		AssetItems.Add(Item);
		AAssetElement* Element = Actor->GetPlayer()->AddWorldAsset(Item, AssetGround()) ? Actor->GetAssetFramework()->SpawnWorldAsset(Item, Location) : nullptr;
		if (Element) Element->Launch(FVector(80.f, 0.f, 0.f), nullptr);
	}
	// 脚本放一个网格。
	ScriptContext Context;
	Context.self = Actor->GetStory()->GetMainScript();
	Context.system = Actor->GetStory()->GetSystemScript();
	Context.global = Actor->GetStory()->GetGlobalScript();
	const SpawnActorChange Spawn(Q(TCHAR_TO_UTF8(kAssetSkeletal)), Q("(" + std::to_string(At.X) + ", " + std::to_string(At.Y) + ", " + std::to_string(At.Z + 2500.f) + ")"), "", "", "", "1.5", Q(TCHAR_TO_UTF8(kAssetAnim)));
	Actor->GetStoryFramework()->ApplySpawnActor(&Spawn, Context);
	AssetsStep = 0;
	AssetsStepStart = World->GetTimeSeconds();
	Phase = EPhase::AssetsRun;
}

void UForeverTestSubsystem::TickAssets()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!World) { EndAssets(); return; }
	UForeverPropFrameworkComponent* Props = Actor->GetPropFramework();
	const double Elapsed = World->GetTimeSeconds() - AssetsStepStart;
	auto Next = [&] { AssetsStep++; AssetsStepStart = World->GetTimeSeconds(); };
	auto CountSpawnedCows = [&] {
		int32 Count = 0;
		for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It) if (It->GetSkeletalMeshComponent()->GetSkeletalMeshAsset() && It->GetSkeletalMeshComponent()->IsPlaying()) Count++;
		return Count;
	};
	ADoorElement* Element = AssetsDoor ? ADoorElement::FindForDoor(AssetsDoor) : nullptr;
	const FVector DoorAt = AssetsDoor ? ADoorElement::MakeTransform(*AssetsDoor).GetLocation() : FVector::ZeroVector;
	const FVector DoorOut = AssetsDoor ? FVector(FMath::Cos(AssetsDoor->GetYaw()), FMath::Sin(AssetsDoor->GetYaw()), 0.f) : FVector::ForwardVector;
	const FVector Up(0.f, 0.f, 100.f);

	switch (AssetsStep) {
	case 0: {
		if (Elapsed < 1.0) return;
		const FModProp Mesh = Props->GetProp(AssetPropIds[0]), Cow = Props->GetProp(AssetPropIds[1]), Lamp = Props->GetProp(AssetPropIds[2]);
		const USkeletalMeshComponent* CowMesh = Cast<USkeletalMeshComponent>(Cow.component.Get());
		Check(Cast<UStaticMeshComponent>(Mesh.component.Get()) && CowMesh && CowMesh->IsPlaying() && Lamp.actor.IsValid(), TEXT("assets: a static mesh, an animated skeletal mesh and an actor are placed near the camera"));
		Check(CountSpawnedCows() == 1, TEXT("assets: spawn_actor turns a skeletal mesh into an animated actor"), FString::Printf(TEXT("%d"), CountSpawnedCows()));
		Check(Props->GetProp(AssetScenePropIds[0]).actor.IsValid() && Props->GetProp(AssetScenePropIds[1]).actor.IsValid() && !Props->GetProp(AssetScenePropIds[2]).actor.IsValid(),
			TEXT("assets: an actor with its own distance is placed by that distance, not the default one"));
		AssetsSavedSpawn = Props->spawnDistance;
		AssetsSavedDespawn = Props->despawnDistance;
		Props->spawnDistance = Props->despawnDistance = 1.f; // 相当于相机走远
		AssetsLamp = Lamp.actor;
		Next();
		return;
	}
	case 1:
		if (Elapsed < 1.5) return;
		Check(Props->GetSpawnedCount() == 2 && !AssetsLamp.IsValid(), TEXT("assets: placed things are removed when the camera is far"), FString::Printf(TEXT("%d left"), Props->GetSpawnedCount()));
		Check(Props->GetProp(AssetScenePropIds[0]).actor.IsValid() && Props->GetProp(AssetScenePropIds[1]).actor.IsValid(), TEXT("assets: an actor with a larger or permanent distance stays when the default things are removed"));
		Check(CountSpawnedCows() == 0, TEXT("assets: a spawn_actor mesh obeys its lifetime"));
		Props->spawnDistance = AssetsSavedSpawn;
		Props->despawnDistance = AssetsSavedDespawn;
		Next();
		return;
	case 2: {
		if (Elapsed < 1.0) return;
		Check(Props->GetSpawnedCount() == 5, TEXT("assets: placed things come back when the camera returns"), FString::Printf(TEXT("%d"), Props->GetSpawnedCount()));
		for (int32 Id : AssetPropIds) Props->RemoveProp(Id);
		for (int32 Id : AssetScenePropIds) Props->RemoveProp(Id);
		Check(Props->GetSpawnedCount() == 0, TEXT("assets: unregistered things are gone at once"));
		// 物品此时已经落地3秒多：方块停住、没穿过地板，模型跟着方块。
		const float Feet = World->GetFirstPlayerController()->GetPawn()->GetActorLocation().Z - 100.f;
		for (Asset* Item : AssetItems) {
			const FString Type = UTF8_TO_TCHAR(Item->GetType().c_str());
			AAssetElement* Body = Actor->GetAssetFramework()->FindElementByName(UTF8_TO_TCHAR(Item->GetName().c_str()));
			UStaticMeshComponent* Box = Body ? Cast<UStaticMeshComponent>(Body->GetRootComponent()) : nullptr;
			Check(Box && Box->IsSimulatingPhysics() && !Box->IsVisible() && Box->GetPhysicsLinearVelocity().Size() < 30.f && Body->GetActorLocation().Z > Feet - 60.f,
				FString::Printf(TEXT("assets: %s falls and rests on the floor"), *Type), Body ? FString::Printf(TEXT("z %.0f above feet, speed %.0f"), Body->GetActorLocation().Z - Feet, Box ? Box->GetPhysicsLinearVelocity().Size() : -1.f) : TEXT("no element"));
			if (!Body || !Box) continue;
			// 看得见的模型：包围盒要和方块重合。
			FBox Visible(ForceInit);
			auto Gather = [&](const AActor* Owner) {
				Owner->ForEachComponent<UMeshComponent>(false, [&](const UMeshComponent* Part) { if (Part != Box && Part->IsVisible()) Visible += Part->Bounds.GetBox(); });
			};
			Gather(Body);
			TArray<AActor*> Attached;
			Body->GetAttachedActors(Attached);
			for (const AActor* Child : Attached) Gather(Child);
			const FVector Offset = Visible.IsValid ? Visible.GetCenter() - Body->GetActorLocation() : FVector(1000.f);
			Check(Offset.Size() < 60.f, FString::Printf(TEXT("assets: the model of %s follows its body"), *Type), Offset.ToString());
			TWeakObjectPtr<AActor> Child = Attached.IsEmpty() ? nullptr : Attached[0];
			Actor->GetAssetFramework()->DestroyWorldAsset(Item);
			Check(!Actor->GetAssetFramework()->FindElementByName(UTF8_TO_TCHAR(Item->GetName().c_str())) && !Child.IsValid(), FString::Printf(TEXT("assets: %s leaves nothing behind"), *Type));
		}
		for (Asset* Item : AssetItems) delete Actor->GetPlayer()->RemoveWorldAsset(Item->GetName());
		AssetItems.Reset();

		// ---- 门：挑一扇玩家能过、没脚本的平地门，玩家站到门外7米
		for (Door* D : Actor->GetMap()->GetAllDoors()) {
			if (!D || D->GetScript() || D->GetKind() == DOOR_KIND_ZONE || D->GetAccess() == DOOR_ACCESS_LOCKED || !D->CanPass(nullptr, true)) continue;
			if (!AssetsDoor || D->GetId() < AssetsDoor->GetId()) AssetsDoor = D;
		}
		Check(AssetsDoor != nullptr, TEXT("assets: a door to test"));
		if (!AssetsDoor) { EndAssets(); return; }
		PlaceStreamPlayer(ADoorElement::MakeTransform(*AssetsDoor).GetLocation() + FVector(FMath::Cos(AssetsDoor->GetYaw()), FMath::Sin(AssetsDoor->GetYaw()), 0.f) * 700.f + Up);
		Next();
		return;
	}
	case 3: {
		if (!Element && Elapsed < 10.0) return;
		if (Elapsed < 1.5) return;
		Check(Element && CountDoorsAt(World, DoorAt) == 1 && Element->GetOpenProgress() == 0.f, TEXT("assets: a door near the player is spawned once, closed"));
		FHitResult Hit;
		const bool bBlocked = World->LineTraceSingleByChannel(Hit, DoorAt + DoorOut * 60.f + Up, DoorAt - DoorOut * 60.f + Up, ECC_Pawn);
		Check(bBlocked && Hit.GetActor() == Element, TEXT("assets: a closed door blocks the way"), Hit.GetActor() ? Hit.GetActor()->GetName() : TEXT("nothing hit"));
		PlaceStreamPlayer(DoorAt + DoorOut * 90.f + Up);
		Next();
		return;
	}
	case 4: {
		if (Elapsed < 2.5) return;
		Check(Element && Element->GetOpenProgress() == 1.f, TEXT("assets: the door opens for the player"), FString::Printf(TEXT("%.2f"), Element ? Element->GetOpenProgress() : -1.f));
		PlaceStreamPlayer(DoorAt + DoorOut * 700.f + Up);
		Next();
		return;
	}
	case 5:
		if (Elapsed < 4.0) return;
		Check(Element && Element->GetOpenProgress() == 0.f && !Element->IsActorTickEnabled(), TEXT("assets: the door closes behind the player and goes to sleep"));
		AssetsDoorAccess = static_cast<int32>(AssetsDoor->GetAccess());
		AssetsDoor->SetAccess(DOOR_ACCESS_LOCKED);
		PlaceStreamPlayer(DoorAt + DoorOut * 90.f + Up);
		Next();
		return;
	case 6:
		if (Elapsed < 2.0) return;
		Check(Element && Element->GetOpenProgress() == 0.f, TEXT("assets: a locked door stays shut"));
		AssetsDoor->SetAccess(static_cast<DOOR_ACCESS_TYPE>(AssetsDoorAccess));
		PlaceStreamPlayer(DoorAt + DoorOut * 30000.f + FVector(0.f, 0.f, 3000.f));
		Next();
		return;
	case 7:
		if (Element && Elapsed < 15.0) return;
		Check(!Element && CountDoorsAt(World, DoorAt) == 0, TEXT("assets: a far door is removed"));
		PlaceStreamPlayer(DoorAt + DoorOut * 700.f + Up);
		Next();
		return;
	case 8:
		if (!Element && Elapsed < 15.0) return;
		Check(Element && CountDoorsAt(World, DoorAt) == 1, TEXT("assets: the door comes back once"), FString::Printf(TEXT("%d"), CountDoorsAt(World, DoorAt)));
		EndAssets();
		return;
	default:
		EndAssets();
		return;
	}
}

void UForeverTestSubsystem::EndAssets()
{
	if (bAssetsFlowChanged) SetTimeFlow(PerfSavedFlow);
	AssetsDoor = nullptr;
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (ACitizenElement* Player = World ? Cast<ACitizenElement>(World->GetFirstPlayerController()->GetPawn()) : nullptr) {
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		if (Player->GetCitizen() && Player->GetCitizen()->GetCurrentRoom()) Player->TeleportToRoom(Player->GetCitizen()->GetCurrentRoom());
	}
	WriteReport(TEXT("assets"));
	BeginTimedSuites();
}

// detour：市民绕开停着的车(2026-12-15)。车被行人挡住会一直停着让行、不会倒车，人沿直线走就会和它一直顶着。
// 挑一条够长的直的地面车道，市民从终点那头走向起点那头，依次跑四种情形：
//   HeadOn  车从起点沿同一条线开过来：两边都要在限时内到头。
//   Walled  车停在中间，中间那个路点正好在车底下；市民往哪侧绕，就在那侧立一堵墙：要跳过路点、退回来换另一侧绕过去。
//   Covered 车停在中间，终点在车底下：市民停在车身侧面等(不站在车头车尾)，把车拿走后走到终点。
//   Parking 同Covered，但目的房间是一间有车位的房间(只用来决定到达判定，路点仍在这条路上)：车不拿走，市民在终点4米内就要算到达。
// 车用任意一辆此刻没有Actor的"car"类载具(不认具体车型)：必须绑上Core车，推人(PushNearbyCharacters)才生效；跑完删掉Actor、还原它的位置。
namespace {
	constexpr double kDetourSettleSeconds = 5.0;   // 传送玩家后等地形/道路碰撞生成
	constexpr double kDetourTimeoutSeconds = 50.0; // 30米按最慢的走路速度约20秒，绕行再加几秒
	constexpr double kDetourCoveredSeconds = 15.0; // Covered：市民走到车边并等着，这时检查位置再把车拿走
	constexpr float kDetourLength = 3000.f;        // 直道长度(UE单位)
	const TCHAR* const kDetourCaseNames[] = { TEXT("head-on"), TEXT("walled"), TEXT("covered"), TEXT("parking") };
}

void UForeverTestSubsystem::BeginDetour()
{
	bDetourDone = true;
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	JunctionTraffic* Junctions = Actor && Actor->GetTrafficFramework() ? Actor->GetTrafficFramework()->GetJunctionTraffic() : nullptr;
	bool bFound = false;
	if (Controller && Controller->GetPawn() && Junctions && Actor->GetMap()) {
		// 取最长的一条，同长取起点id小的，保证每次选同一条。
		float BestLength = kDetourLength / kTestWorldScale + 1.5f;
		int BestId = 0;
		for (const auto& [From, Outs] : Actor->GetMap()->GetVehicleNavGraph()) {
			for (const auto& [To, Conn] : Outs) {
				if (!Conn || !Conn->GetControls().empty() || Junctions->IsManaged(Conn)) continue;
				const Node A = Conn->GetPoint(0.f), B = Conn->GetPoint(1.f);
				if (A.GetZ() < 0.f || FMath::Abs(A.GetZ() - B.GetZ()) > 0.001f) continue;
				const float Length = FVector2D(B.GetX() - A.GetX(), B.GetY() - A.GetY()).Size();
				if (Length < BestLength || (bFound && Length == BestLength && From >= BestId)) continue;
				BestLength = Length;
				BestId = From;
				bFound = true;
				DetourForward = FVector(B.GetX() - A.GetX(), B.GetY() - A.GetY(), 0.f).GetSafeNormal();
				DetourStart = FVector(A.GetX(), A.GetY(), A.GetZ()) * kTestWorldScale + DetourForward * ((Length * kTestWorldScale - kDetourLength) * 0.5f);
			}
		}
	}
	Check(bFound, TEXT("detour: a straight ground lane is available"));
	if (!bFound) { EndDetour(); return; }
		PerfSavedFlow = Actor->GetPlayer()->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
	bDetourFlowChanged = true;
	SetTimeFlow(0.001); // 时钟几乎停住：没人出门、没车上路
	// 玩家站在车道终点后面一点，附近的地形和道路才有碰撞。
	Controller->GetPawn()->SetActorLocation(DetourStart + DetourForward * (kDetourLength + 600.f) + FVector(0.f, 0.f, 120.f), false, nullptr, ETeleportType::TeleportPhysics);
	DetourPhaseStart = World->GetTimeSeconds();
	Phase = EPhase::DetourSettle;
}

// 生成当前情形的车、市民(和墙)并让它们动起来。
bool UForeverTestSubsystem::SpawnDetourCase()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor->GetWorld();
	const FString CaseName = kDetourCaseNames[static_cast<int32>(DetourCase)];
	const FVector Middle = DetourStart + DetourForward * (kDetourLength * 0.5f);
	const bool bHeadOn = DetourCase == EDetourCase::HeadOn;

	UClass* CarClass = nullptr;
	Vehicle* CoreCar = nullptr;
	for (const auto& [Name, V] : Actor->GetTraffic()->GetVehicles()) {
		if (!V || V->GetCategory() != "car" || V->GetBlueprintPath().empty()) continue;
		if (Actor->GetTrafficFramework()->FindVehicleElement(UTF8_TO_TCHAR(V->GetName().c_str()))) continue;
		CarClass = LoadClass<AVehicleElement>(nullptr, UTF8_TO_TCHAR(V->GetBlueprintPath().c_str()));
		if (CarClass) { CoreCar = V; break; }
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AVehicleElement* Car = CarClass ? World->SpawnActor<AVehicleElement>(CarClass, (bHeadOn ? DetourStart : Middle) + FVector(0.f, 0.f, 30.f), DetourForward.Rotation(), Params) : nullptr;
	AVehicleCommandController* Driver = Car && bHeadOn ? World->SpawnActor<AVehicleCommandController>(AVehicleCommandController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params) : nullptr;

	const ACitizenElement* PlayerElement = Cast<ACitizenElement>(World->GetFirstPlayerController()->GetPawn());
	ACitizenElement* Walker = DetourCitizen.Get();
	for (Citizen* C : Actor->GetPopulace()->GetCitizens()) {
		if (Walker) break;
		if (!C || !C->IsActive() || !C->GetCurrentRoom() || (PlayerElement && PlayerElement->GetCitizen() == C)) continue;
		Walker = Actor->GetPopulaceFramework()->FindOrSpawnCitizenByName(UTF8_TO_TCHAR(C->GetName().c_str()));
	}
	DetourCar = Car;
	DetourDriver = Driver;
	DetourCitizen = Walker;
	const bool bSpawned = Car && Walker && (Driver || !bHeadOn);
	Check(bSpawned, FString::Printf(TEXT("detour %s: car and citizen spawned"), *CaseName), CarClass ? CarClass->GetName() : FString());
	if (!bSpawned) return false;

	CoreCar->GetTransform(DetourCarPose[0], DetourCarPose[1], DetourCarPose[2], DetourCarPose[3]);
	Car->Init(CoreCar, nullptr);
	if (Driver) {
		Driver->Setup(Actor->GetMap(), Actor->GetTrafficFramework());
		Driver->Possess(Car);
		Driver->PushCommand(FVehicleCommand::MakeFollowPath(-1, { DetourStart, DetourStart + DetourForward * kDetourLength }, false));
	}
	Walker->SetDespawnExempt(true);
	Walker->SetActorLocation(DetourStart + DetourForward * (kDetourLength - 300.f)
		+ FVector(0.f, 0.f, Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	TArray<FVector> Route;
	if (!bHeadOn) Route.Add(Middle);
	const bool bEndsUnderCar = DetourCase == EDetourCase::Covered || DetourCase == EDetourCase::Parking;
	if (!bEndsUnderCar) Route.Add(DetourStart - DetourForward * 300.f);
	Room* Destination = nullptr;
	if (DetourCase == EDetourCase::Parking) {
		for (const auto& [Name, B] : Actor->GetMap()->GetBuildings()) {
			if (Destination || !B) continue;
			for (Room* R : B->GetRooms()) if (R && !R->GetParkingSlots().empty()) { Destination = R; break; }
		}
		Check(Destination != nullptr, TEXT("detour parking: the map has a room with parking slots"));
		if (!Destination) return false;
		DetourHomeRoom = Walker->GetCitizen()->GetCurrentRoom();
	}
	Walker->WalkTo(Route, Destination);

	DetourCitizenSeconds = DetourCarSeconds = -1.0;
	DetourClosest = kDetourLength;
	DetourPhaseStart = World->GetTimeSeconds();
	return true;
}

void UForeverTestSubsystem::TickDetour()
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!World) { EndDetour(); return; }
	const double Elapsed = World->GetTimeSeconds() - DetourPhaseStart;

	if (Phase == EPhase::DetourSettle) {
		if (Elapsed < kDetourSettleSeconds) return;
		if (SpawnDetourCase()) Phase = EPhase::DetourRun;
		else EndDetour();
		return;
	}

	AVehicleElement* Car = DetourCar.Get();
	AVehicleCommandController* Driver = DetourDriver.Get();
	ACitizenElement* Walker = DetourCitizen.Get();
	const FString CaseName = kDetourCaseNames[static_cast<int32>(DetourCase)];
	const FVector Right(-DetourForward.Y, DetourForward.X, 0.f);
	auto Along = [this](const AActor* Target) { return Target ? FVector::DotProduct(Target->GetActorLocation() - DetourStart, DetourForward) : 0.0; };
	if (Car && Walker) DetourClosest = FMath::Min(DetourClosest, FVector::Dist2D(Car->GetActorLocation(), Walker->GetActorLocation()));
	if (DetourCitizenSeconds < 0.0 && Walker && Walker->GetCitizenController() && !Walker->GetCitizenController()->HasCommands()) DetourCitizenSeconds = Elapsed;
	if (DetourCarSeconds < 0.0 && Driver && !Driver->HasCommands()) DetourCarSeconds = Elapsed;

	if (DetourCase == EDetourCase::Walled && Car && Walker && !DetourWall.IsValid()) {
		const double Lateral = FVector::DotProduct(Walker->GetActorLocation() - DetourStart, Right);
		if (FMath::Abs(Lateral) > 80.0) { // 已经选定了一侧(走路的左右摆动到不了这么远)
			// 引擎自带的1米立方体拉长，从车身侧面往外伸7米。
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AStaticMeshActor* Wall = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
				DetourStart + DetourForward * (kDetourLength * 0.5f) + Right * (Lateral > 0.0 ? 450.f : -450.f) + FVector(0.f, 0.f, 150.f), DetourForward.Rotation(), Params);
			Wall->SetMobility(EComponentMobility::Movable);
			Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Wall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			Wall->SetActorScale3D(FVector(0.3f, 7.f, 3.f));
			DetourWall = Wall;
			DetourWallSide = Lateral > 0.0 ? 1.f : -1.f;
		}
	}
	if (DetourCase == EDetourCase::Walled && Walker && Car && FMath::Abs(Along(Walker) - Along(Car)) < 50.0) {
		bDetourOtherSide = FVector::DotProduct(Walker->GetActorLocation() - DetourStart, Right) * DetourWallSide < 0.0;
	}

	if (DetourCase == EDetourCase::Covered && Car && Walker && Elapsed >= kDetourCoveredSeconds) {
		// 还在等(指令没结束)，并且站在车身侧面：沿车长方向在车身范围内，横向在车外。
		const double Side = FMath::Abs(FVector::DotProduct(Walker->GetActorLocation() - Car->GetActorLocation(), Right));
		const double Lengthwise = FMath::Abs(Along(Walker) - Along(Car));
		Check(DetourCitizenSeconds < 0.0 && Side > 100.0 && Side < 350.0 && Lengthwise < 300.0, TEXT("detour covered: the citizen waits beside the car on its goal"),
			FString::Printf(TEXT("%.0f beside, %.0f lengthwise, finished %.1fs"), Side, Lengthwise, DetourCitizenSeconds));
		ClearDetourCase(); // 只拿走车，市民继续
		return;
	}
	const bool bDone = DetourCitizenSeconds >= 0.0 && (DetourCase != EDetourCase::HeadOn || DetourCarSeconds >= 0.0);
	if (!bDone && Elapsed < kDetourTimeoutSeconds && Walker) return;

	Metric(FString::Printf(TEXT("detour.%s.citizen_seconds"), *CaseName), DetourCitizenSeconds, TEXT("s"));
	// 最近距离：确认两者真的碰了头，不是各走各的。
	Check(DetourClosest < 600.0, FString::Printf(TEXT("detour %s: the citizen came up to the car"), *CaseName), FString::Printf(TEXT("closest %.0fcm"), DetourClosest));
	const bool bParking = DetourCase == EDetourCase::Parking;
	const double Goal = DetourCase == EDetourCase::Covered || bParking ? kDetourLength * 0.5 : -300.0;
	Check(DetourCitizenSeconds >= 0.0 && FMath::Abs(Along(Walker) - Goal) < (bParking ? 400.0 : 150.0), FString::Printf(TEXT("detour %s: the citizen reached its goal"), *CaseName),
		FString::Printf(TEXT("%.1fs, at %.0f, goal %.0f"), DetourCitizenSeconds, Along(Walker), Goal));
	if (DetourCase == EDetourCase::Walled) {
		Check(DetourWall.IsValid() && bDetourOtherSide, TEXT("detour walled: the citizen turned back from the wall and passed on the other side"));
	}
	if (DetourCase == EDetourCase::HeadOn) {
		Metric(TEXT("detour.head-on.car_seconds"), DetourCarSeconds, TEXT("s"));
		Check(DetourCarSeconds >= 0.0 && Along(Car) > kDetourLength * 0.7, TEXT("detour head-on: the car drove on to the other end"),
			FString::Printf(TEXT("%.1fs, at %.0f of %.0f"), DetourCarSeconds, Along(Car), kDetourLength));
	}
	ClearDetourCase();
	DetourCase = static_cast<EDetourCase>(static_cast<uint8>(DetourCase) + 1);
	if (DetourCase == EDetourCase::Count || !SpawnDetourCase()) EndDetour();
}

// 拿走这个情形的车和墙(市民留着给下一个情形用)。
void UForeverTestSubsystem::ClearDetourCase()
{
	if (DetourDriver.IsValid()) DetourDriver->Destroy();
	if (DetourWall.IsValid()) DetourWall->Destroy();
	if (DetourCar.IsValid()) {
		Vehicle* CoreCar = DetourCar->GetVehicle();
		DetourCar->Destroy();
		if (CoreCar) CoreCar->SetTransform(DetourCarPose[0], DetourCarPose[1], DetourCarPose[2], DetourCarPose[3]);
	}
	DetourDriver = nullptr;
	DetourWall = nullptr;
	DetourCar = nullptr;
}

void UForeverTestSubsystem::EndDetour()
{
	ClearDetourCase();
	if (ACitizenElement* Walker = DetourCitizen.Get()) {
		if (Walker->GetCitizenController()) Walker->GetCitizenController()->ClearCommands();
		if (DetourHomeRoom && Walker->GetCitizen()) Walker->GetCitizen()->SetCurrentRoom(DetourHomeRoom);
		if (Walker->GetCitizen() && Walker->GetCitizen()->GetCurrentRoom()) Walker->TeleportToRoom(Walker->GetCitizen()->GetCurrentRoom());
		Walker->SetDespawnExempt(false);
	}
	if (bDetourFlowChanged) SetTimeFlow(PerfSavedFlow);
	WriteReport(TEXT("detour"));
	BeginTimedSuites();
}
