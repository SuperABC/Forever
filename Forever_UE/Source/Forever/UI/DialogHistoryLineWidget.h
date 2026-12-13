#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "DialogHistoryLineWidget.generated.h"

class UTextBlock;
struct DialogHistoryLine;

// 对话历史里的一行：背景列表的条目(ListView直接生成，带时间)，也是前景组展开后的一行(组控件手动创建)。
// 见DialogHistoryLineWidget.md。
UCLASS()
class FOREVER_API UDialogHistoryLineWidget : public UUserWidget, public IUserObjectListEntry
{
	GENERATED_BODY()

public:
	// 前景组里的一行：普通台词显示说话人和内容；选项行内容是记下来的选项(每个一行，选中的前面加▶)。
	void SetupGroupLine(const DialogHistoryLine& line);

	// 这一行是不是一组选项(蓝图可以据此换样式)。
	UPROPERTY(BlueprintReadOnly, Category = "DialogHistory") bool bIsOptions = false;

protected:
	// 背景列表：Item是UDialogHistoryItem，按下标从对话历史里取那一条。
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> SpeakerText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ContentText;
	// 只有背景列表里有值(前景组的时间在组标题上)，组里的行把它收起来。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> TimeText;
};
