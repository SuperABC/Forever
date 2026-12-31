#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "DialogHistoryGroupWidget.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
class UDialogHistoryItem;
class UDialogHistoryLineWidget;

// 对话历史前景栏的一组：标题行(时间+来源/第一句)+右侧小三角，展开后是组里的多行。默认收起。
// 见DialogHistoryGroupWidget.md。
UCLASS()
class FOREVER_API UDialogHistoryGroupWidget : public UUserWidget, public IUserObjectListEntry
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TimeText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> TitleText;
	// 小三角按钮：点一下展开/收起。
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ExpandButton;
	// 展开后放组里各行的容器，收起时折叠。
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UVerticalBox> LinesBox;
	// 可选：显示▶(收起)/▼(展开)，也可以在蓝图里自己画三角，读bExpanded。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ArrowText;

	// 组里每一行用的蓝图类，在WBP_DialogHistoryGroup的类默认值里填WBP_DialogHistoryLine。
	UPROPERTY(EditDefaultsOnly, Category = "DialogHistory") TSubclassOf<UDialogHistoryLineWidget> lineClass;

	// 当前是否展开(蓝图可以据此转三角)。
	UPROPERTY(BlueprintReadOnly, Category = "DialogHistory") bool bExpanded = false;

	UFUNCTION() void HandleExpandClicked();

private:
	// 按item的展开状态刷新：展开时按当前数据重建各行(选项可能刚被选中)，收起时折叠。
	void RefreshLines();

	UPROPERTY() TObjectPtr<UDialogHistoryItem> item;
};
