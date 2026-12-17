#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "VolumeRowWidget.generated.h"

class USlider;
class UTextBlock;

// 设置界面"声音"页的一行：声音类别名 + 音量滑条(0~100%) + 百分比。拖动时马上生效(正在放的声音跟着变)，松手时写盘。
// WBP：/Game/Blueprint/UI/Settings/WBP_VolumeRow。
UCLASS()
class FOREVER_API UVolumeRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FString& category, const FText& display, float volume);

protected:
	virtual void NativeConstruct() override;

	UFUNCTION() void HandleValueChanged(float value);
	UFUNCTION() void HandleCommitted();

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> NameText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<USlider> VolumeSlider;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> ValueText;

private:
	void ShowValue(float value);

	FString category;
};
