#include "UI/DialogHistoryWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/CoreGuard.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Input/ForeverKeyBindingSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/ListView.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/ForeverTimeDilationSubsystem.h"
#include "Framework/ForeverUISubsystem.h"

#include "story/story.h"
#include "story/dialog_history.h"

void UDialogHistoryWidget::NativeConstruct() {
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);
	SetIsFocusable(true);

	if (ForegroundSearchBox) ForegroundSearchBox->OnTextChanged.AddDynamic(this, &UDialogHistoryWidget::HandleForegroundSearchChanged);
	if (BackgroundSearchBox) BackgroundSearchBox->OnTextChanged.AddDynamic(this, &UDialogHistoryWidget::HandleBackgroundSearchChanged);
	if (CloseButton) CloseButton->OnClicked.AddDynamic(this, &UDialogHistoryWidget::HandleCloseClicked);
}

FReply UDialogHistoryWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	// 搜索框在打字时，H 等字母键不能触发切换关闭；Esc仍然由栈统一处理。
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleKeyDown(this, InKeyEvent.GetKey(), !IsSearchFocused())) return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

bool UDialogHistoryWidget::IsSearchFocused() const {
	auto focused = [](const UWidget* widget) { return widget && (widget->HasKeyboardFocus() || widget->HasFocusedDescendants()); };
	return focused(ForegroundSearchBox) || focused(BackgroundSearchBox);
}

DialogHistory* UDialogHistoryWidget::GetHistory() const {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Story* story = framework ? framework->GetStory() : nullptr;
	return story ? &story->GetDialogHistory() : nullptr;
}

FString UDialogHistoryWidget::FormatTime(const Time& time) {
	if (!time.IsValid()) return FString();
	return UTF8_TO_TCHAR(time.Format("YYYY-MM-DD HH:mm").c_str());
}

FString UDialogHistoryWidget::SourceKindLabel(const std::string& kind) {
	if (kind == "citizen") return TEXT("市民");
	if (kind == "vehicle") return TEXT("载具");
	if (kind == "door") return TEXT("门");
	if (kind == "elevator_cabin") return TEXT("电梯");
	if (kind == "elevator_front") return TEXT("电梯门口");
	if (kind == "asset") return TEXT("物品");
	return FString();
}

void UDialogHistoryWidget::TogglePanel() {
	CORE_BOUNDARY_GUARD_BEGIN("UDialogHistoryWidget::TogglePanel")
	if (IsOpen()) ClosePanel();
	else OpenPanel();
	CORE_BOUNDARY_GUARD_END
}

void UDialogHistoryWidget::OpenPanel() {
	CORE_BOUNDARY_GUARD_BEGIN("UDialogHistoryWidget::OpenPanel")
	if (IsOpen()) return;
	UForeverUISubsystem* ui = UForeverUISubsystem::Get(this);
	if (ui && !ui->CanOpen(this)) return;

	SetVisibility(ESlateVisibility::Visible);
	if (ui) {
		ui->PushPanel(this, EForeverUIInputMode::UIOnly, FForeverTimeReason::DialogHistory);
		ui->BindPanelKeys(this, FName(TEXT("ToggleDialogHistory")), NAME_None, NAME_None, true, [this]() { ClosePanel(); });
	}

	// 上次关掉以后新记的对话：按两个搜索框现在的文字重新搜一遍，滚到最新。
	RefreshForeground();
	RefreshBackground();
	if (ForegroundList) ForegroundList->ScrollToBottom();
	if (BackgroundList) BackgroundList->ScrollToBottom();
	CORE_BOUNDARY_GUARD_END
}

void UDialogHistoryWidget::ClosePanel() {
	if (!IsOpen()) return;

	SetVisibility(ESlateVisibility::Collapsed);
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);
}

void UDialogHistoryWidget::HandleCloseClicked() {
	ClosePanel();
}

void UDialogHistoryWidget::HandleForegroundSearchChanged(const FText& text) {
	CORE_BOUNDARY_GUARD_BEGIN("UDialogHistoryWidget::HandleForegroundSearchChanged")
	RefreshForeground();
	CORE_BOUNDARY_GUARD_END
}

void UDialogHistoryWidget::HandleBackgroundSearchChanged(const FText& text) {
	CORE_BOUNDARY_GUARD_BEGIN("UDialogHistoryWidget::HandleBackgroundSearchChanged")
	RefreshBackground();
	CORE_BOUNDARY_GUARD_END
}

void UDialogHistoryWidget::EnsureItems(TArray<TObjectPtr<UDialogHistoryItem>>& items, int32 count) {
	while (items.Num() < count) {
		UDialogHistoryItem* item = NewObject<UDialogHistoryItem>(this);
		item->index = items.Num();
		item->panel = this;
		items.Add(item);
	}
}

void UDialogHistoryWidget::RefreshForeground() {
	if (!ForegroundList) return;
	DialogHistory* history = GetHistory();
	TArray<UObject*> shown;
	if (history) {
		const FString query = ForegroundSearchBox ? ForegroundSearchBox->GetText().ToString() : FString();
		history->SearchGroups(TCHAR_TO_UTF8(*query), searchResult);
		EnsureItems(foregroundItems, static_cast<int32>(history->GetGroups().size()));
		shown.Reserve(static_cast<int32>(searchResult.size()));
		for (int index : searchResult) {
			if (foregroundItems.IsValidIndex(index)) shown.Add(foregroundItems[index]);
		}
	}
	ForegroundList->SetListItems(shown);
	if (ForegroundEmptyText) ForegroundEmptyText->SetVisibility(shown.Num() == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UDialogHistoryWidget::RefreshBackground() {
	if (!BackgroundList) return;
	DialogHistory* history = GetHistory();
	TArray<UObject*> shown;
	if (history) {
		const FString query = BackgroundSearchBox ? BackgroundSearchBox->GetText().ToString() : FString();
		history->SearchBackground(TCHAR_TO_UTF8(*query), searchResult);
		EnsureItems(backgroundItems, static_cast<int32>(history->GetBackground().size()));
		shown.Reserve(static_cast<int32>(searchResult.size()));
		for (int index : searchResult) {
			if (backgroundItems.IsValidIndex(index)) shown.Add(backgroundItems[index]);
		}
	}
	BackgroundList->SetListItems(shown);
	if (BackgroundEmptyText) BackgroundEmptyText->SetVisibility(shown.Num() == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
