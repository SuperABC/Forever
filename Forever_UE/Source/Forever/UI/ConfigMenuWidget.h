#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ConfigMenuWidget.generated.h"

class UButton;
class USettingsWidget;
class UTextBlock;
class UStoryPanelWidget;
class UModPanelWidget;
class UResourcePanelWidget;

// 配置界面顶层：三个screen用SetVisibility切换，StartButton调Bridge::ValidateAndStartGame，失败时在
// FailureMessage显示拒绝原因。由AForeverMenuController::BeginPlay经startMenuWidgetClass创建。
UCLASS()
class FOREVER_API UConfigMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;

	UFUNCTION() void HandleStoryTabClicked();
	UFUNCTION() void HandleModTabClicked();
	UFUNCTION() void HandleResourceTabClicked();
	UFUNCTION() void HandleStartClicked();
	UFUNCTION() void HandleLoadGameClicked();
	UFUNCTION() void HandleSaveConfigClicked();
	UFUNCTION() void HandleLoadConfigClicked();
	UFUNCTION() void HandleSettingsClicked();

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UStoryPanelWidget> StoryPanel;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UModPanelWidget> ModPanel;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UResourcePanelWidget> ResourcePanel;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> StoryTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ModTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ResourceTabButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> StartButton;

	// 加载存档：弹打开对话框交给UForeverSaveSubsystem::LoadWithDialog，失败原因同样显示在
	// FailureMessage。BindWidgetOptional：WBP_ConfigMenu里还没放这个按钮时不影响蓝图编译。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> LoadGameButton;

	// 保存/读取配置：弹json文件对话框，见UForeverConfigBridgeSubsystem::Save/LoadConfigWithDialog。
	// BindWidgetOptional：WBP_ConfigMenu里还没放按钮时不影响蓝图编译。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SaveConfigButton;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> LoadConfigButton;

	// 设置：弹出设置界面(USettingsWidget::Open)。BindWidgetOptional：WBP里还没放这个按钮时不影响蓝图编译。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SettingsButton;
	// 弹出的设置界面类，空=默认的/Game/Blueprint/UI/Settings/WBP_Settings。
	UPROPERTY(EditDefaultsOnly, Category = "Settings") TSubclassOf<USettingsWidget> SettingsWidgetClass;

	// 左上角失败提示，初始Collapsed，ValidateAndStartGame失败时显示拒绝原因。
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> FailureMessage;

private:
	enum class ETab { Story, Mod, Resource };
	void ShowOnly(ETab Tab);
};
