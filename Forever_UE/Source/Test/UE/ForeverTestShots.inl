// shots：按一个文本脚本摆相机、换天气、跳时间、截图，带画面运行时肉眼检查画面用(不做断言)。
// 命令行：-ForeverTest=shots -ForeverTestShots=<脚本路径> [-ForeverTestOut=<输出目录>]，截图存成 <输出目录>/shot_<名字>.png。
// 脚本一行一条命令，#开头是注释：
//   weather <名字>                       换天气(走控制台命令Forever.SetWeather)
//   exec <控制台命令...>                  执行任意控制台命令
//   wait <秒>                            等现实时间
//   frames <帧数>                        等若干帧
//   time <时> <分>                       跳到今天(已过就是明天)的这个时刻，等跳完
//   flow <倍率>                          时钟流速(0.001≈停住)
//   pose <锚点> <前> <右> <上> <偏航> <俯仰>  相机放到锚点坐标系里的偏移处(厘米)，朝向=锚点朝向+偏航，俯仰(负=朝下)
//   abs <x> <y> <z> <偏航> <俯仰>          相机放到世界坐标
//   near <类名片段> <前> <右> <上> <偏航> <俯仰>  同pose，锚点=离当前相机最近、类名里含这个片段的Actor(位置和朝向)
//   follow <类名片段> <前> <右> <上> <偏航> <俯仰>  跟拍：离当前相机最近、类名里含这个片段、而且正在动的Actor(开着的车BP_Car、走着的人CitizenElement)，
//                                        先等30帧看谁挪了地方，之后每帧按它的位置和朝向摆相机，直到下一条pose/near/room/abs
//   room <序号> <u> <v> <上> <偏航> <俯仰> [词]  站到第几个有顶的房间里(u/v=沿建筑局部x/y偏离房间中心几个半边长)，写了词就只数类型或房间名里带它的
//   hitch <秒>                           这段时间里统计帧时间(平均、最长、超过平均两倍的帧数)，写进日志
//   shot <名字>                          截图，并把帧率、平均场景亮度(EV100)、曝光系数写进日志
// 锚点：start=开局时玩家的位置和朝向；road=最长的一条平直车道的中点，朝向沿车道；roadN(N=1..7)=其余按长度排的平直车道；peak=地形最高的格点。

// 读玩家视图上一帧的平均场景亮度和曝光：自动曝光会把画面拉回差不多的亮度，光看截图分不出场景本身亮了还是暗了。
// 引擎没有公开玩家视图的状态对象，所以挂一个视图扩展，在每帧建视图时把这两个数抄出来(场景捕获的视图没有曝光状态，跳过)。
// 数值是显卡回读的，晚几帧；平均亮度是钳制和平滑之前的测光值。
class FForeverLuminanceProbe : public FSceneViewExtensionBase
{
public:
	FForeverLuminanceProbe(const FAutoRegister& AutoRegister) : FSceneViewExtensionBase(AutoRegister) {}
	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {
		if (InView.bIsSceneCapture || InView.bIsReflectionCapture) return;
		const float Luminance = InView.GetLastAverageSceneLuminance();
		if (Luminance <= 0.f) return;
		AverageLuminance = Luminance;
		Exposure = InView.GetLastEyeAdaptationExposure();
	}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}

	float AverageLuminance = 0.f;
	float Exposure = 0.f;
};

void UForeverTestSubsystem::BeginShots()
{
	bShotsDone = true;
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	FString Path;
	FParse::Value(FCommandLine::Get(), TEXT("-ForeverTestShots="), Path);
	TArray<FString> Lines;
	if (!Controller || !Controller->GetPawn() || Path.IsEmpty() || !FFileHelper::LoadFileToStringArray(Lines, *Path)) {
		Check(false, TEXT("shots: player and a readable script given by -ForeverTestShots="), Path);
		WriteReport(TEXT("shots"));
		BeginTimedSuites();
		return;
	}
	ShotCommands.Reset();
	for (FString Line : Lines) {
		Line.TrimStartAndEndInline();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
		TArray<FString> Words;
		Line.ParseIntoArrayWS(Words);
		ShotCommands.Add(Words);
	}
	ShotCursor = 0;
	ShotWaitUntil = 0.0;
	ShotWaitFrames = 0;
	bShotWaitSkip = false;
	bShotPose = false;

	if (!LuminanceProbe.IsValid()) LuminanceProbe = FSceneViewExtensions::NewExtension<FForeverLuminanceProbe>();

	APawn* Pawn = Controller->GetPawn();
	ShotAnchors.Reset();
	ShotAnchors.Add(TEXT("start"), FTransform(FRotator(0.0, Pawn->GetActorRotation().Yaw, 0.0), Pawn->GetActorLocation()));
	// 平直的地面车道按长度排，最长的是road，其余road1..road7。
	struct FLane { float Length; int From; FVector Middle; FVector Forward; };
	TArray<FLane> Lanes;
	if (Actor->GetMap()) {
		for (const auto& [From, Outs] : Actor->GetMap()->GetVehicleNavGraph()) {
			for (const auto& [To, Conn] : Outs) {
				if (!Conn || !Conn->GetControls().empty()) continue;
				const Node A = Conn->GetPoint(0.f), B = Conn->GetPoint(1.f);
				if (A.GetZ() < 0.f || FMath::Abs(A.GetZ() - B.GetZ()) > 0.001f) continue;
				const FVector Start = FVector(A.GetX(), A.GetY(), A.GetZ()) * kTestWorldScale, End = FVector(B.GetX(), B.GetY(), B.GetZ()) * kTestWorldScale;
				Lanes.Add({ (float)FVector::Dist(Start, End), From, (Start + End) * 0.5, (End - Start).GetSafeNormal() });
			}
		}
	}
	Lanes.Sort([](const FLane& A, const FLane& B) { return A.Length != B.Length ? A.Length > B.Length : A.From < B.From; });
	int32 Index = 0;
	FVector Last = FVector(1.0e12);
	for (const FLane& Lane : Lanes) {
		if (FVector::Dist2D(Lane.Middle, Last) < 3000.0) continue; // 同一条路的另一条车道
		Last = Lane.Middle;
		const FString Name = Index == 0 ? FString(TEXT("road")) : FString::Printf(TEXT("road%d"), Index);
		ShotAnchors.Add(Name, FTransform(Lane.Forward.Rotation(), Lane.Middle));
		UE_LOG(LogForeverTest, Display, TEXT("shots: anchor %s at %s forward %s length %.0f"), *Name, *Lane.Middle.ToString(), *Lane.Forward.ToString(), Lane.Length);
		if (++Index >= 8) break;
	}
	// 地形最高的格点是peak(朝向+X)：看山、看大片没细化的地形用。
	if (const Map* TerrainMap = Actor->GetMap()) {
		const std::pair<int, int> MapSize = TerrainMap->GetSize();
		int32 PeakX = 0, PeakY = 0;
		float PeakHeight = -1.0e9f;
		for (int32 Y = 0; Y < MapSize.second; Y++) for (int32 X = 0; X < MapSize.first; X++) {
			const float Height = TerrainMap->GetHeight(X, Y);
			if (Height > PeakHeight) { PeakHeight = Height; PeakX = X; PeakY = Y; }
		}
		if (PeakHeight > -1.0e8f) {
			const FVector Peak = FVector(PeakX, PeakY, PeakHeight) * kTestWorldScale;
			ShotAnchors.Add(TEXT("peak"), FTransform(FRotator::ZeroRotator, Peak));
			UE_LOG(LogForeverTest, Display, TEXT("shots: anchor peak at %s"), *Peak.ToString());
		}
	}
	UE_LOG(LogForeverTest, Display, TEXT("shots: anchor start at %s, %d commands"), *Pawn->GetActorLocation().ToString(), ShotCommands.Num());

	if (ACharacter* Character = Cast<ACharacter>(Pawn)) {
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		Character->GetCharacterMovement()->GravityScale = 0.f;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ShotCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Pawn->GetActorLocation(), FRotator::ZeroRotator, Params);
	if (ACameraActor* Camera = ShotCamera.Get()) {
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Controller->SetViewTarget(Camera);
	}
	Phase = EPhase::Shots;
}

void UForeverTestSubsystem::TickShots(float DeltaTime)
{
	AForeverFrameworkActor* Actor = Framework.Get();
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Controller || !Pawn || !ShotCamera.IsValid() || ShotCursor >= ShotCommands.Num()) {
		Metric(TEXT("shots.commands"), ShotCommands.Num());
		WriteReport(TEXT("shots"));
		if (Pawn) Pawn->SetActorHiddenInGame(false);
		if (Controller && Pawn) Controller->SetViewTarget(Pawn);
		if (ShotCamera.IsValid()) ShotCamera->Destroy();
		BeginTimedSuites();
		return;
	}
	// follow：候选里挑一个这半秒挪过地方的、离镜头最近的，之后每帧跟着它摆镜头。
	if (ShotFollowPickFrames > 0 && --ShotFollowPickFrames == 0) {
		const FVector From = bShotPose ? ShotLocation : Pawn->GetActorLocation();
		AActor* Best = nullptr;
		double BestDistance = TNumericLimits<double>::Max();
		for (const auto& Candidate : ShotFollowCandidates) {
			AActor* Moving = Candidate.Key.Get();
			if (!Moving || FVector::DistSquared(Moving->GetActorLocation(), Candidate.Value) < 20.0 * 20.0) continue;
			const double Distance = FVector::DistSquared(Moving->GetActorLocation(), From);
			if (Distance < BestDistance) { BestDistance = Distance; Best = Moving; }
		}
		ShotFollowTarget = Best;
		if (Best) {
			UE_LOG(LogForeverTest, Display, TEXT("shots: follow -> %s (%s) at %s, %.0f cm away, %d candidates"), *Best->GetName(), *Best->GetClass()->GetName(), *Best->GetActorLocation().ToString(), FMath::Sqrt(BestDistance), ShotFollowCandidates.Num());
		}
		else {
			UE_LOG(LogForeverTest, Warning, TEXT("shots: follow found nothing moving among %d candidates"), ShotFollowCandidates.Num());
		}
		ShotFollowCandidates.Reset();
	}
	if (const AActor* Target = ShotFollowTarget.Get()) {
		const FVector Forward = FRotator(0.0, Target->GetActorRotation().Yaw, 0.0).Vector();
		const FVector Right(-Forward.Y, Forward.X, 0.0);
		ShotLocation = Target->GetActorLocation() + Forward * ShotFollowOffset.X + Right * ShotFollowOffset.Y + FVector(0.0, 0.0, ShotFollowOffset.Z);
		ShotRotation = FRotator(ShotFollowPitch, Target->GetActorRotation().Yaw + ShotFollowYaw, 0.0);
		bShotPose = true;
	}
	// 每帧把相机和玩家按住：建筑/地形的加载跟着玩家走，玩家藏起来放在相机后面一点。
	if (bShotPose) {
		ShotCamera->SetActorLocationAndRotation(ShotLocation, ShotRotation);
		Pawn->SetActorHiddenInGame(true);
		Pawn->SetActorLocation(ShotLocation - ShotRotation.Vector() * 150.0, false, nullptr, ETeleportType::TeleportPhysics);
		Controller->SetControlRotation(ShotRotation);
		if (Controller->GetViewTarget() != ShotCamera.Get()) Controller->SetViewTarget(ShotCamera.Get());
	}
	if (ShotHitchUntil > 0.0) {
		ShotHitchFrames.Add(FApp::GetDeltaTime() * 1000.0);
		ShotHitchGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
		ShotHitchRender += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		ShotHitchGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		if (FPlatformTime::Seconds() < ShotHitchUntil) return;
		ShotHitchUntil = 0.0;
		double Sum = 0.0, Max = 0.0;
		for (double Frame : ShotHitchFrames) { Sum += Frame; Max = FMath::Max(Max, Frame); }
		const double Average = Sum / FMath::Max(ShotHitchFrames.Num(), 1);
		int32 Slow = 0;
		for (double Frame : ShotHitchFrames) if (Frame > Average * 2.0) Slow++;
		ShotHitchFrames.Sort();
		const double P99 = ShotHitchFrames.Num() ? ShotHitchFrames[FMath::Min(ShotHitchFrames.Num() - 1, ShotHitchFrames.Num() * 99 / 100)] : 0.0;
		const double Count = FMath::Max(ShotHitchFrames.Num(), 1);
		UE_LOG(LogForeverTest, Display, TEXT("shots: hitch result frames %d average %.2f ms p99 %.2f ms max %.2f ms, %d frames over twice the average; game %.2f ms render %.2f ms gpu %.2f ms"),
			ShotHitchFrames.Num(), Average, P99, Max, Slow, ShotHitchGame / Count, ShotHitchRender / Count, ShotHitchGpu / Count);
	}
	if (bShotWaitSkip) {
		if (Actor->IsTimeSkipping()) return;
		bShotWaitSkip = false;
	}
	if (ShotWaitFrames > 0) { ShotWaitFrames--; return; }
	if (FPlatformTime::Seconds() < ShotWaitUntil) return;

	const TArray<FString>& Words = ShotCommands[ShotCursor++];
	const FString& Verb = Words[0];
	auto Number = [&](int32 Index) { return Words.IsValidIndex(Index) ? FCString::Atod(*Words[Index]) : 0.0; };
	UE_LOG(LogForeverTest, Display, TEXT("shots: %s"), *FString::Join(Words, TEXT(" ")));
	if (Verb == TEXT("weather") && Words.Num() >= 2) {
		GEngine->Exec(World, *FString::Printf(TEXT("Forever.SetWeather %s %s"), *Words[1], Words.IsValidIndex(2) ? *Words[2] : TEXT("")));
	}
	else if (Verb == TEXT("exec") && Words.Num() >= 2) {
		TArray<FString> Rest(Words);
		Rest.RemoveAt(0);
		GEngine->Exec(World, *FString::Join(Rest, TEXT(" ")));
	}
	else if (Verb == TEXT("wait")) {
		ShotWaitUntil = FPlatformTime::Seconds() + Number(1);
	}
	else if (Verb == TEXT("frames")) {
		ShotWaitFrames = (int32)Number(1);
	}
	else if (Verb == TEXT("time")) {
		Time Target = *Actor->GetPlayer()->GetTime();
		Target.SetTime((int)Number(1), (int)Number(2), 0, 0);
		if (!(*Actor->GetPlayer()->GetTime() < Target)) Target.AddDays(1);
		bShotWaitSkip = Actor->BeginTimeSkip(Target);
	}
	else if (Verb == TEXT("flow")) {
		SetTimeFlow(Number(1));
	}
	else if (Verb == TEXT("follow") && Words.Num() >= 7) {
		// 跟拍离镜头最近的、类名里带这个词、而且正在动的Actor(一辆开着的车、一个走着的人)：镜头摆在它的前/右/上各多少厘米，朝它的朝向加偏航。
		// 先记下候选现在的位置，30帧后挑挪过地方的；别的摆镜头命令(pose/near/room/abs)会结束跟拍。
		ShotFollowTarget.Reset();
		ShotFollowCandidates.Reset();
		for (TActorIterator<AActor> It(World); It; ++It) {
			if (*It == Pawn || It->IsHidden() || !It->GetClass()->GetName().Contains(Words[1])) continue;
			ShotFollowCandidates.Add(*It, It->GetActorLocation());
		}
		ShotFollowOffset = FVector(Number(2), Number(3), Number(4));
		ShotFollowYaw = Number(5);
		ShotFollowPitch = Number(6);
		ShotFollowPickFrames = 30;
		ShotWaitFrames = 31;
	}
	else if (Verb == TEXT("pose") && Words.Num() >= 7) {
		ShotFollowTarget.Reset();
		const FTransform* Anchor = ShotAnchors.Find(Words[1]);
		if (!Anchor) Anchor = ShotAnchors.Find(TEXT("start"));
		const FRotator Base = Anchor->Rotator();
		const FVector Forward = FRotator(0.0, Base.Yaw, 0.0).Vector();
		const FVector Right(-Forward.Y, Forward.X, 0.0);
		ShotLocation = Anchor->GetLocation() + Forward * Number(2) + Right * Number(3) + FVector(0.0, 0.0, Number(4));
		ShotRotation = FRotator(Number(6), Base.Yaw + Number(5), 0.0);
		bShotPose = true;
	}
	else if (Verb == TEXT("near") && Words.Num() >= 7) {
		ShotFollowTarget.Reset();
		const FVector From = bShotPose ? ShotLocation : Pawn->GetActorLocation();
		AActor* Best = nullptr;
		double BestDistance = TNumericLimits<double>::Max();
		for (TActorIterator<AActor> It(World); It; ++It) {
			if (*It == Pawn || !It->GetClass()->GetName().Contains(Words[1])) continue;
			const double Distance = FVector::DistSquared(It->GetActorLocation(), From);
			if (Distance < BestDistance) { BestDistance = Distance; Best = *It; }
		}
		if (Best) {
			const FVector Forward = FRotator(0.0, Best->GetActorRotation().Yaw, 0.0).Vector();
			const FVector Right(-Forward.Y, Forward.X, 0.0);
			ShotLocation = Best->GetActorLocation() + Forward * Number(2) + Right * Number(3) + FVector(0.0, 0.0, Number(4));
			ShotRotation = FRotator(Number(6), Best->GetActorRotation().Yaw + Number(5), 0.0);
			bShotPose = true;
			UE_LOG(LogForeverTest, Display, TEXT("shots: near %s -> %s at %s (%.0f cm away)"), *Words[1], *Best->GetName(), *Best->GetActorLocation().ToString(), FMath::Sqrt(BestDistance));
		}
		else {
			UE_LOG(LogForeverTest, Warning, TEXT("shots: no actor whose class name contains %s"), *Words[1]);
		}
	}
	else if (Verb == TEXT("room") && Words.Num() >= 7) {
		ShotFollowTarget.Reset();
		// 第 N 个有顶的房间(建筑按名字排序，房间按建筑里的顺序)：站在房间中心沿建筑局部 x/y 偏 u/v 个半边长的位置(-1/1 就是贴着墙)。
		// 最后可以再写一个词：只数建筑类型或房间名里带这个词的房间。
		const FString Filter = Words.IsValidIndex(7) ? Words[7] : FString();
		TArray<FString> Names;
		for (const auto& [Name, B] : Actor->GetMap()->GetBuildings()) Names.Add(UTF8_TO_TCHAR(Name.c_str()));
		Names.Sort();
		int32 Skip = (int32)Number(1);
		const Building* FoundBuilding = nullptr;
		const Room* FoundRoom = nullptr;
		for (const FString& Name : Names) {
			const Building* B = Actor->GetMap()->GetBuildings().at(TCHAR_TO_UTF8(*Name));
			for (const Room* R : B->GetRooms()) {
				if (R->IsOpenAir()) continue;
				if (!Filter.IsEmpty() && !FString(UTF8_TO_TCHAR(B->GetType().c_str())).Contains(Filter) && !FString(UTF8_TO_TCHAR(R->GetName().c_str())).Contains(Filter)) continue;
				if (Skip > 0) { Skip--; continue; }
				FoundBuilding = B;
				FoundRoom = R;
				break;
			}
			if (FoundRoom) break;
		}
		if (FoundRoom) {
			const float LocalX = FoundRoom->GetPosX() + (float)Number(2) * FoundRoom->GetSizeX() * 0.5f;
			const float LocalY = FoundRoom->GetPosY() + (float)Number(3) * FoundRoom->GetSizeY() * 0.5f;
			const auto [X0, Y0] = FoundBuilding->LocalToWorld(LocalX, LocalY);
			const auto [X1, Y1] = FoundBuilding->LocalToWorld(LocalX + 1.f, LocalY);
			ShotLocation = FVector(X0 * kTestWorldScale, Y0 * kTestWorldScale, FoundBuilding->GetFloorWorldZ(FoundRoom->GetLayer()) * kTestWorldScale + Number(4));
			ShotRotation = FRotator(Number(6), FMath::RadiansToDegrees(FMath::Atan2(Y1 - Y0, X1 - X0)) + Number(5), 0.0);
			bShotPose = true;
			UE_LOG(LogForeverTest, Display, TEXT("shots: room %d -> %s (%s, building %s, layer %d, %.1f x %.1f m) at %s"), (int32)Number(1),
				UTF8_TO_TCHAR(FoundRoom->GetAddress().c_str()), UTF8_TO_TCHAR(FoundRoom->GetName().c_str()), UTF8_TO_TCHAR(FoundBuilding->GetType().c_str()),
				FoundRoom->GetLayer(), FoundRoom->GetSizeX() * 10.f, FoundRoom->GetSizeY() * 10.f, *ShotLocation.ToString());
		}
		else {
			UE_LOG(LogForeverTest, Warning, TEXT("shots: no roofed room number %d"), (int32)Number(1));
		}
	}
	else if (Verb == TEXT("hitch")) {
		ShotHitchFrames.Reset();
		ShotHitchGame = ShotHitchRender = ShotHitchGpu = 0.0;
		ShotHitchUntil = FPlatformTime::Seconds() + Number(1);
	}
	else if (Verb == TEXT("abs") && Words.Num() >= 6) {
		ShotFollowTarget.Reset();
		ShotLocation = FVector(Number(1), Number(2), Number(3));
		ShotRotation = FRotator(Number(5), Number(4), 0.0);
		bShotPose = true;
	}
	else if (Verb == TEXT("shot") && Words.Num() >= 2) {
		// 顺手记一下最近的帧率(引擎自己平滑过的帧时间)。
		extern ENGINE_API float GAverageFPS;
		// 平均场景亮度换成EV100(亮一倍加1)：log2(亮度×100/12.5)。
		const float Luminance = LuminanceProbe.IsValid() ? LuminanceProbe->AverageLuminance : 0.f;
		UE_LOG(LogForeverTest, Display, TEXT("shots: %s fps %.1f luminance %.3f (EV100 %.2f) exposure %.5f"), *Words[1], GAverageFPS,
			Luminance, Luminance > 0.f ? FMath::Log2(Luminance * 8.f) : 0.f, LuminanceProbe.IsValid() ? LuminanceProbe->Exposure : 0.f);
		const FString File = OutDir / FString::Printf(TEXT("shot_%s.png"), *Words[1]);
		FScreenshotRequest::RequestScreenshot(File, /*bInShowUI=*/false, /*bAddFilenameSuffix=*/false);
		ShotWaitFrames = 4;
	}
	else {
		UE_LOG(LogForeverTest, Warning, TEXT("shots: unknown command"));
	}
}
