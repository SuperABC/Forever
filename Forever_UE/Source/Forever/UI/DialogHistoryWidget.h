#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include <string>
#include <vector>
#include "DialogHistoryWidget.generated.h"

class UButton;
class UEditableTextBox;
class UListView;
class UTextBlock;
class DialogHistory;
class Time;
class UDialogHistoryWidget;

// 对话历史列表里的一项(ListView的Item)：记录下标、前景组的展开状态。每条记录一个，面板缓存着复用，
// 搜索换结果时展开状态不丢。见DialogHistoryWidget.md。
UCLASS()
class FOREVER_API UDialogHistoryItem : public UObject
{
	GENERATED_BODY()

public:
	int32 index = -1;
	bool bExpanded = false;
	TWeakObjectPtr<UDialogHistoryWidget> panel;
};

// 对话历史面板(H键开关)：左右两栏(前景按组、背景按条)，各带一个实时搜索框，见DialogHistoryWidget.md。
UCLASS()
class FOREVER_API UDialogHistoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void TogglePanel();
	void OpenPanel();
	void ClosePanel();
	bool IsOpen() const { return GetVisibility() == ESlateVisibility::Visible; }

	// 条目控件取数据用：当前这局的对话历史(Core Story持有)，没有返回nullptr。
	DialogHistory* GetHistory() const;

	// 条目共用的显示格式：游戏时间"YYYY-MM-DD HH:mm"；来源种类id(citizen/vehicle/...)的中文名。
	static FString FormatTime(const Time& time);
	static FString SourceKindLabel(const std::string& kind);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// 两个搜索框和两个列表(ListView，Entry Widget Class分别填WBP_DialogHistoryGroup和WBP_DialogHistoryLine)。
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEditableTextBox> ForegroundSearchBox;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEditableTextBox> BackgroundSearchBox;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UListView> ForegroundList;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UListView> BackgroundList;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> CloseButton;
	// 一栏没有内容(还没记录/搜不到)时显示的文字。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ForegroundEmptyText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> BackgroundEmptyText;

	UFUNCTION() void HandleForegroundSearchChanged(const FText& text);
	UFUNCTION() void HandleBackgroundSearchChanged(const FText& text);
	UFUNCTION() void HandleCloseClicked();

private:
	// 按搜索框当前的文字重新搜索并刷新列表。
	void RefreshForeground();
	void RefreshBackground();
	// 按count补齐条目缓存(只增不减，读档换局时面板会重建)。
	void EnsureItems(TArray<TObjectPtr<UDialogHistoryItem>>& items, int32 count);
	bool IsSearchFocused() const;

	UPROPERTY() TArray<TObjectPtr<UDialogHistoryItem>> foregroundItems;
	UPROPERTY() TArray<TObjectPtr<UDialogHistoryItem>> backgroundItems;
	std::vector<int> searchResult;

	// 打开时暂停世界(全局时间膨胀置0)，关闭时还原。
	float previousDilation = 1.f;
};
