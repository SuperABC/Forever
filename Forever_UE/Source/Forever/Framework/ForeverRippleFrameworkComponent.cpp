#include "Framework/ForeverRippleFrameworkComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "TextureResource.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverWaterFrameworkComponent.h"

// 这些资产都由Tools/Internal/WaterMaterial/build_water_assets.py生成。
#define RIPPLE_STEP_MATERIAL_PATH "/Game/Asset/Core/Terrain/Water/M_WaterRippleStep.M_WaterRippleStep"
#define RIPPLE_STAMP_MATERIAL_PATH "/Game/Asset/Core/Terrain/Water/M_WaterRippleStamp.M_WaterRippleStamp"
#define RIPPLE_COLLECTION_PATH "/Game/Asset/Core/Terrain/Water/MPC_Water.MPC_Water"
#define RIPPLE_WHITE_TEXTURE_PATH "/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"

UForeverRippleFrameworkComponent::UForeverRippleFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	// 这一帧谁碰了水(UForeverSplashFrameworkComponent在同一个组里找)定下来之后再算。
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

bool UForeverRippleFrameworkComponent::EnsureTargets() {
	if (bGenerated) return stateTargets.Num() == 2;
	bGenerated = true;
	// 无画面运行(-nullrhi，自动化测试)不建。
	if (!FApp::CanEverRender()) return false;
	UMaterialInterface* stepMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(RIPPLE_STEP_MATERIAL_PATH));
	UMaterialInterface* stampBase = LoadObject<UMaterialInterface>(nullptr, TEXT(RIPPLE_STAMP_MATERIAL_PATH));
	whiteTexture = LoadObject<UTexture2D>(nullptr, TEXT(RIPPLE_WHITE_TEXTURE_PATH));
	waterCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT(RIPPLE_COLLECTION_PATH));
	if (!stepMaterial || !stampBase || !whiteTexture || !waterCollection) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverRippleFrameworkComponent: ripple materials under /Game/Asset/Core/Terrain/Water are missing (run Tools/Internal/WaterMaterial/build_water_assets.py), water gets no interactive ripples."));
		return false;
	}
	stampMaterial = UMaterialInstanceDynamic::Create(stampBase, this);
	if (!stampMaterial) return false;
	stampMaterial->SetScalarParameterValue(TEXT("MaxHeight"), kStampMax);
	tilePixels = FMath::Clamp(tilePixelCount, 128, 2048);
	for (int32 index = 0; index < 2; index++) {
		// 寻址用"夹住"：各级的回绕在材质里自己按格子算。
		UTextureRenderTarget2D* target = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		target->RenderTargetFormat = RTF_RGBA16f;
		target->ClearColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
		target->bAutoGenerateMips = false;
		target->AddressX = TA_Clamp;
		target->AddressY = TA_Clamp;
		target->Filter = TF_Bilinear;
		target->InitAutoFormat(tilePixels * 2, tilePixels * 2);
		target->UpdateResourceImmediate(true);
		UMaterialInstanceDynamic* material = UMaterialInstanceDynamic::Create(stepMaterial, this);
		material->SetTextureParameterValue(TEXT("Prev"), target);
		stateTargets.Add(target);
		stepMaterials.Add(material);
	}
	levels.SetNum(FMath::Clamp(rippleLevels, 1, kMaxLevels));
	return true;
}

float UForeverRippleFrameworkComponent::GetReach() const {
	// 最粗一级在离窗口中心0.66倍半边长处开始淡出(水面材质里的数)。
	return GetWorldSize(FMath::Clamp(rippleLevels, 1, kMaxLevels) - 1) * 0.5f * 0.75f;
}

void UForeverRippleFrameworkComponent::AddImpact(const FVector2D& center, float radius, float speed) {
	FSource& source = pending.AddDefaulted_GetRef();
	source.center = center;
	source.forwardHalf = source.sideHalf = FMath::Max(radius, 1.f);
	source.impact = FMath::Clamp(speed * impactGain, 0.f, kStampMax);
}

void UForeverRippleFrameworkComponent::AddMotion(const FVector2D& center, float yawDegrees, float forwardHalf, float sideHalf, float speed, float depth) {
	FSource& source = pending.AddDefaulted_GetRef();
	source.center = center;
	// 速度是负的(倒着走)就把朝向掉个头，速度取正。
	source.yaw = speed < 0.f ? yawDegrees + 180.f : yawDegrees;
	source.forwardHalf = FMath::Max(forwardHalf, 1.f);
	source.sideHalf = FMath::Max(sideHalf, 1.f);
	source.speed = FMath::Abs(speed);
	source.depth = depth > 0.f ? depth : motionDepth;
}

void UForeverRippleFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (!EnsureTargets() || !camera) {
		pending.Reset();
		return;
	}
	UpdateTest(DeltaTime);
	const double now = world->GetTimeSeconds();
	if (pending.Num() > 0) {
		lastSourceTime = now;
		totalSources += pending.Num();
	}
	lastSourceCount = pending.Num();
	const float frameSeconds = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
	const FVector cameraLocation = camera->GetCameraLocation();

	// 每一级分成kGrid×kGrid块，一块收到扰动(或者在扰动的波传得到的范围里)之后算sleepSeconds就停，各块各停各的。
	// 一级里一块都不算时窗口不跟相机，重新收到扰动时整格清零、窗口重新定在相机这儿。
	TArray<FCanvasUVTri> triangles;
	bool anyRunning = false;
	for (int32 level = 0; level < levels.Num(); level++) {
		FLevel& state = levels[level];
		state.previousFresh = MoveTemp(state.fresh);
		state.fresh.Reset();
		if (!state.bRunning) state.bWindowValid = false;
		ScrollWindow(level, cameraLocation);
		BuildStamps(level, frameSeconds, now, triangles);
		state.bRunning = false;
		for (int32 block = 0; block < kGrid * kGrid; block++) {
			const bool active = now < state.blockUntil[block];
			// 刚停下来的块：两张图集里各留着差一步的残波(已经衰减得很小)，接下来两帧各清一次。
			if (state.blockActive[block] && !active) state.blockClear[block] = 2;
			state.blockActive[block] = active;
			state.bRunning |= active;
		}
		// 一块都不算的级：窗口每帧重新定在相机这儿，"新盖到的区域"不用清(醒过来的那一帧才清)。
		if (!state.bRunning) state.fresh.Reset();
		anyRunning |= state.bRunning;
	}
	pending.Reset();
	UForeverWaterFrameworkComponent* water = GetOwner() ? GetOwner()->FindComponentByClass<UForeverWaterFrameworkComponent>() : nullptr;
	if (!anyRunning) {
		// 都停了：水面材质里整个跳过采样。
		if (bActive) {
			bActive = false;
			WriteParameters();
		}
		return;
	}
	bActive = true;

	// 一帧只往贴图里画一次(在渲染线程上每画一批有约0.15毫秒的固定开销，所以四级挤在一张图集里、共用一个材质、每帧只算一步)：
	// 在算的块走一步(读最新的那张，写另一张)，再把该清的地方清零、这一帧的扰动加上去。写完的这张成了最新的。
	UMaterialInstanceDynamic* step = stepMaterials[current];
	const int32 next = 1 - current;
	step->SetVectorParameterValue(TEXT("Common"), FLinearColor(1.f / tilePixels, FMath::Clamp(smoothing, 0.f, 0.2f), 0.2f, 0.f));
	for (int32 level = 0; level < kMaxLevels; level++) SetStepParameters(step, level, frameSeconds);
	const double atlas = tilePixels * 2.0;
	UCanvas* canvas = nullptr;
	FVector2D canvasSize;
	FDrawToRenderTargetContext context;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, stateTargets[next], canvas, canvasSize, context);
	if (canvas) {
		const int32 blockPixels = tilePixels / kGrid;
		auto clearRect = [&](double x, double y, double width, double height) {
			canvas->K2_DrawTexture(whiteTexture, FVector2D(x, y), FVector2D(width, height), FVector2D(0.0, 0.0), FVector2D(1.0, 1.0), FLinearColor(0.f, 0.f, 0.f, 0.f), BLEND_Opaque);
		};
		// 把一级里的一片区域(世界格子编号)清成平静的水面。世界格子编号对一级的像素数取模就是格子里的像素，跨过格子边就拆开画。
		auto clearCells = [&](int32 level, const TArray<FIntRect>& list) {
			const FIntPoint origin = TileOrigin(level);
			for (const FIntRect& cells : list) {
				for (int32 x = cells.Min.X; x < cells.Max.X; ) {
					const int32 pixelX = ((x % tilePixels) + tilePixels) % tilePixels;
					const int32 width = FMath::Min(cells.Max.X - x, tilePixels - pixelX);
					for (int32 y = cells.Min.Y; y < cells.Max.Y; ) {
						const int32 pixelY = ((y % tilePixels) + tilePixels) % tilePixels;
						const int32 height = FMath::Min(cells.Max.Y - y, tilePixels - pixelY);
						clearRect(origin.X + pixelX, origin.Y + pixelY, width, height);
						y += height;
					}
					x += width;
				}
			}
		};
		// 上一帧窗口新盖到的地方：上一帧已经在那张图集里清过，这一张里还留着一个周期以外的旧波。要在推进之前清——
		// 在算的块随后被推进的结果盖掉(那是对的)，没在算的块留下清过的零。放在推进之后的话会把刚算出来的波一起抹掉。
		for (int32 level = 0; level < levels.Num(); level++) clearCells(level, levels[level].previousFresh);
		// 在算的块走一步。所有级、所有要算的块拼成一批三角形一次画完：画布上带材质的矩形是一块一块单独画的(每块约0.13毫秒的
		// 固定开销，2026-12-23试过一块一个矩形，一百多块就是二十多毫秒)，带材质的三角形是整批一起画的。一行里连着的块并成一条。
		TArray<FCanvasUVTri> stepTriangles;
		for (int32 level = 0; level < levels.Num(); level++) {
			const FLevel& state = levels[level];
			const FIntPoint origin = TileOrigin(level);
			for (int32 row = 0; row < kGrid; row++) {
				for (int32 column = 0; column < kGrid; ) {
					if (!state.blockActive[row * kGrid + column]) {
						column++;
						continue;
					}
					int32 end = column + 1;
					while (end < kGrid && state.blockActive[row * kGrid + end]) end++;
					const FVector2D low(origin.X + column * blockPixels, origin.Y + row * blockPixels);
					const FVector2D high(origin.X + end * blockPixels, origin.Y + (row + 1) * blockPixels);
					FCanvasUVTri first;
					first.V0_Pos = low; first.V0_UV = low / atlas;
					first.V1_Pos = FVector2D(high.X, low.Y); first.V1_UV = first.V1_Pos / atlas;
					first.V2_Pos = high; first.V2_UV = high / atlas;
					FCanvasUVTri second;
					second.V0_Pos = low; second.V0_UV = low / atlas;
					second.V1_Pos = high; second.V1_UV = high / atlas;
					second.V2_Pos = FVector2D(low.X, high.Y); second.V2_UV = second.V2_Pos / atlas;
					stepTriangles.Add(first);
					stepTriangles.Add(second);
					column = end;
				}
			}
		}
		if (stepTriangles.Num() > 0) canvas->K2_DrawMaterialTriangle(step, MoveTemp(stepTriangles));
		for (int32 level = 0; level < levels.Num(); level++) {
			FLevel& state = levels[level];
			const FIntPoint origin = TileOrigin(level);
			// 刚停下来的块清零。
			for (int32 block = 0; block < kGrid * kGrid; block++) {
				if (state.blockClear[block] == 0) continue;
				state.blockClear[block]--;
				if (!state.blockActive[block]) clearRect(origin.X + (block % kGrid) * blockPixels, origin.Y + (block / kGrid) * blockPixels, blockPixels, blockPixels);
			}
			// 这一帧窗口新盖到的地方：读的那张图集里那些位置是一个周期以外的旧波，推进出来的是垃圾，清成平静的水面。
			clearCells(level, state.fresh);
		}
		if (triangles.Num() > 0) canvas->K2_DrawMaterialTriangle(stampMaterial, MoveTemp(triangles));
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, context);
	current = next;
	// 水面材质读最新的这一张(水面网格还没建好时这一下没有效果，所以每帧都给)。
	if (water) water->SetRippleTexture(stateTargets[current]);
	WriteParameters();
}

void UForeverRippleFrameworkComponent::ScrollWindow(int32 level, const FVector& cameraLocation) {
	// 和痕迹图同一套(ForeverTrailFrameworkComponent::ScrollWindow)：一级按世界坐标回绕，窗口跟着相机挪，记下新盖到的区域。
	FLevel& state = levels[level];
	const int32 half = tilePixels / 2;
	const double cell = GetWorldSize(level) / tilePixels;
	const FIntPoint cameraCell(FMath::FloorToInt32(cameraLocation.X / cell), FMath::FloorToInt32(cameraLocation.Y / cell));
	const FIntRect whole(cameraCell.X - half, cameraCell.Y - half, cameraCell.X + half, cameraCell.Y + half);
	if (!state.bWindowValid) {
		state.bWindowValid = true;
		state.windowCell = cameraCell;
		state.windowCenter = FVector2D(cameraCell.X * cell, cameraCell.Y * cell);
		state.fresh.Add(whole);
		return;
	}
	const int32 marginCells = FMath::Max(FMath::FloorToInt32(windowMargin / cell), 1);
	const FIntPoint delta = cameraCell - state.windowCell;
	if (FMath::Abs(delta.X) < marginCells && FMath::Abs(delta.Y) < marginCells) return;

	if (FMath::Abs(delta.X) >= tilePixels || FMath::Abs(delta.Y) >= tilePixels) {
		state.fresh.Add(whole);
	}
	else {
		if (delta.X > 0) state.fresh.Add(FIntRect(state.windowCell.X + half, whole.Min.Y, whole.Max.X, whole.Max.Y));
		else if (delta.X < 0) state.fresh.Add(FIntRect(whole.Min.X, whole.Min.Y, state.windowCell.X - half, whole.Max.Y));
		if (delta.Y > 0) state.fresh.Add(FIntRect(whole.Min.X, state.windowCell.Y + half, whole.Max.X, whole.Max.Y));
		else if (delta.Y < 0) state.fresh.Add(FIntRect(whole.Min.X, whole.Min.Y, whole.Max.X, state.windowCell.Y - half));
	}
	state.windowCell = cameraCell;
	state.windowCenter = FVector2D(cameraCell.X * cell, cameraCell.Y * cell);
}

void UForeverRippleFrameworkComponent::BuildStamps(int32 level, float frameSeconds, double now, TArray<FCanvasUVTri>& outTriangles) {
	const double worldSize = GetWorldSize(level);
	const double texel = worldSize / tilePixels;
	const double scale = tilePixels / worldSize; // 世界厘米 -> 这一级的像素
	const FVector2D windowCenter = levels[level].windowCenter;
	const FVector2D origin(TileOrigin(level));
	const FVector2D tileUV((level & 1) * 2.0, (level >> 1) * 2.0);
	const float speedLimit = motionSpeedCap * waveSpeed[level];
	FLevel& state = levels[level];
	// 一块的边长(cm)，和这个扰动的波在衰减完之前传得到多远：这个范围里的块都得算。
	const double blockSize = worldSize / kGrid;
	const double travelReach = FMath::Min(waveSpeed[level] * decaySeconds[level] * 3.0, worldSize * 0.4);

	// 每个扰动两个三角形，参数放在顶点色的4个字节里(画布上画材质没有逐个传参数的接口；顶点色传到材质里是8位的)：
	// R=轮廓的软边占半径的比例 G=移动的强度 B=不用 A=砸水的强度，强度=开方(厘米/kStampMax)。
	// 贴图坐标=扰动的局部坐标(u沿前进方向，0后1前；v横向)+2×这一级在图集里的格子：材质靠整数部分知道是哪一级，把画到别的格子里的部分丢掉。
	for (const FSource& source : pending) {
		// 比3个像素还小的东西放大到3个像素(不然画不出轮廓)，强度按面积减下来：粗的级只收到小东西的一点点，太少就不加。
		const float minHalf = 3.f * (float)texel;
		const float forwardHalf = FMath::Max(source.forwardHalf, minHalf);
		const float sideHalf = FMath::Max(source.sideHalf, minHalf);
		const float shrink = (source.forwardHalf * source.sideHalf) / (forwardHalf * sideHalf);
		if (shrink < minShrink) continue;
		const double reach = FMath::Sqrt(forwardHalf * forwardHalf + sideHalf * sideHalf);
		const double limit = worldSize * 0.5 - reach;
		// 窗口外的不画：画进去会回绕到窗口里别的地方。
		if (FMath::Abs(source.center.X - windowCenter.X) > limit || FMath::Abs(source.center.Y - windowCenter.Y) > limit) continue;
		// 软边的宽度按这一级的像素定：每一级只收到属于自己尺度的那部分扰动。
		const float soft = FMath::Clamp(bandPixels * (float)texel / FMath::Min(forwardHalf, sideHalf), 0.06f, 1.f);
		// 移动：这一帧物体往前挪了一小段，水面的鼓包跟着挪——软边那一圈前面高出、后面低下去的量=鼓包高度×挪的距离÷软边宽度。
		const float travel = FMath::Min(source.speed, speedLimit) * frameSeconds;
		const float motion = source.depth * travel / (soft * forwardHalf) * shrink;
		const float impact = source.impact * shrink;
		if (motion < 0.002f && impact < 0.002f) continue;
		// 块的编号=世界坐标÷块边长再对kGrid取模，和贴图像素同一套回绕。
		const int32 firstX = FMath::FloorToInt32((source.center.X - reach - travelReach) / blockSize), lastX = FMath::FloorToInt32((source.center.X + reach + travelReach) / blockSize);
		const int32 firstY = FMath::FloorToInt32((source.center.Y - reach - travelReach) / blockSize), lastY = FMath::FloorToInt32((source.center.Y + reach + travelReach) / blockSize);
		for (int32 blockY = firstY; blockY <= lastY; blockY++) {
			for (int32 blockX = firstX; blockX <= lastX; blockX++) {
				state.blockUntil[(((blockY % kGrid) + kGrid) % kGrid) * kGrid + (((blockX % kGrid) + kGrid) % kGrid)] = now + sleepSeconds;
			}
		}
		const FColor bytes(
			(uint8)FMath::Clamp(FMath::RoundToInt32(soft * 255.f), 0, 255),
			(uint8)FMath::Clamp(FMath::RoundToInt32(FMath::Sqrt(FMath::Clamp(motion / kStampMax, 0.f, 1.f)) * 255.f), 0, 255),
			0,
			(uint8)FMath::Clamp(FMath::RoundToInt32(FMath::Sqrt(FMath::Clamp(impact / kStampMax, 0.f, 1.f)) * 255.f), 0, 255));
		// 画布把顶点色按sRGB编码成8位再给材质：先按sRGB解码，编回去正好是这4个字节。
		const FLinearColor color = FLinearColor::FromSRGBColor(bytes);

		const double yaw = FMath::DegreesToRadians(source.yaw);
		const FVector2D forward(FMath::Cos(yaw) * forwardHalf * scale, FMath::Sin(yaw) * forwardHalf * scale);
		const FVector2D right(-FMath::Sin(yaw) * sideHalf * scale, FMath::Cos(yaw) * sideHalf * scale);
		FVector2D center(FMath::Fmod(source.center.X * scale, (double)tilePixels), FMath::Fmod(source.center.Y * scale, (double)tilePixels));
		if (center.X < 0.0) center.X += tilePixels;
		if (center.Y < 0.0) center.Y += tilePixels;
		const double reachPixels = reach * scale;
		// 跨过格子边的在另一头再画一份。
		for (int32 wrapX = -1; wrapX <= 1; wrapX++) {
			for (int32 wrapY = -1; wrapY <= 1; wrapY++) {
				const FVector2D local(center.X + wrapX * tilePixels, center.Y + wrapY * tilePixels);
				if (local.X + reachPixels < 0.0 || local.X - reachPixels > tilePixels || local.Y + reachPixels < 0.0 || local.Y - reachPixels > tilePixels) continue;
				const FVector2D at = origin + local;
				const FVector2D backLeft = at - forward - right, frontLeft = at + forward - right, frontRight = at + forward + right, backRight = at - forward + right;
				FCanvasUVTri first;
				first.V0_Pos = backLeft; first.V0_UV = tileUV + FVector2D(0.0, 0.0); first.V0_Color = color;
				first.V1_Pos = frontLeft; first.V1_UV = tileUV + FVector2D(1.0, 0.0); first.V1_Color = color;
				first.V2_Pos = frontRight; first.V2_UV = tileUV + FVector2D(1.0, 1.0); first.V2_Color = color;
				FCanvasUVTri second;
				second.V0_Pos = backLeft; second.V0_UV = tileUV + FVector2D(0.0, 0.0); second.V0_Color = color;
				second.V1_Pos = frontRight; second.V1_UV = tileUV + FVector2D(1.0, 1.0); second.V1_Color = color;
				second.V2_Pos = backRight; second.V2_UV = tileUV + FVector2D(0.0, 1.0); second.V2_Color = color;
				outTriangles.Add(first);
				outTriangles.Add(second);
			}
		}
	}
}

void UForeverRippleFrameworkComponent::SetStepParameters(UMaterialInstanceDynamic* material, int32 level, float stepSeconds) const {
	FLinearColor step(0.f, 0.f, 0.f, 0.f);
	FLinearColor edge(0.f, 0.f, 0.f, 0.f);
	if (levels.IsValidIndex(level) && levels[level].bRunning) {
		const double worldSize = GetWorldSize(level);
		const float texel = (float)(worldSize / tilePixels);
		const float speed = FMath::Max(waveSpeed[level], 1.f);
		// 一步里波走的距离不能超过约0.7个像素(显式差分会发散)：时间步夹在0.65个像素以内，帧率很低时这一级的波就走得慢一些。
		const float seconds = FMath::Min(stepSeconds, 0.65f * texel / speed);
		const float decay = FMath::Max(decaySeconds[level], 0.1f);
		step = FLinearColor(speed * speed * seconds / (texel * texel), FMath::Exp(-seconds / decay), FMath::Exp(-seconds / (decay * 4.f)), 1.f);
		const FVector2D center = levels[level].windowCenter / worldSize;
		edge = FLinearColor(FMath::Frac((float)center.X), FMath::Frac((float)center.Y), 0.f, seconds);
	}
	material->SetVectorParameterValue(*FString::Printf(TEXT("Step%d"), level), step);
	material->SetVectorParameterValue(*FString::Printf(TEXT("Edge%d"), level), edge);
}

void UForeverRippleFrameworkComponent::WriteParameters() {
	UWorld* world = GetWorld();
	UMaterialParameterCollectionInstance* instance = world && waterCollection ? world->GetParameterCollectionInstance(waterCollection) : nullptr;
	if (!instance) return;
	bool ok = instance->SetVectorParameterValue(TEXT("WaterRipple"), FLinearColor(rippleWorldSize, (float)tilePixels, bActive ? 1.f : 0.f, 0.f));
	for (int32 level = 0; level < kMaxLevels; level++) {
		const bool running = bActive && levels.IsValidIndex(level) && levels[level].bRunning;
		const FVector2D center = levels.IsValidIndex(level) ? levels[level].windowCenter : FVector2D::ZeroVector;
		ok &= instance->SetVectorParameterValue(*FString::Printf(TEXT("WaterRippleCenter%d"), level), FLinearColor((float)center.X, (float)center.Y, running ? 1.f : 0.f, 0.f));
	}
	if (!ok && !bParameterWarned) {
		bParameterWarned = true;
		UE_LOG(LogTemp, Warning, TEXT("UForeverRippleFrameworkComponent: MPC_Water lacks the WaterRipple parameters (rerun Tools/Internal/WaterMaterial/build_water_assets.py)."));
	}
}

void UForeverRippleFrameworkComponent::RunTest() {
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (!camera) return;
	FVector forward = camera->GetCameraRotation().Vector();
	forward.Z = 0.0;
	forward = forward.GetSafeNormal(1.0e-4, FVector::ForwardVector);
	testForward = FVector2D(forward.X, forward.Y);
	testOrigin = FVector2D(camera->GetCameraLocation().X, camera->GetCameraLocation().Y) + testForward * 700.0;
	testRemaining = 14.f;
	testTime = 0.f;
	// 镜头前7米砸一个圈(相当于一个人跳下去)。
	AddImpact(testOrigin, 45.f, 700.f);
	UE_LOG(LogTemp, Display, TEXT("Ripple: test started 7 m in front of the camera at (%.0f, %.0f)"), testOrigin.X, testOrigin.Y);
}

void UForeverRippleFrameworkComponent::UpdateTest(float deltaTime) {
	if (testRemaining <= 0.f) return;
	testRemaining -= deltaTime;
	testTime += deltaTime;
	const FVector2D right(-testForward.Y, testForward.X);
	// 一个人那么大的东西绕着落点走圈(半径3米，1.5米/秒)。
	const float angle = testTime * 0.5f;
	const FVector2D walker = testOrigin + (testForward * FMath::Cos(angle) + right * FMath::Sin(angle)) * 300.0;
	const FVector2D heading = right * FMath::Cos(angle) - testForward * FMath::Sin(angle);
	AddMotion(walker, FMath::RadiansToDegrees(FMath::Atan2(heading.Y, heading.X)), 22.f, 16.f, 150.f);
	// 一条小艇那么大的东西在后面横着开过去(8米/秒，开4秒，吃水30厘米)。
	if (testTime > 2.f && testTime < 6.f) {
		const FVector2D boat = testOrigin + testForward * 900.0 + right * (-1600.0 + (testTime - 2.f) * 800.0);
		AddMotion(boat, FMath::RadiansToDegrees(FMath::Atan2(right.Y, right.X)), 320.f, 110.f, 800.f, 30.f);
	}
}

void UForeverRippleFrameworkComponent::LogInfo() const {
	const UWorld* world = GetWorld();
	const double now = world ? world->GetTimeSeconds() : 0.0;
	FString windows;
	for (int32 level = 0; level < levels.Num(); level++) {
		int32 blocks = 0;
		for (const bool active : levels[level].blockActive) blocks += active ? 1 : 0;
		windows += FString::Printf(TEXT(" L%d %.0f cm, %d of %d blocks running, at (%.0f, %.0f)"), level, GetWorldSize(level), blocks, kGrid * kGrid,
			levels[level].windowCenter.X, levels[level].windowCenter.Y);
	}
	UE_LOG(LogTemp, Display, TEXT("Ripple: %d levels of %d pixels,%s; last disturbance %.1f s ago, %d this frame, %lld in total"),
		levels.Num(), tilePixels, *windows, now - lastSourceTime, lastSourceCount, totalSources);
}

void UForeverRippleFrameworkComponent::DumpLevels(const FString& directory) {
	UTextureRenderTarget2D* target = stateTargets.IsValidIndex(current) ? stateTargets[current].Get() : nullptr;
	FTextureRenderTargetResource* resource = target ? target->GameThread_GetRenderTargetResource() : nullptr;
	TArray<FLinearColor> pixels;
	if (!resource || !resource->ReadLinearColorPixels(pixels, FReadSurfaceDataFlags(RCM_MinMax))) return;
	const int32 atlas = target->SizeX;
	for (int32 level = 0; level < levels.Num(); level++) {
		const FIntPoint origin = TileOrigin(level);
		float lowest = 0.f, highest = 0.f;
		double energy = 0.0;
		for (int32 y = 0; y < tilePixels; y++) {
			for (int32 x = 0; x < tilePixels; x++) {
				const FLinearColor& pixel = pixels[(origin.Y + y) * atlas + origin.X + x];
				lowest = FMath::Min(lowest, pixel.R);
				highest = FMath::Max(highest, pixel.R);
				energy += FMath::Abs(pixel.R);
			}
		}
		// 灰度=高度(按这一级的最大起伏拉满，至少按0.05厘米)。
		const float range = FMath::Max3(-lowest, highest, 0.05f);
		TArray<FColor> image;
		image.SetNumUninitialized(tilePixels * tilePixels);
		for (int32 y = 0; y < tilePixels; y++) {
			for (int32 x = 0; x < tilePixels; x++) {
				const FLinearColor& pixel = pixels[(origin.Y + y) * atlas + origin.X + x];
				const uint8 grey = (uint8)FMath::Clamp(FMath::RoundToInt32(127.5f + pixel.R / range * 127.5f), 0, 255);
				image[y * tilePixels + x] = FColor(grey, grey, grey, 255);
			}
		}
		TArray64<uint8> png;
		FImageUtils::PNGCompressImageArray(tilePixels, tilePixels, TArrayView64<const FColor>(image.GetData(), image.Num()), png);
		const FString file = directory / FString::Printf(TEXT("ripple_%d.png"), level);
		FFileHelper::SaveArrayToFile(png, *file);
		UE_LOG(LogTemp, Display, TEXT("Ripple: wrote %s (%d pixels over %.0f cm): height %.3f .. %.3f cm, mean |height| %.4f cm"),
			*file, tilePixels, GetWorldSize(level), lowest, highest, energy / (tilePixels * tilePixels));
	}
}

namespace {
	UForeverRippleFrameworkComponent* FindRippleFramework(UWorld* world) {
		if (!world) return nullptr;
		for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
			if (UForeverRippleFrameworkComponent* ripple = it->FindComponentByClass<UForeverRippleFrameworkComponent>()) return ripple;
		}
		return nullptr;
	}

	// Forever.RippleTest：镜头前的水面上砸一个圈，再放两个移动源，看波纹怎么传。
	FAutoConsoleCommandWithWorldAndArgs GRippleTestCommand(
		TEXT("Forever.RippleTest"),
		TEXT("Drop an impact and two moving sources on the water in front of the camera"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (UForeverRippleFrameworkComponent* ripple = FindRippleFramework(world)) ripple->RunTest();
		}));

	// Forever.RippleInfo：级数、窗口、是否在算。
	FAutoConsoleCommandWithWorldAndArgs GRippleInfoCommand(
		TEXT("Forever.RippleInfo"),
		TEXT("Log the state of the interactive water ripple simulation"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (const UForeverRippleFrameworkComponent* ripple = FindRippleFramework(world)) ripple->LogInfo();
		}));

	// Forever.RippleDump <目录>：把各级的状态存成PNG。
	FAutoConsoleCommandWithWorldAndArgs GRippleDumpCommand(
		TEXT("Forever.RippleDump"),
		TEXT("Write every ripple level as PNG: Forever.RippleDump <directory>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			UForeverRippleFrameworkComponent* ripple = FindRippleFramework(world);
			if (ripple && args.Num() >= 1) ripple->DumpLevels(args[0]);
		}));
}
