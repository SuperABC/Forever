#include "UI/PhoneWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Framework/CoreGuard.h"

#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#include "UI/CanvasInputTranslation.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverUISubsystem.h"
#include "common/implement.h"

#undef UpdateResource


void UPhoneWidget::NativeConstruct() {
	Super::NativeConstruct();
	CORE_GUARD_BEGIN("UPhoneWidget::NativeConstruct")
	SetVisibility(ESlateVisibility::Collapsed);

	// 跟PuzzleWidget同样的理由(见PuzzleWidget.cpp里NativeConstruct的说明)：树里只有一张
	// 纯展示用的Image，没有任何天生可获得焦点的子控件，不打开这个开关键盘会完全没反应。
	SetIsFocusable(true);
	CORE_GUARD_END
}

void UPhoneWidget::NativeDestruct() {
	CORE_GUARD_ALWAYS_BEGIN("UPhoneWidget::NativeDestruct")
	Shutdown();

	CORE_GUARD_END
	Super::NativeDestruct();
}

void UPhoneWidget::Shutdown() {
	CORE_GUARD_ALWAYS_BEGIN("UPhoneWidget::Shutdown")
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);
	SetVisibility(ESlateVisibility::Collapsed);
	for (bool& pressed : pressedInside) pressed = false;
	delete phone;
	phone = nullptr;
	CORE_GUARD_END
}

void UPhoneWidget::TogglePhone() {
	CORE_GUARD_BEGIN("UPhoneWidget::TogglePhone")
	if (GetVisibility() == ESlateVisibility::Visible) ClosePhone();
	else OpenPhone();
	CORE_GUARD_END
}

FIntPoint UPhoneWidget::ComputeCanvasSize() const {
	if (DisplayImage) {
		FVector2D absoluteSize = DisplayImage->GetCachedGeometry().GetAbsoluteSize();
		if (absoluteSize.X > 0.f && absoluteSize.Y > 0.f) {
			return FIntPoint(FMath::RoundToInt(absoluteSize.X), FMath::RoundToInt(absoluteSize.Y));
		}
	}
	return FIntPoint(kFallbackPhoneWidth, kFallbackPhoneHeight);
}

void UPhoneWidget::OpenPhone() {
	CORE_GUARD_BEGIN("UPhoneWidget::OpenPhone")
	UForeverUISubsystem* ui = UForeverUISubsystem::Get(this);
	if (ui && !ui->CanOpen(this)) return;
	if (!phone) {
		FIntPoint size = ComputeCanvasSize();
		CanvasInit(canvas, size.X, size.Y);
		phone = new Phone();
		phone->Init(size.X, size.Y);
	}

	SetVisibility(ESlateVisibility::Visible);
	if (ui) {
		ui->PushPanel(this, EForeverUIInputMode::UIOnly);
		ui->BindPanelKeys(this, FName(TEXT("TogglePhone")), NAME_None, NAME_None, true, [this]() { ClosePhone(); });
	}
	CORE_GUARD_END
}

void UPhoneWidget::ClosePhone() {
	CORE_GUARD_BEGIN("UPhoneWidget::ClosePhone")
	SetVisibility(ESlateVisibility::Collapsed);
	for (bool& pressed : pressedInside) pressed = false; // 关着收不到抬起，下次打开不能凭空发一个

	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);

	// 不delete phone/canvas——手机要跨越开关手机保持多任务状态(桌面/正在跑的App/最近任务列表)，
	// 只有一局结束(EndPlay显式Shutdown)或Widget自己销毁(NativeDestruct)时才真正释放，见类注释第1点。
	CORE_GUARD_END
}

void UPhoneWidget::NativeTick(const FGeometry& MyGeometry, float DeltaTime) {
	Super::NativeTick(MyGeometry, DeltaTime);
	CORE_GUARD_BEGIN("UPhoneWidget::NativeTick")

	if (!phone || GetVisibility() != ESlateVisibility::Visible) return;

	// 每帧比对一次DisplayImage的真实屏幕像素尺寸——跟PuzzleWidget一样的resize检测手法，
	// 只是这次比对的是子控件的footprint而不是整个视口。canvas.Resize内部只在尺寸真的变了时
	// 才重新分配缓冲区；phone->Resize同步重算布局(网格/工具栏等按比例的位置)，不重置状态。
	FIntPoint size = ComputeCanvasSize();
	if (size.X != canvas.GetWidth() || size.Y != canvas.GetHeight()) {
		CanvasResize(canvas, size.X, size.Y);
		phone->Resize(size.X, size.Y);
	}

	// 现场构造一个RequestImplement给Phone主屏查"game time"用——很轻量(7个裸指针+一个JsonValue
	// 缓存)，不用持久持有。找不到AForeverFrameworkActor(理论上不会发生)时对应域指针传
	// nullptr，RequestImplement::Post自己会处理成查询失败，Phone::RenderHome那边已经做了
	// result["result"]=="success"的判断。
	AForeverFrameworkActor* framework = FindFramework();
	RequestImplement request(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		framework ? framework->GetStory() : nullptr,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);

	int result = phone->Loop(&canvas, FMath::RoundToInt(DeltaTime * 1000.f), &request);
	BlitCanvasToImage();

	if (result != 0) ClosePhone();
	CORE_GUARD_END
}

void UPhoneWidget::BlitCanvasToImage() {
	CORE_GUARD_BEGIN("UPhoneWidget::BlitCanvasToImage")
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

FReply UPhoneWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleKeyDown(this, InKeyEvent.GetKey())) return FReply::Handled();
	}
	int32 code = CanvasInputTranslation::TranslateKey(InKeyEvent.GetKey());
	if (code != 0) canvas.PushKey(code);
	return FReply::Handled();
}

FReply UPhoneWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	int32 code = CanvasInputTranslation::TranslateKey(InKeyEvent.GetKey());
	if (code != 0) canvas.PushKey(code | KEY_RELEASED_FLAG);
	return FReply::Handled();
}

bool UPhoneWidget::UpdateMousePos(const FPointerEvent& mouseEvent) {
	// 不能用InGeometry：DisplayImage是手机形状、在Widget里有偏移。要用DisplayImage自己的CachedGeometry做AbsoluteToLocal，
	// 再按LocalSize/AbsoluteSize(DPI缩放)换算成画布像素坐标，和ComputeCanvasSize()同一基准，否则点击位置差一个固定比例。
	if (!DisplayImage) return false;
	FGeometry displayGeometry = DisplayImage->GetCachedGeometry();
	FVector2D localPos = displayGeometry.AbsoluteToLocal(mouseEvent.GetScreenSpacePosition());
	FVector2D localSize = displayGeometry.GetLocalSize();
	FVector2D absoluteSize = displayGeometry.GetAbsoluteSize();

	float canvasX = localPos.X, canvasY = localPos.Y;
	if (localSize.X > 0.f && localSize.Y > 0.f) {
		canvasX = localPos.X * (absoluteSize.X / localSize.X);
		canvasY = localPos.Y * (absoluteSize.Y / localSize.Y);
	}
	const int32 x = FMath::RoundToInt(canvasX), y = FMath::RoundToInt(canvasY);
	canvas.SetMousePos(x, y); // 位置照常更新(画布内按下后拖出去，App的拖动还要跟着走)
	return x >= 0 && y >= 0 && x < canvas.GetWidth() && y < canvas.GetHeight();
}

FReply UPhoneWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	UpdateMousePos(InMouseEvent);
	return FReply::Handled();
}

FReply UPhoneWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	int32 button = CanvasInputTranslation::TranslateMouseButton(InMouseEvent.GetEffectingButton());
	if (button < 0 || button > 2) return FReply::Handled();
	// 按键事件自带位置，不依赖之前的MouseMove。画布外按下：什么都不发(以前会带着画布外的坐标发进去，
	// Phone把y超出画布的点当成底部导航栏、App把它夹到边上的控件上)。
	pressedInside[button] = UpdateMousePos(InMouseEvent);
	if (pressedInside[button]) canvas.PushMouseButton(button, true);
	return FReply::Handled();
}

void UPhoneWidget::TickHidden(float deltaSeconds) {
	CORE_GUARD_BEGIN("UPhoneWidget::TickHidden")
	if (!phone || GetVisibility() == ESlateVisibility::Visible) return;
	AForeverFrameworkActor* framework = FindFramework();
	RequestImplement request(
		framework ? framework->GetMap() : nullptr,
		framework ? framework->GetPopulace() : nullptr,
		framework ? framework->GetSociety() : nullptr,
		framework ? framework->GetStory() : nullptr,
		framework ? framework->GetIndustry() : nullptr,
		framework ? framework->GetTraffic() : nullptr,
		framework ? framework->GetPlayer() : nullptr);
	phone->LoopHidden(FMath::RoundToInt(deltaSeconds * 1000.f), &request);
	CORE_GUARD_END
}

AForeverFrameworkActor* UPhoneWidget::FindFramework() const {
	return Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
}

FReply UPhoneWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (UpdateMousePos(InMouseEvent)) canvas.PushMouseWheel(FMath::RoundToInt(InMouseEvent.GetWheelDelta()));
	return FReply::Handled();
}

FReply UPhoneWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	int32 button = CanvasInputTranslation::TranslateMouseButton(InMouseEvent.GetEffectingButton());
	if (button < 0 || button > 2) return FReply::Handled();
	UpdateMousePos(InMouseEvent);
	// 只给在画布内按下的键发抬起(拖到画布外松开也发)；画布外按下的那次没发过按下，抬起也不发。
	if (pressedInside[button]) canvas.PushMouseButton(button, false);
	pressedInside[button] = false;
	return FReply::Handled();
}
