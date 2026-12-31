#include "UI/Settings/SettingsWidget.h"

#include "UI/Settings/KeyBindingRowWidget.h"
#include "UI/Settings/VolumeRowWidget.h"
#include "Input/ForeverKeyBindingSubsystem.h"
#include "Mod/ForeverConfigBridgeSubsystem.h"
#include "Settings/ForeverGameUserSettings.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Misc/Paths.h"

namespace {
	const TCHAR* kKeyBindingRowPath = TEXT("/Game/Blueprint/UI/Settings/WBP_KeyBindingRow.WBP_KeyBindingRow_C");
	const TCHAR* kVolumeRowPath = TEXT("/Game/Blueprint/UI/Settings/WBP_VolumeRow.WBP_VolumeRow_C");
	constexpr int32 kTabGraphics = 0;
	constexpr int32 kTabControls = 1;
	constexpr int32 kTabFiles = 2;
	constexpr int32 kTabAudio = 3;
	// 画质下拉框的选项，下标就是档位(UForeverGameUserSettings::SetGraphicsQuality)。
	const TCHAR* const kGraphicsQualityNames[UForeverGameUserSettings::kGraphicsQualityLevels] = { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("史诗"), TEXT("电影") };
	const TCHAR* const kGraphicsQualityCustom = TEXT("自定义");
}

namespace {
	// 正在显示的设置界面：同一时间只有一个，再点"设置"只把焦点给它。
	TWeakObjectPtr<USettingsWidget> GOpenSettings;
}

USettingsWidget* USettingsWidget::Open(UUserWidget* owner, TSubclassOf<USettingsWidget> settingsClass, TFunction<void()> onClosed) {
	if (!owner) return nullptr;
	if (USettingsWidget* existing = GOpenSettings.Get()) {
		if (existing->IsInViewport()) {
			existing->SetKeyboardFocus();
			return existing;
		}
	}
	if (!settingsClass) settingsClass = LoadClass<USettingsWidget>(nullptr, kDefaultClassPath);
	if (!settingsClass) {
		UE_LOG(LogTemp, Warning, TEXT("设置界面：找不到界面类 %s"), kDefaultClassPath);
		return nullptr;
	}
	USettingsWidget* widget = CreateWidget<USettingsWidget>(owner, settingsClass);
	if (!widget) return nullptr;
	widget->onClosed = MoveTemp(onClosed);
	widget->AddToViewport(1000); // 盖在菜单/暂停界面上面
	GOpenSettings = widget;
	widget->SetIsFocusable(true);
	widget->SetKeyboardFocus();
	return widget;
}

void USettingsWidget::Close() {
	if (GOpenSettings.Get() == this) GOpenSettings.Reset();
	RemoveFromParent();
	if (onClosed) onClosed();
}

void USettingsWidget::NativeConstruct() {
	Super::NativeConstruct();
	// 整个界面(铺满屏幕)都接鼠标：打开期间点不到下面菜单/暂停界面的按钮。
	SetVisibility(ESlateVisibility::Visible);
	if (GraphicsTabButton) GraphicsTabButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleGraphicsTab);
	if (ControlsTabButton) ControlsTabButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleControlsTab);
	if (FilesTabButton) FilesTabButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleFilesTab);
	if (AudioTabButton) AudioTabButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleAudioTab);
	if (CloseButton) CloseButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleCloseClicked);
	if (ResetAllKeysButton) ResetAllKeysButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleResetAllKeys);
	if (MouseSensitivitySlider) {
		MouseSensitivitySlider->SetMinValue(UForeverGameUserSettings::kMinMouseSensitivity);
		MouseSensitivitySlider->SetMaxValue(UForeverGameUserSettings::kMaxMouseSensitivity);
		MouseSensitivitySlider->SetStepSize(0.05f);
		MouseSensitivitySlider->OnValueChanged.AddDynamic(this, &USettingsWidget::HandleMouseSensitivityChanged);
		MouseSensitivitySlider->OnMouseCaptureEnd.AddDynamic(this, &USettingsWidget::HandleMouseSensitivityCommitted);
		MouseSensitivitySlider->OnControllerCaptureEnd.AddDynamic(this, &USettingsWidget::HandleMouseSensitivityCommitted);
	}
	if (InvertMouseYCheck) InvertMouseYCheck->OnCheckStateChanged.AddDynamic(this, &USettingsWidget::HandleInvertMouseYChanged);
	if (PickScreenshotButton) PickScreenshotButton->OnClicked.AddDynamic(this, &USettingsWidget::HandlePickScreenshot);
	if (ResetScreenshotButton) ResetScreenshotButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleResetScreenshot);
	if (PickSaveButton) PickSaveButton->OnClicked.AddDynamic(this, &USettingsWidget::HandlePickSave);
	if (ResetSaveButton) ResetSaveButton->OnClicked.AddDynamic(this, &USettingsWidget::HandleResetSave);
	if (GraphicsQualityCombo) {
		GraphicsQualityCombo->ClearOptions();
		for (const TCHAR* name : kGraphicsQualityNames) GraphicsQualityCombo->AddOption(name);
		GraphicsQualityCombo->OnSelectionChanged.AddDynamic(this, &USettingsWidget::HandleGraphicsQualityChanged);
	}

	RefreshGraphics();
	RefreshKeyBindings();
	RefreshMouse();
	RefreshFiles();
	RefreshVolumes();
	ShowTab(kTabControls);
}

FReply USettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	if (InKeyEvent.GetKey() == EKeys::Escape) { // 按键选择控件在等新键时会先接走Esc(取消选择)，到这里的Esc就是关界面
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void USettingsWidget::ShowTab(int32 index) {
	if (TabSwitcher && index < TabSwitcher->GetNumWidgets()) TabSwitcher->SetActiveWidgetIndex(index);
}

void USettingsWidget::HandleGraphicsTab() { ShowTab(kTabGraphics); }
void USettingsWidget::HandleControlsTab() { ShowTab(kTabControls); }
void USettingsWidget::HandleFilesTab() { ShowTab(kTabFiles); }
void USettingsWidget::HandleAudioTab() { ShowTab(kTabAudio); }
void USettingsWidget::HandleCloseClicked() { Close(); }

void USettingsWidget::SaveSettings() {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SaveSettings();
}

// ---- 画面 ----

void USettingsWidget::RefreshGraphics() {
	if (!GraphicsQualityCombo) return;
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	const int32 level = settings ? settings->GetGraphicsQuality() : -1;
	// 各组不在同一档(手改过ini)时显示"自定义"，这一项只用来显示，选别的档就回到整档。
	if (level >= 0 && level < UForeverGameUserSettings::kGraphicsQualityLevels) {
		GraphicsQualityCombo->RemoveOption(kGraphicsQualityCustom);
		GraphicsQualityCombo->SetSelectedOption(kGraphicsQualityNames[level]);
	}
	else {
		if (GraphicsQualityCombo->FindOptionIndex(kGraphicsQualityCustom) < 0) GraphicsQualityCombo->AddOption(kGraphicsQualityCustom);
		GraphicsQualityCombo->SetSelectedOption(kGraphicsQualityCustom);
	}
}

void USettingsWidget::HandleGraphicsQualityChanged(FString selectedItem, ESelectInfo::Type selectionType) {
	// 代码里SetSelectedOption(刷新显示)也会触发，只处理玩家自己选的。
	if (selectionType == ESelectInfo::Direct) return;
	UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	if (!settings) return;
	for (int32 level = 0; level < UForeverGameUserSettings::kGraphicsQualityLevels; level++) {
		if (selectedItem != kGraphicsQualityNames[level]) continue;
		settings->SetGraphicsQuality(level);
		SaveSettings();
		RefreshGraphics();
		return;
	}
}

// ---- 操控 ----

void USettingsWidget::RefreshKeyBindings() {
	if (!KeyBindingList) return;
	// 选完新键后HandleKeySelected会立刻重建整列行；旧的行里正拿着键盘焦点(InputKeySelector)。
	// ClearChildren把那行删掉后焦点不会自己回来，根Widget的NativeOnKeyDown就再也收不到Esc。
	// 重建前后记住焦点是否在列表里，重建完把焦点还给设置界面根Widget。
	const bool bHadListFocus = KeyBindingList->HasKeyboardFocus() || KeyBindingList->HasFocusedDescendants();
	auto restoreFocus = [this, bHadListFocus]() {
		if (bHadListFocus) SetKeyboardFocus();
	};
	KeyBindingList->ClearChildren();
	UGameInstance* gameInstance = GetGameInstance();
	UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
	if (!keyBindings) { restoreFocus(); return; }
	TSubclassOf<UKeyBindingRowWidget> rowClass = KeyBindingRowClass ? KeyBindingRowClass : TSubclassOf<UKeyBindingRowWidget>(LoadClass<UKeyBindingRowWidget>(nullptr, kKeyBindingRowPath));
	if (!rowClass) { restoreFocus(); return; }

	const TArray<FForeverKeyBindingInfo> bindings = keyBindings->GetBindings();
	FString currentGroup;
	for (const FForeverKeyBindingInfo& info : bindings) {
		if (info.group.ToString() != currentGroup) { // 组名一行
			currentGroup = info.group.ToString();
			UTextBlock* header = WidgetTree->ConstructWidget<UTextBlock>();
			header->SetText(info.group);
			KeyBindingList->AddChild(header);
		}
		// 提示：同一个键还绑在哪些动作上(允许重复，比如空格既是跳跃又是手刹)。
		TArray<FString> sameKey;
		for (const FForeverKeyBindingInfo& other : bindings) {
			if (other.name != info.name && other.key == info.key) sameKey.Add(other.display.ToString());
		}
		const FText hint = sameKey.IsEmpty() ? FText::GetEmpty()
			: FText::FromString(FString::Printf(TEXT("与%s相同"), *FString::Join(sameKey, TEXT("、"))));
		UKeyBindingRowWidget* row = CreateWidget<UKeyBindingRowWidget>(this, rowClass);
		if (!row) continue;
		KeyBindingList->AddChild(row);
		row->Setup(this, info.name, info.display, info.key, info.defaultKey, hint);
	}
	restoreFocus();
}

void USettingsWidget::HandleResetAllKeys() {
	UGameInstance* gameInstance = GetGameInstance();
	if (UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr) keyBindings->ResetAllKeys();
	RefreshKeyBindings();
}

void USettingsWidget::RefreshMouse() {
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	const float sensitivity = settings ? settings->GetMouseSensitivity() : 1.f;
	if (MouseSensitivitySlider) MouseSensitivitySlider->SetValue(sensitivity);
	if (MouseSensitivityText) MouseSensitivityText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), sensitivity)));
	if (InvertMouseYCheck) InvertMouseYCheck->SetIsChecked(settings && settings->GetInvertMouseY());
}

void USettingsWidget::HandleMouseSensitivityChanged(float value) {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SetMouseSensitivity(value);
	if (MouseSensitivityText) MouseSensitivityText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), value)));
}

void USettingsWidget::HandleMouseSensitivityCommitted() { SaveSettings(); }

void USettingsWidget::HandleInvertMouseYChanged(bool bChecked) {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SetInvertMouseY(bChecked);
	SaveSettings();
}

// ---- 文件 ----

void USettingsWidget::RefreshFiles() {
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	if (ScreenshotPathText) {
		const FString path = settings ? settings->GetScreenshotPath() : FString();
		ScreenshotPathText->SetText(FText::FromString(path.IsEmpty()
			? FString::Printf(TEXT("默认（%s）"), *UForeverGameUserSettings::GetDefaultScreenshotFolder()) : path));
	}
	if (SavePathText) {
		const FString path = settings ? settings->GetSavePath() : FString();
		SavePathText->SetText(FText::FromString(path.IsEmpty() ? FString(TEXT("未设置（由系统对话框决定）")) : path));
	}
}

void USettingsWidget::HandlePickScreenshot() {
	UGameInstance* gameInstance = GetGameInstance();
	UForeverConfigBridgeSubsystem* bridge = gameInstance ? gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>() : nullptr;
	UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	FString selected;
	if (bridge && settings && bridge->SelectFolder(selected)) {
		settings->SetScreenshotPath(FPaths::ConvertRelativePathToFull(selected));
		SaveSettings();
		RefreshFiles();
	}
}

void USettingsWidget::HandleResetScreenshot() {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SetScreenshotPath(FString());
	SaveSettings();
	RefreshFiles();
}

void USettingsWidget::HandlePickSave() {
	UGameInstance* gameInstance = GetGameInstance();
	UForeverConfigBridgeSubsystem* bridge = gameInstance ? gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>() : nullptr;
	UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	FString selected;
	if (bridge && settings && bridge->SelectFolder(selected)) {
		settings->SetSavePath(FPaths::ConvertRelativePathToFull(selected));
		SaveSettings();
		RefreshFiles();
	}
}

void USettingsWidget::HandleResetSave() {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SetSavePath(FString());
	SaveSettings();
	RefreshFiles();
}

// ---- 声音 ----

void USettingsWidget::RefreshVolumes() {
	if (!VolumeList) return;
	VolumeList->ClearChildren();
	TSubclassOf<UVolumeRowWidget> rowClass = VolumeRowClass ? VolumeRowClass : TSubclassOf<UVolumeRowWidget>(LoadClass<UVolumeRowWidget>(nullptr, kVolumeRowPath));
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	if (!rowClass) return;
	for (const FForeverSoundCategory& category : UForeverGameUserSettings::GetSoundCategories()) {
		UVolumeRowWidget* row = CreateWidget<UVolumeRowWidget>(this, rowClass);
		if (!row) continue;
		VolumeList->AddChild(row);
		row->Setup(category.id, FText::FromString(category.display), settings ? settings->GetSoundVolume(category.id) : 1.f);
	}
}
