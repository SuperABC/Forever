#include "UI/DialogHistoryWidget.h"

#include "Framework/ForeverFrameworkActor.h"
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
	const FKey key = InKeyEvent.GetKey();
	if (key == EKeys::Escape) {
		ClosePanel();
		return FReply::Handled();
	}
	// 开关键(默认H)也能关；搜索框在打字时不算(字母键没被输入框吃掉会冒泡到这里，输入h不能把面板关了)。
	FKey toggleKey = EKeys::H;
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverKeyBindingSubsystem* keyBindings = gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>()) {
			toggleKey = keyBindings->GetKey(TEXT("ToggleDialogHistory"));
		}
	}
	if (key == toggleKey && !IsSearchFocused()) {
		ClosePanel();
		return FReply::Handled();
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
	if (IsOpen()) ClosePanel();
	else OpenPanel();
}

void UDialogHistoryWidget::OpenPanel() {
	if (IsOpen()) return;

	SetVisibility(ESlateVisibility::Visible);
	previousDilation = UGameplayStatics::GetGlobalTimeDilation(this);
	UGameplayStatics::SetGlobalTimeDilation(this, 0.f);
	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = true;
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(playerController, this, EMouseLockMode::DoNotLock, false);
		SetKeyboardFocus();
	}

	// 上次关掉以后新记的对话：按两个搜索框现在的文字重新搜一遍，滚到最新。
	RefreshForeground();
	RefreshBackground();
	if (ForegroundList) ForegroundList->ScrollToBottom();
	if (BackgroundList) BackgroundList->ScrollToBottom();
}

void UDialogHistoryWidget::ClosePanel() {
	if (!IsOpen()) return;

	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGlobalTimeDilation(this, previousDilation);
	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = false;
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(playerController);
		UWidgetBlueprintLibrary::SetFocusToGameViewport();
	}
	// 关面板时前台对话还在(理论上开着面板时进不来对话，保险起见)：把焦点还给对话。
	UForeverStoryFrameworkComponent::ReclaimDialogFocus(this);
}

void UDialogHistoryWidget::HandleCloseClicked() {
	ClosePanel();
}

void UDialogHistoryWidget::HandleForegroundSearchChanged(const FText& text) {
	RefreshForeground();
}

void UDialogHistoryWidget::HandleBackgroundSearchChanged(const FText& text) {
	RefreshBackground();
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
