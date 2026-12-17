#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "ResourcePanelWidget.generated.h"

class UScrollBox;
class UButton;
class UTextBlock;
class UPathRowWidget;

// Resource screen：截屏路径、默认存档路径、新开局的地图长宽三项设置，加上资源文件夹列表(对应Config::AddResourcePath
// 发现的文件夹，一个文件夹同时覆盖.layout和.script)。.script列表在StoryPanelWidget。
// 三项设置的控件在WBP里摆，这里按名字绑定(BindWidgetOptional：WBP里没摆的那项就不生效，不影响蓝图编译)，见ResourcePanelWidget.md。
UCLASS()
class FOREVER_API UResourcePanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 重建资源文件夹列表，并把三项设置的显示刷新成当前Config(读取另一份配置后ConfigMenuWidget会调)。
	UFUNCTION(BlueprintCallable, Category = "Config")
	void RefreshRows();

protected:
	virtual void NativeConstruct() override;

	UFUNCTION()
	void HandleAddResourceClicked();

	UFUNCTION()
	void HandlePickScreenshotClicked();

	UFUNCTION()
	void HandleResetScreenshotClicked();

	UFUNCTION()
	void HandlePickSaveClicked();

	UFUNCTION()
	void HandleResetSaveClicked();

	UFUNCTION()
	void HandleMapSizeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> ResourceList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> AddResourceButton;

	// 截屏路径：显示当前文件夹(没设置显示默认的<项目>/Saved/Photos)；选择=弹文件夹对话框，恢复默认=清空。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ScreenshotPathText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PickScreenshotButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetScreenshotButton;

	// 默认存档路径：只是点保存游戏时对话框一打开所在的文件夹，实际存到哪由玩家选。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SavePathText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PickSaveButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResetSaveButton;

	// 新开局的地图宽/长(地图元素)，选项由C++填(128/256/512/1024)，WBP里不用加选项。只影响开始新游戏。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UComboBoxString> MapWidthCombo;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UComboBoxString> MapHeightCombo;

	UPROPERTY(EditDefaultsOnly, Category = "Config")
	TSubclassOf<UPathRowWidget> PathRowClass;

private:
	// 三项设置的显示刷新成当前Config。
	void RefreshSettings();
};
