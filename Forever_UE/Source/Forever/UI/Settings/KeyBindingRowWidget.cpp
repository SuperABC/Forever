#include "UI/Settings/KeyBindingRowWidget.h"

#include "UI/Settings/SettingsWidget.h"
#include "Input/ForeverKeyBindingSubsystem.h"

#include "Components/Button.h"
#include "Components/InputKeySelector.h"
#include "Components/TextBlock.h"

void UKeyBindingRowWidget::NativeConstruct() {
	Super::NativeConstruct();
	if (KeySelector) {
		// 单独按Shift/Alt也要能选(冲刺、显示鼠标默认就是它们)：允许修饰键，只取选到的主键。Esc取消选择。
		KeySelector->SetAllowModifierKeys(true);
		KeySelector->SetAllowGamepadKeys(false);
		KeySelector->OnKeySelected.AddDynamic(this, &UKeyBindingRowWidget::HandleKeySelected);
	}
	if (ResetButton) ResetButton->OnClicked.AddDynamic(this, &UKeyBindingRowWidget::HandleResetClicked);
}

void UKeyBindingRowWidget::Setup(USettingsWidget* inOwner, FName inName, const FText& display, const FKey& key, const FKey& defaultKey, const FText& hint) {
	owner = inOwner;
	bindingName = inName;
	if (NameText) NameText->SetText(display);
	if (KeySelector) {
		bSettingUp = true;
		KeySelector->SetSelectedKey(FInputChord(key));
		bSettingUp = false;
	}
	if (ResetButton) ResetButton->SetIsEnabled(key != defaultKey);
	if (HintText) {
		HintText->SetText(hint);
		HintText->SetVisibility(hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UKeyBindingRowWidget::HandleKeySelected(FInputChord selectedKey) {
	if (bSettingUp || !selectedKey.Key.IsValid()) return;
	UGameInstance* gameInstance = GetGameInstance();
	UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (keyBindings) keyBindings->SetKey(bindingName, selectedKey.Key);
	if (USettingsWidget* settings = owner.Get()) settings->RefreshKeyBindings();
}

void UKeyBindingRowWidget::HandleResetClicked() {
	UGameInstance* gameInstance = GetGameInstance();
	UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (keyBindings) keyBindings->ResetKey(bindingName);
	if (USettingsWidget* settings = owner.Get()) settings->RefreshKeyBindings();
}
