#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MeetOptionWidget.generated.h"

class UScrollBox;
class UMeetButtonWidget;
class AForeverFrameworkActor;

// 靠近市民时的对话选项列表(OptionContainer ScrollBox，每项一个UMeetButtonWidget)。Focus记录键盘/滚轮高亮行，
// OptionMap按"目标姓名+下标"记录每项控件供RemoveName批量移除。
UCLASS()
class FOREVER_API UMeetOptionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 新增一个选项行——由ACitizenElement::OnOverlapBegin在玩家靠近市民时，对
	// citizen->GetOptions()里的每一项调用一次。
	// @framework: 转发给新建的MeetButton用于点击回调
	// @option: 选项文本
	// @name: 对话目标（市民）姓名
	// @idx: 这条选项在目标options列表里的下标，和name一起构成OptionMap的复合key
	// @source: 同一个名字在场景里有好几个Actor时(火车每节车厢都叫这列车的名字)区分是哪一个的选项，各自增删、互不影响；
	//   点击仍然只按名字发事件。名字本来就唯一的不用传。下面几个函数同样按(name, source)找。
	void AddOption(AForeverFrameworkActor* framework, const FString& option, const FString& name, int32 idx, const AActor* source = nullptr);

	// 移除属于某个目标（市民）的全部选项——由ACitizenElement::OnOverlapEnd在玩家离开市民
	// 检测范围时调用。
	void RemoveName(const FString& name, const AActor* source = nullptr);

	// 这个名字(市民/车辆/门的交互名)当前在列表里有没有选项行——有说明玩家正站在它旁边。
	bool HasName(const FString& name, const AActor* source = nullptr) const;

	// 交互选项在运行中变了(add_option/remove_option)：如果这个名字当前在列表里，整组换成新的
	// options；不在列表里(玩家没站在旁边)什么都不做，下次靠近时Actor会用自己刷新过的快照。
	void ReplaceOptions(AForeverFrameworkActor* framework, const FString& name, const TArray<FString>& options, const AActor* source = nullptr);

	// 键盘/滚轮上下移动高亮行，空列表或已在边界时no-op。
	void FocusUp();
	void FocusDown();

	// 确认选中当前高亮行，转发给对应MeetButton的ClickButton()。
	void ClickFocus();

protected:
	// 刷新Focus行高亮并滚动进可视区域；只在Focus实际变化时重刷颜色。
	virtual void NativeTick(const FGeometry& MyGeometry, float DeltaTime) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> OptionContainer;

	UPROPERTY(EditDefaultsOnly, Category = "MeetOption")
	TSubclassOf<UMeetButtonWidget> MeetButtonClass;

private:
	static FString MakeKey(const FString& name, int32 idx, const AActor* source);

	int32 Focus = 0;
	int32 lastHighlighted = -1;

	UPROPERTY()
	TMap<FString, TObjectPtr<UMeetButtonWidget>> OptionMap;
};
