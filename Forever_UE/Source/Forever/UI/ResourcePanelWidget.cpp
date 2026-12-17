#include "ResourcePanelWidget.h"

#include "PathRowWidget.h"
#include "Mod/ForeverConfigBridgeSubsystem.h"

#include "Components/ScrollBox.h"
#include "Components/Button.h"
#include "ScrollBoxUtils.h"

using ScrollBoxUtils::AddChildWithGap;

namespace {
	// 地图长宽下拉框的选项(地图元素，1元素=10m)；必须是2的整数次幂，见AForeverFrameworkActor::GetNewMapSize。
	const int32 kMapSizeOptions[] = { 128, 256, 512, 1024 };

	UForeverConfigBridgeSubsystem* GetBridge(const UUserWidget* widget) {
		UGameInstance* gameInstance = widget ? widget->GetGameInstance() : nullptr;
		return gameInstance ? gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>() : nullptr;
	}

	// 下拉框换成选项表+当前值(配置里手写了别的值也照样显示出来)。SetSelectedOption触发的是Direct选择，不会写回配置。
	void FillMapSizeCombo(UComboBoxString* combo, int32 current) {
		if (!combo) return;
		combo->ClearOptions();
		bool found = false;
		for (int32 option : kMapSizeOptions) {
			combo->AddOption(FString::FromInt(option));
			found |= option == current;
		}
		if (!found) combo->AddOption(FString::FromInt(current));
		combo->SetSelectedOption(FString::FromInt(current));
	}
}

void UResourcePanelWidget::NativeConstruct() {
	Super::NativeConstruct();

	if (AddResourceButton) {
		AddResourceButton->OnClicked.AddDynamic(this, &UResourcePanelWidget::HandleAddResourceClicked);
	}
	if (MapWidthCombo) {
		MapWidthCombo->OnSelectionChanged.AddDynamic(this, &UResourcePanelWidget::HandleMapSizeChanged);
	}
	if (MapHeightCombo) {
		MapHeightCombo->OnSelectionChanged.AddDynamic(this, &UResourcePanelWidget::HandleMapSizeChanged);
	}

	RefreshRows();
}

void UResourcePanelWidget::RefreshRows() {
	RefreshSettings();

	if (ResourceList) {
		ResourceList->ClearChildren();
	}

	if (!PathRowClass || !ResourceList) {
		return;
	}

	UForeverConfigBridgeSubsystem* bridge = GetBridge(this);
	if (!bridge) {
		return;
	}

	for (const FString& path : bridge->GetResourceRootPaths()) {
		UPathRowWidget* rowWidget = CreateWidget<UPathRowWidget>(this, PathRowClass);
		if (!rowWidget) {
			continue;
		}

		rowWidget->SetupRow(path, [this](const FString& deletedPath) {
			if (UForeverConfigBridgeSubsystem* innerBridge = GetBridge(this)) {
				innerBridge->RemoveResourcePath(deletedPath);
			}
			RefreshRows();
		});
		AddChildWithGap(ResourceList, rowWidget);
	}
}

void UResourcePanelWidget::RefreshSettings() {
	UForeverConfigBridgeSubsystem* bridge = GetBridge(this);
	if (!bridge) {
		return;
	}

	int32 width = 0, height = 0;
	bridge->GetMapSize(width, height);
	FillMapSizeCombo(MapWidthCombo, width);
	FillMapSizeCombo(MapHeightCombo, height);
}

void UResourcePanelWidget::HandleAddResourceClicked() {
	UForeverConfigBridgeSubsystem* bridge = GetBridge(this);
	if (!bridge) {
		return;
	}

	FString selected;
	if (bridge->SelectFolder(selected)) {
		bridge->AddResourcePath(selected);
		RefreshRows();
	}
}

void UResourcePanelWidget::HandleMapSizeChanged(FString SelectedItem, ESelectInfo::Type SelectionType) {
	// 刷新显示时SetSelectedOption也会触发(Direct)，那不是玩家改的，不写配置。
	if (SelectionType == ESelectInfo::Direct) {
		return;
	}
	UForeverConfigBridgeSubsystem* bridge = GetBridge(this);
	if (!bridge) {
		return;
	}
	// 只摆了一个下拉框时，另一边沿用当前值。
	int32 width = 0, height = 0;
	bridge->GetMapSize(width, height);
	if (MapWidthCombo) width = FCString::Atoi(*MapWidthCombo->GetSelectedOption());
	if (MapHeightCombo) height = FCString::Atoi(*MapHeightCombo->GetSelectedOption());
	bridge->SetMapSize(width, height);
}
