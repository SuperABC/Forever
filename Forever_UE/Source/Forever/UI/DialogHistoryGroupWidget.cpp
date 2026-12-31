#include "UI/DialogHistoryGroupWidget.h"

#include "UI/DialogHistoryLineWidget.h"
#include "UI/DialogHistoryWidget.h"

#include "Components/Button.h"
#include "Components/ListViewBase.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

#include "story/dialog_history.h"

void UDialogHistoryGroupWidget::NativeConstruct() {
	Super::NativeConstruct();
	if (ExpandButton) ExpandButton->OnClicked.AddDynamic(this, &UDialogHistoryGroupWidget::HandleExpandClicked);
}

void UDialogHistoryGroupWidget::NativeOnListItemObjectSet(UObject* ListItemObject) {
	// ListView会把同一个条目控件反复派给不同的组：每次都按这一组的数据和展开状态重刷。
	item = Cast<UDialogHistoryItem>(ListItemObject);
	const UDialogHistoryWidget* panel = item ? item->panel.Get() : nullptr;
	DialogHistory* history = panel ? panel->GetHistory() : nullptr;
	if (!history || item->index < 0 || item->index >= static_cast<int32>(history->GetGroups().size())) return;
	const DialogHistoryGroup& group = history->GetGroups()[item->index];

	if (TimeText) TimeText->SetText(FText::FromString(UDialogHistoryWidget::FormatTime(group.time)));

	// 标题：option_dialog触发的显示"类型 名字：选项"，其他显示第一句"说话人：内容"(没有台词只有选项时显示选项)。
	FString title;
	if (!group.sourceName.empty()) {
		title = UDialogHistoryWidget::SourceKindLabel(group.sourceKind) + TEXT(" ") + UTF8_TO_TCHAR(group.sourceName.c_str());
		if (!group.option.empty()) title += FString(TEXT("：")) + UTF8_TO_TCHAR(group.option.c_str());
	}
	else {
		for (const DialogHistoryLine& line : group.lines) {
			if (!line.options.empty()) continue;
			title = line.speaker.empty() ? FString(UTF8_TO_TCHAR(line.content.c_str()))
				: FString(UTF8_TO_TCHAR(line.speaker.c_str())) + TEXT("：") + UTF8_TO_TCHAR(line.content.c_str());
			break;
		}
		if (title.IsEmpty() && !group.lines.empty()) {
			for (const std::string& option : group.lines.front().options) {
				if (!title.IsEmpty()) title += TEXT(" / ");
				title += UTF8_TO_TCHAR(option.c_str());
			}
		}
	}
	if (TitleText) TitleText->SetText(FText::FromString(title));
	RefreshLines();
}

void UDialogHistoryGroupWidget::HandleExpandClicked() {
	if (!item) return;
	item->bExpanded = !item->bExpanded;
	RefreshLines();
	// 条目高度变了：让ListView重新排版。
	if (UListViewBase* list = GetOwningListView()) list->RequestRefresh();
}

void UDialogHistoryGroupWidget::RefreshLines() {
	bExpanded = item && item->bExpanded;
	if (ArrowText) ArrowText->SetText(FText::FromString(bExpanded ? TEXT("▼") : TEXT("▶")));
	if (!LinesBox) return;
	if (!bExpanded) {
		LinesBox->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const UDialogHistoryWidget* panel = item->panel.Get();
	DialogHistory* history = panel ? panel->GetHistory() : nullptr;
	if (!history || item->index < 0 || item->index >= static_cast<int32>(history->GetGroups().size()) || !lineClass) {
		LinesBox->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const std::vector<DialogHistoryLine>& lines = history->GetGroups()[item->index].lines;

	// 复用已有的行控件，多的收起、不够的补建(只在展开的组里建，收起的组不占控件)。
	const int32 needed = static_cast<int32>(lines.size());
	while (LinesBox->GetChildrenCount() < needed) {
		UDialogHistoryLineWidget* row = CreateWidget<UDialogHistoryLineWidget>(this, lineClass);
		if (!row) break;
		LinesBox->AddChild(row);
	}
	for (int32 i = 0; i < LinesBox->GetChildrenCount(); i++) {
		UDialogHistoryLineWidget* row = Cast<UDialogHistoryLineWidget>(LinesBox->GetChildAt(i));
		if (!row) continue;
		if (i < needed) {
			row->SetupGroupLine(lines[i]);
			row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			row->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	LinesBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}
