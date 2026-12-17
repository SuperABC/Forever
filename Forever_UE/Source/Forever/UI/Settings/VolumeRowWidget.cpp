#include "UI/Settings/VolumeRowWidget.h"

#include "Settings/ForeverGameUserSettings.h"

#include "Components/Slider.h"
#include "Components/TextBlock.h"

void UVolumeRowWidget::NativeConstruct() {
	Super::NativeConstruct();
	if (VolumeSlider) {
		VolumeSlider->SetMinValue(0.f);
		VolumeSlider->SetMaxValue(1.f);
		VolumeSlider->SetStepSize(0.01f);
		VolumeSlider->OnValueChanged.AddDynamic(this, &UVolumeRowWidget::HandleValueChanged);
		VolumeSlider->OnMouseCaptureEnd.AddDynamic(this, &UVolumeRowWidget::HandleCommitted);
		VolumeSlider->OnControllerCaptureEnd.AddDynamic(this, &UVolumeRowWidget::HandleCommitted);
	}
}

void UVolumeRowWidget::Setup(const FString& inCategory, const FText& display, float volume) {
	category = inCategory;
	if (NameText) NameText->SetText(display);
	if (VolumeSlider) VolumeSlider->SetValue(volume);
	ShowValue(volume);
}

void UVolumeRowWidget::ShowValue(float value) {
	if (ValueText) ValueText->SetText(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(value * 100.f))));
}

void UVolumeRowWidget::HandleValueChanged(float value) {
	// 只改内存：音乐组件每帧按它设音量，拖的时候正在放的声音就跟着变；松手再写盘。
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SetSoundVolume(category, value);
	ShowValue(value);
}

void UVolumeRowWidget::HandleCommitted() {
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SaveSettings();
}
