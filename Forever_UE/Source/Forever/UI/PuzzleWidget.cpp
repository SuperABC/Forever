#include "UI/PuzzleWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Framework/CoreGuard.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#include "UI/CanvasInputTranslation.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "common/implement.h"
#include "common/registry.h"
#include "common/error.h"
#include "story/event.h"

#undef UpdateResource


using namespace std;

// 现场构造一个RequestImplement供PuzzleMod::Init/Loop向Core查询(比如wxdj查招式数据文件路径)——
// 很轻量(7个裸指针+一个JsonValue缓存)，不用持久持有；做法和UPhoneWidget::NativeTick一致。
// 找不到AForeverFrameworkActor(理论上不会发生)时对应域指针传nullptr，RequestImplement::Post
// 自己会处理成查询失败。
static RequestImplement MakeRequest(UWorld* world) {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
	return RequestImplement(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		framework ? framework->GetStory() : nullptr,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
}

void UPuzzleWidget::NativeConstruct() {
	Super::NativeConstruct();
	CORE_GUARD_BEGIN("UPuzzleWidget::NativeConstruct")
	SetVisibility(ESlateVisibility::Collapsed);

	// NativeSupportsKeyboardFocus默认返回bIsFocusable(false)，树里只有展示用的Image，不打开的话
	// SetKeyboardFocus会静默失败，键盘没反应。
	SetIsFocusable(true);
	CORE_GUARD_END
}

void UPuzzleWidget::AbortPuzzle() {
	CORE_GUARD_BEGIN("UPuzzleWidget::AbortPuzzle")
	if (!puzzle) return;
	delete puzzle;
	puzzle = nullptr;
	SetVisibility(ESlateVisibility::Collapsed);
	CORE_GUARD_END
}

void UPuzzleWidget::CancelPuzzle() {
	CORE_GUARD_BEGIN("UPuzzleWidget::CancelPuzzle")
	if (!puzzle) return;
	AbortPuzzle();
	AForeverPlayerController::RestoreGameInputOf(GetOwningPlayer());
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), previousDilation);
	CORE_GUARD_END
}

void UPuzzleWidget::NativeDestruct() {
	CORE_GUARD_ALWAYS_BEGIN("UPuzzleWidget::NativeDestruct")
	AbortPuzzle();
	CORE_GUARD_END
	Super::NativeDestruct();
}

void UPuzzleWidget::StartPuzzle(const FString& puzzleId, const FString& param) {
	CORE_GUARD_BEGIN("UPuzzleWidget::StartPuzzle")
	// 先创建新的这局：puzzle id没注册/没在config"puzzle_mods"里启用时Puzzle构造会抛数据错误(DataException)，
	// 只跳过这一次start_puzzle——打日志、不执行，正在进行的上一局(如果有)原样保留。mod错误和内部错误不在这里接。
	Puzzle* created = nullptr;
	ErrorReport createReport;
	if (!GuardData([&]() { created = new Puzzle(&Registry::Get().GetPuzzleFactory(), string(TCHAR_TO_UTF8(*puzzleId))); }, createReport)) {
		UE_LOG(LogTemp, Warning, TEXT("start_puzzle: puzzle \"%s\" 没有注册或没有在 config 的 puzzle_mods 里启用，已忽略：%s"),
			*puzzleId, UTF8_TO_TCHAR(createReport.ToLine().c_str()));
		return;
	}

	// 重复启动时世界已经被上一局暂停了，不能把暂停后的值当成"之前的值"。
	const bool alreadyPaused = puzzle != nullptr;
	if (puzzle) {
		delete puzzle;
		puzzle = nullptr;
	}

	// DisplayImage铺满整个屏幕，画布尺寸必须跟屏幕真实分辨率一致，不然贴图时就会被拉伸/
	// 压扁变形——GetViewportSize查的是真实像素分辨率(不受UMG的DPI缩放影响，跟UMG自己那种
	// "Slate单位"的GetViewportSize不是一回事)。
	FIntPoint canvasSize = GetViewportSize(kFallbackCanvasWidth, kFallbackCanvasHeight);
	canvas.Init(canvasSize.X, canvasSize.Y);
	puzzle = created;
	puzzle->SetParam(string(TCHAR_TO_UTF8(*param))); // 必须在Init之前，让Init里就能用上
	RequestImplement request = MakeRequest(GetWorld());
	puzzle->Init(&canvas, &request);

	SetVisibility(ESlateVisibility::Visible);

	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = true;
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(playerController, this, EMouseLockMode::DoNotLock, false);
		// SetInputMode_UIOnlyEx内部也会尝试把焦点给到WidgetToFocus，这里再显式抢一次
		// 双重保险——现在SetIsFocusable(true)已经在NativeConstruct里打开，这一步能成功拿到
		// 焦点。
		SetKeyboardFocus();
	}

	// 冻结城市模拟，跟UForeverBuildingFrameworkComponent::RequestFreezeUntilLodSettled同一个
	// 手法。UMG的NativeTick走Slate自己的每帧真实时间(FApp::GetDeltaTime)，不经过
	// AWorldSettings::TimeDilation缩放，所以世界归零之后这里的puzzle->Loop还是能按正常速度
	// 跑，只是场景里的Actor/AI/物理(包括AForeverFrameworkActor::Tick驱动的城市模拟)会停住。
	if (!alreadyPaused) previousDilation = UGameplayStatics::GetGlobalTimeDilation(GetWorld());
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 0.f);
	CORE_GUARD_END
}

void UPuzzleWidget::EndPuzzle(const JsonValue& result) {
	CORE_GUARD_BEGIN("UPuzzleWidget::EndPuzzle")
	// 结果json归mod实例所有，delete puzzle之前先展平进事件。root不是object时事件里没有任何字段。
	PuzzleResultEvent resultEvent;
	if (!resultEvent.SetFromJson(result)) {
		UE_LOG(LogTemp, Warning, TEXT("Puzzle result root is not an object, result fields ignored."));
	}

	delete puzzle;
	puzzle = nullptr;

	SetVisibility(ESlateVisibility::Collapsed);

	AForeverPlayerController::RestoreGameInputOf(GetOwningPlayer());

	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), previousDilation);

	// 告诉启动这局小游戏的脚本：结束了(puzzle_result)。
	if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		if (UForeverStoryFrameworkComponent* story = framework->GetStoryFramework()) story->NotifyPuzzleFinished(resultEvent);
	}
	CORE_GUARD_END
}

void UPuzzleWidget::NativeTick(const FGeometry& MyGeometry, float DeltaTime) {
	Super::NativeTick(MyGeometry, DeltaTime);
	CORE_GUARD_BEGIN("UPuzzleWidget::NativeTick")

	if (!puzzle) return;

	// 每帧比对一次真实视口分辨率——用户拖动窗口/切换分辨率时会在这里被发现，canvas.Resize
	// 内部会在尺寸真的变了的情况下才重新分配缓冲区并调用PuzzleMod注册的ResizeFunc(如果有)，
	// 让它有机会重新计算依赖画布尺寸的内部布局(比如TetrisPuzzle的格子大小/棋盘偏移)。
	FIntPoint viewportSize = GetViewportSize(canvas.GetWidth(), canvas.GetHeight());
	canvas.Resize(viewportSize.X, viewportSize.Y);

	RequestImplement request = MakeRequest(GetWorld());
	JsonValue* result = puzzle->Loop(&canvas, FMath::RoundToInt(DeltaTime * 1000.f), &request);
	BlitCanvasToImage();

	if (result) {
		EndPuzzle(*result);
	}
	CORE_GUARD_END
}

void UPuzzleWidget::BlitCanvasToImage() {
	CORE_GUARD_BEGIN("UPuzzleWidget::BlitCanvasToImage")
	int width = canvas.GetWidth(), height = canvas.GetHeight();
	if (width <= 0 || height <= 0) return;

	if (!texture || texture->GetSizeX() != width || texture->GetSizeY() != height) {
		texture = UTexture2D::CreateTransient(width, height);
		if (!texture) return;
		texture->UpdateResource();
	}

	// 按行距逐行上传(同UMapWidget::BlitCanvasToImage)：改BulkData再UpdateResource会把像素按小块打乱，颜色交界处出现细条。
	// 数据和区域交给渲染线程，用完在回调里释放。
	const int32 bytes = canvas.GetDataSize();
	uint8* data = new uint8[bytes];
	FMemory::Memcpy(data, canvas.GetData(), bytes);
	FUpdateTextureRegion2D* region = new FUpdateTextureRegion2D(0, 0, 0, 0, width, height);
	texture->UpdateTextureRegions(0, 1, region, width * 4, 4, data, [](uint8* srcData, const FUpdateTextureRegion2D* regions) {
		delete[] srcData;
		delete regions;
	});
	if (DisplayImage) DisplayImage->SetBrushFromTexture(texture, true);
	CORE_GUARD_END
}

FReply UPuzzleWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	int32 code = CanvasInputTranslation::TranslateKey(InKeyEvent.GetKey());
	if (code != 0) canvas.PushKey(code);
	return FReply::Handled();
}

FReply UPuzzleWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	int32 code = CanvasInputTranslation::TranslateKey(InKeyEvent.GetKey());
	if (code != 0) canvas.PushKey(code | KEY_RELEASED_FLAG);
	return FReply::Handled();
}

// 鼠标事件的Slate本地坐标(受DPI缩放影响，范围是控件的Slate尺寸)换算成画布像素坐标——画布
// 尺寸是视口真实像素，两者只要DPI缩放不是1就不相等，不换算会以左上角为原点按比例错位。
void UPuzzleWidget::UpdateMousePos(const FGeometry& geometry, const FPointerEvent& mouseEvent) {
	CORE_GUARD_BEGIN("UPuzzleWidget::UpdateMousePos")
	FVector2D localPos = geometry.AbsoluteToLocal(mouseEvent.GetScreenSpacePosition());
	FVector2D localSize = geometry.GetLocalSize();
	if (localSize.X > 0 && localSize.Y > 0) {
		localPos.X *= canvas.GetWidth() / localSize.X;
		localPos.Y *= canvas.GetHeight() / localSize.Y;
	}
	canvas.SetMousePos(FMath::RoundToInt(localPos.X), FMath::RoundToInt(localPos.Y));
	CORE_GUARD_END
}

FReply UPuzzleWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	UpdateMousePos(InGeometry, InMouseEvent);
	return FReply::Handled();
}

FReply UPuzzleWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	int32 button = CanvasInputTranslation::TranslateMouseButton(InMouseEvent.GetEffectingButton());
	UpdateMousePos(InGeometry, InMouseEvent); // 按键事件自带位置，不依赖之前有没有移动过
	if (button >= 0) canvas.PushMouseButton(button, true);
	return FReply::Handled();
}

FReply UPuzzleWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	int32 button = CanvasInputTranslation::TranslateMouseButton(InMouseEvent.GetEffectingButton());
	UpdateMousePos(InGeometry, InMouseEvent); // 按键事件自带位置，不依赖之前有没有移动过
	if (button >= 0) canvas.PushMouseButton(button, false);
	return FReply::Handled();
}

FReply UPuzzleWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	// 滚轮事件自带当前位置，先同步一次，免得小游戏取滚轮时用的是过期的鼠标位置。
	UpdateMousePos(InGeometry, InMouseEvent);
	// GetWheelDelta()一格通常是+-1.0，转成整数刻度(向上为正)交给Canvas累加，小游戏每帧取走。
	canvas.PushMouseWheel(FMath::RoundToInt(InMouseEvent.GetWheelDelta()));
	return FReply::Handled();
}

FIntPoint UPuzzleWidget::GetViewportSize(int32 fallbackWidth, int32 fallbackHeight) {
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) {
		FIntPoint viewportSize = GEngine->GameViewport->Viewport->GetSizeXY();
		if (viewportSize.X > 0 && viewportSize.Y > 0) return viewportSize;
	}
	return FIntPoint(fallbackWidth, fallbackHeight);
}
