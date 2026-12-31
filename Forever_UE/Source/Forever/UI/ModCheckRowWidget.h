#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ModCheckRowWidget.generated.h"

class UTextBlock;
class UCheckBox;
class UEditableTextBox;
class UButton;

// 一行=一个mod id的勾选框。被存在依赖(bLocked)且已勾选时整行变灰不能取消；被存在依赖但未勾选时文字标红；
// 只被消费依赖(bConsumed)且未勾选时文字标黄(提示，不锁定)。
// 切换时调ForeverConfigBridgeSubsystem::SetModEnabled，再调SetRowData传入的回调(拥有者UModPanelWidget刷新列表)做级联刷新。
UCLASS()
class FOREVER_API UModCheckRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// InDependents：被存在依赖时是谁在依赖它；InConsumers：被消费依赖时是哪些已启用mod消费它。
	// 鼠标悬停在这一行(含勾选框)上时用提示框列出来；两个都为空时不显示提示。
	void SetRowData(const FString& InDllPath, const FString& InConceptKey, const FString& InModId,
		bool bEnabled, bool bLocked, const TArray<FString>& InDependents,
		bool bConsumed, const TArray<FString>& InConsumers, TFunction<void()> InOnChanged);

	// 单选行（主线剧情列表用）：勾选=被选中，选中的那行勾选框禁用（不能取消，只能选别的来切换）；
	// 勾上未选中的行时调InOnSelect(modId)，由调用方改选并刷新整个列表。不经过Bridge::SetModEnabled。
	void SetSelectRowData(const FString& InModId, bool bSelected, TFunction<void(const FString&)> InOnSelect);

protected:
	virtual void NativeConstruct() override;

	UFUNCTION()
	void HandleCheckChanged(bool bIsChecked);

	// 依赖列表的悬停提示控件：深色背景+放大字号的文本。
	UWidget* BuildDependentsToolTip(const FString& Text);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ModIdLabel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> EnableCheckBox;

	// 参数编辑（可选控件，WBP里按名字摆放，没有就不显示/不生效）：ArgsBox=整串参数的单行输入框，回车/失焦提交；
	// ArgsDetailButton=点击弹出"一行一个参数"的编辑弹窗。未勾选的mod也能编辑，参数暂存内存，勾选时带上。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> ArgsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ArgsDetailButton;

	UFUNCTION()
	void HandleArgsCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	UFUNCTION()
	void HandleArgsDetailClicked();

private:
	FString dllPath;
	FString conceptKey;
	FString modId;
	TFunction<void()> onChanged;
	TFunction<void(const FString&)> onSelect; // 非空=单选行模式

	// 文字默认颜色，首次SetRowData时从控件上记下来，标红后能还原。
	FSlateColor defaultLabelColor;
	bool bDefaultLabelColorCaptured = false;
};
