#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SettingsWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UPanelWidget;
class USlider;
class UTextBlock;
class UWidgetSwitcher;
class UKeyBindingRowWidget;
class UVolumeRowWidget;

// 设置界面：菜单根界面和暂停界面的"设置"按钮弹出(USettingsWidget::Open)，盖在最上层，关闭回到原来的界面。
// 四个标签：画面(画质档位)、操控(全部键位+鼠标灵敏度/Y轴反转)、文件(截屏路径、默认存档路径)、声音(每个声音类别一个音量条)。
// 设置存在UForeverGameUserSettings，每次改完写盘(滑条松手时写)，和配置、存档都无关。
// 控件在WBP里摆(/Game/Blueprint/UI/Settings/WBP_Settings，由Tools/Internal/make_settings_assets.py生成，可以手工调)，
// 这里按名字绑定：标签按钮、页面切换器、关闭按钮必须有，其余没摆的那项就不生效。见SettingsWidget.md。
UCLASS()
class FOREVER_API USettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 弹出设置界面。settingsClass为空时用默认的WBP_Settings。onClosed在关闭时调(打开它的界面用来把焦点拿回去)。
	static USettingsWidget* Open(UUserWidget* owner, TSubclassOf<USettingsWidget> settingsClass, TFunction<void()> onClosed);
	static constexpr const TCHAR* kDefaultClassPath = TEXT("/Game/Blueprint/UI/Settings/WBP_Settings.WBP_Settings_C");

	void Close();
	// 重新生成键位列表(改了一个键后，其它行"与×××相同"的提示要跟着变)。
	void RefreshKeyBindings();

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UFUNCTION() void HandleGraphicsTab();
	UFUNCTION() void HandleControlsTab();
	UFUNCTION() void HandleFilesTab();
	UFUNCTION() void HandleAudioTab();
	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleGraphicsQualityChanged(FString selectedItem, ESelectInfo::Type selectionType);
	UFUNCTION() void HandleResetAllKeys();
	UFUNCTION() void HandleMouseSensitivityChanged(float value);
	UFUNCTION() void HandleMouseSensitivityCommitted();
	UFUNCTION() void HandleInvertMouseYChanged(bool bChecked);
	UFUNCTION() void HandlePickScreenshot();
	UFUNCTION() void HandleResetScreenshot();
	UFUNCTION() void HandlePickSave();
	UFUNCTION() void HandleResetSave();

	// ---- 标签和页面(TabSwitcher的子页顺序：0画面 1操控 2文件 3声音) ----
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidgetSwitcher> TabSwitcher;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> GraphicsTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ControlsTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> FilesTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> AudioTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> CloseButton;

	// ---- 画面 ----
	// 画质档位下拉框：选项C++填(低/中/高/史诗/电影)，选了马上生效并写盘。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UComboBoxString> GraphicsQualityCombo;

	// ---- 操控 ----
	// 键位列表：每个动作一行KeyBindingRowClass，每组前面一行组名(TextBlock)。放进任意能装子控件的面板(滚动框/竖排框)。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> KeyBindingList;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ResetAllKeysButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> MouseSensitivitySlider; // 取值范围C++设成灵敏度范围
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MouseSensitivityText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> InvertMouseYCheck;

	// ---- 文件 ----
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ScreenshotPathText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> PickScreenshotButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ResetScreenshotButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> SavePathText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> PickSaveButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ResetSaveButton;

	// ---- 声音 ----
	// 每个声音类别一行VolumeRowClass(类别表见UForeverGameUserSettings::GetSoundCategories)。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> VolumeList;

	// 行的界面类：空时用默认的/Game/Blueprint/UI/Settings/WBP_KeyBindingRow、WBP_VolumeRow。
	UPROPERTY(EditDefaultsOnly, Category = "Settings") TSubclassOf<UKeyBindingRowWidget> KeyBindingRowClass;
	UPROPERTY(EditDefaultsOnly, Category = "Settings") TSubclassOf<UVolumeRowWidget> VolumeRowClass;

private:
	void ShowTab(int32 index);
	void RefreshGraphics();
	void RefreshMouse();
	void RefreshFiles();
	void RefreshVolumes();
	void SaveSettings();

	TFunction<void()> onClosed;
};
