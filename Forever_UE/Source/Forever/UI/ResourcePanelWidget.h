#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ComboBoxString.h"
#include "ResourcePanelWidget.generated.h"

class UScrollBox;
class UButton;
class UTextBlock;
class UPathRowWidget;

// Resource screen：新开局的地图长宽，加上资源文件夹列表(对应Config::AddResourcePath发现的文件夹，一个文件夹同时覆盖
// .layout和.script)。.script列表在StoryPanelWidget。地图长宽的下拉框在WBP里摆，这里按名字绑定(BindWidgetOptional)。
// 截屏路径、默认存档路径不属于配置，在设置界面(USettingsWidget)。
UCLASS()
class FOREVER_API UResourcePanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 重建资源文件夹列表，并把地图长宽的显示刷新成当前Config(读取另一份配置后ConfigMenuWidget会调)。
	UFUNCTION(BlueprintCallable, Category = "Config")
	void RefreshRows();

protected:
	virtual void NativeConstruct() override;

	UFUNCTION()
	void HandleAddResourceClicked();

	UFUNCTION()
	void HandleMapSizeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> ResourceList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> AddResourceButton;

	// 新开局的地图宽/长(地图元素)，选项由C++填(128/256/512/1024)，WBP里不用加选项。只影响开始新游戏。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UComboBoxString> MapWidthCombo;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UComboBoxString> MapHeightCombo;

	UPROPERTY(EditDefaultsOnly, Category = "Config")
	TSubclassOf<UPathRowWidget> PathRowClass;

private:
	// 地图长宽的显示刷新成当前Config。
	void RefreshSettings();
};
