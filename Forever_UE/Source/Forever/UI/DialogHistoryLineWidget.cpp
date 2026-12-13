#include "UI/DialogHistoryLineWidget.h"

#include "UI/DialogHistoryWidget.h"

#include "Components/TextBlock.h"

#include "story/dialog_history.h"

void UDialogHistoryLineWidget::SetupGroupLine(const DialogHistoryLine& line) {
	bIsOptions = !line.options.empty();
	if (TimeText) TimeText->SetVisibility(ESlateVisibility::Collapsed);
	if (bIsOptions) {
		FString text;
		for (int32 i = 0; i < static_cast<int32>(line.options.size()); i++) {
			if (i > 0) text += TEXT("\n");
			text += i == line.chosen ? TEXT("▶ ") : TEXT("　 ");
			text += UTF8_TO_TCHAR(line.options[i].c_str());
		}
		if (SpeakerText) SpeakerText->SetText(FText::FromString(TEXT("选项")));
		if (ContentText) ContentText->SetText(FText::FromString(text));
		return;
	}
	if (SpeakerText) SpeakerText->SetText(FText::FromString(UTF8_TO_TCHAR(line.speaker.c_str())));
	if (ContentText) ContentText->SetText(FText::FromString(UTF8_TO_TCHAR(line.content.c_str())));
}

void UDialogHistoryLineWidget::NativeOnListItemObjectSet(UObject* ListItemObject) {
	bIsOptions = false;
	const UDialogHistoryItem* item = Cast<UDialogHistoryItem>(ListItemObject);
	const UDialogHistoryWidget* panel = item ? item->panel.Get() : nullptr;
	DialogHistory* history = panel ? panel->GetHistory() : nullptr;
	if (!history || item->index < 0 || item->index >= static_cast<int32>(history->GetBackground().size())) return;
	const DialogHistoryEntry& entry = history->GetBackground()[item->index];
	if (TimeText) {
		TimeText->SetVisibility(ESlateVisibility::HitTestInvisible);
		TimeText->SetText(FText::FromString(UDialogHistoryWidget::FormatTime(entry.time)));
	}
	if (SpeakerText) SpeakerText->SetText(FText::FromString(UTF8_TO_TCHAR(entry.speaker.c_str())));
	if (ContentText) ContentText->SetText(FText::FromString(UTF8_TO_TCHAR(entry.content.c_str())));
}
