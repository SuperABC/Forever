#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Commands/InputChord.h"
#include "KeyBindingRowWidget.generated.h"

class UButton;
class UInputKeySelector;
class UTextBlock;
class USettingsWidget;

// 设置界面"操控"页的一行：动作名 + UE自带的按键选择控件(点一下再按新键) + 恢复默认 + 提示(和别的动作同一个键时写出是哪几个)。
// 改键交给UForeverKeyBindingSubsystem::SetKey(存盘并马上重建映射)，之后让设置界面整个刷新一遍列表。
// WBP：/Game/Blueprint/UI/Settings/WBP_KeyBindingRow。
UCLASS()
class FOREVER_API UKeyBindingRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(USettingsWidget* owner, FName bindingName, const FText& display, const FKey& key, const FKey& defaultKey, const FText& hint);

protected:
	virtual void NativeConstruct() override;

	UFUNCTION() void HandleKeySelected(FInputChord selectedKey);
	UFUNCTION() void HandleResetClicked();

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UInputKeySelector> KeySelector;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ResetButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HintText;

private:
	TWeakObjectPtr<USettingsWidget> owner;
	FName bindingName;
	bool bSettingUp = false; // Setup里设当前键时不当成玩家改键
};
