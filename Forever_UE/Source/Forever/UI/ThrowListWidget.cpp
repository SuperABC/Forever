#include "UI/ThrowListWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Input/ForeverKeyBindingSubsystem.h"
#include "Player/ForeverCharacter.h"
#include "Player/ForeverThrowableComponent.h"
#include "UI/ThrowListButtonWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/ForeverTimeDilationSubsystem.h"
#include "Framework/ForeverUISubsystem.h"

namespace {
	// 打开列表期间的世界时间缩放。
	constexpr float kSlowDilation = 0.1f;
	// 点击按钮后最多等多久3键的松开(真实秒)，见NativeTick。
	constexpr double kMaxAwaitReleaseSeconds = 10.0;
}

void UThrowListWidget::NativeConstruct() {
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);
	SetIsFocusable(true);
}

bool UThrowListWidget::Open(const TArray<FThrowListItem>& items, const FString& activeType) {
	if (IsOpen()) return true;
	// 世界已经被别的系统停住时不打开：否则关闭时会把它们的冻结意外解除。
	UForeverUISubsystem* ui = UForeverUISubsystem::Get(this);
	FForeverUIOpenPolicy policy;
	policy.bBlockWhenPaused = true;
	if (ui && !ui->CanOpen(this, policy)) return false;
	if (!ListContainer || !buttonClass) {
		UE_LOG(LogTemp, Warning, TEXT("UThrowListWidget: ListContainer或buttonClass未设置，无法打开列表。"));
		return false;
	}

	ListContainer->ClearChildren();
	if (EmptyText) EmptyText->SetVisibility(items.Num() == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	UThrowListButtonWidget* activeRow = nullptr;
	for (const FThrowListItem& item : items) {
		UThrowListButtonWidget* row = CreateWidget<UThrowListButtonWidget>(this, buttonClass);
		if (!row) continue;
		const bool bActive = item.type == activeType;
		row->onSelected.BindUObject(this, &UThrowListWidget::Select);
		row->Setup(item.type, item.display, item.count, bActive);
		if (UScrollBoxSlot* slot = Cast<UScrollBoxSlot>(ListContainer->AddChild(row))) {
			slot->SetPadding(FMargin(0.f, rowVerticalPadding, 0.f, rowVerticalPadding));
		}
		if (bActive) activeRow = row;
	}
	// 行很多时让当前激活的那一行滚动到可见位置。
	if (activeRow) ListContainer->ScrollWidgetIntoView(activeRow, false);

	UForeverTimeDilationSubsystem::SetSlowMotion(this, FForeverTimeReason::ThrowList, kSlowDilation);
	bOpen = true;
	SetRenderOpacity(1.f);
	SetVisibility(ESlateVisibility::Visible);
	if (ui) {
		ui->PushPanel(this, EForeverUIInputMode::UIOnly, NAME_None, nullptr, 15);
		ui->BindPanelKeys(this, NAME_None, NAME_None, FName(TEXT("ThrowItem")), true, [this]() { Close(); });
	}
	return true;
}

void UThrowListWidget::RestoreTimeDilation() {
	if (!bOpen) return;
	bOpen = false;

	// 只撤掉自己的慢放；别的系统的暂停/慢放(比如谜题冻结了世界)不受影响。
	UForeverTimeDilationSubsystem::SetSlowMotion(this, FForeverTimeReason::ThrowList, 1.f);
}

void UThrowListWidget::Close() {
	if (!IsOpen()) return;
	RestoreTimeDilation();
	bAwaitingRelease = false;
	SetRenderOpacity(1.f);
	SetVisibility(ESlateVisibility::Collapsed);
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);
}

void UThrowListWidget::Select(const FString& type) {
	if (AForeverCharacter* character = Cast<AForeverCharacter>(GetOwningPlayerPawn())) {
		if (UForeverThrowableComponent* throwable = character->GetThrowableComponent()) {
			throwable->ActivateByType(type);
		}
	}

	// 列表看不见了、世界恢复正常速度，但输入仍留在UI Only，等3键真正松开再切回游戏，见头文件说明。
	// 不能设成Collapsed：Collapsed的控件拿不到键盘焦点。透明度0+HitTestInvisible既看不见也点不到，
	// 焦点还在。
	RestoreTimeDilation();
	bAwaitingRelease = true;
	awaitStartRealTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	SetRenderOpacity(0.f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->Refresh();
}

void UThrowListWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime) {
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleInputReleasedByMouseState(this)) return;
	}
	// 保险：万一一直收不到3键的松开(焦点丢了之类)，等太久就强行切回游戏，免得玩家卡在UI Only里。
	if (bAwaitingRelease && GetWorld() && GetWorld()->GetRealTimeSeconds() - awaitStartRealTime > kMaxAwaitReleaseSeconds) {
		Close();
	}
}

FReply UThrowListWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleInputReleased(this, InKeyEvent.GetKey())) return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape) {
		// UI子系统没有时(例如单独测试控件)也保留Esc这个兜底出口。
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}
