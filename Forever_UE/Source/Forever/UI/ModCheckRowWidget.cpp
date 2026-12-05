#include "ModCheckRowWidget.h"

#include "Mod/ForeverConfigBridgeSubsystem.h"
#include "common/config.h"

#include "Components/TextBlock.h"
#include "Components/CheckBox.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "ModArgsDialogWidget.h"

namespace {
	// 引擎默认ToolTip字号是8(CoreStyle "ToolTip.Font")，太小，放大到20。
	constexpr int32 kModRowToolTipFontSize = 20;
}

void UModCheckRowWidget::NativeConstruct() {
	Super::NativeConstruct();

	if (EnableCheckBox) {
		EnableCheckBox->OnCheckStateChanged.AddDynamic(this, &UModCheckRowWidget::HandleCheckChanged);
	}
	if (ArgsBox) {
		ArgsBox->OnTextCommitted.AddDynamic(this, &UModCheckRowWidget::HandleArgsCommitted);
	}
	if (ArgsDetailButton) {
		ArgsDetailButton->OnClicked.AddDynamic(this, &UModCheckRowWidget::HandleArgsDetailClicked);
	}
}

void UModCheckRowWidget::HandleArgsCommitted(const FText& Text, ETextCommit::Type CommitMethod) {
	if (onSelect) return;
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>()) {
			bridge->SetModArgs(conceptKey, modId, Text.ToString());
		}
	}
}

void UModCheckRowWidget::HandleArgsDetailClicked() {
	if (onSelect) return;
	FString current = ArgsBox ? ArgsBox->GetText().ToString() : FString();
	if (!ArgsBox) {
		if (UGameInstance* gameInstance = GetGameInstance()) {
			if (UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>()) {
				current = bridge->GetModArgs(conceptKey, modId);
			}
		}
	}
	UModArgsDialogWidget* dialog = CreateWidget<UModArgsDialogWidget>(this, UModArgsDialogWidget::StaticClass());
	if (!dialog) return;
	TWeakObjectPtr<UModCheckRowWidget> weakThis(this);
	dialog->Open(modId, current, [weakThis](const FString& NewArgs) {
		UModCheckRowWidget* row = weakThis.Get();
		if (!row) return;
		if (row->ArgsBox) row->ArgsBox->SetText(FText::FromString(NewArgs));
		if (UGameInstance* gameInstance = row->GetGameInstance()) {
			if (UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>()) {
				bridge->SetModArgs(row->conceptKey, row->modId, NewArgs);
			}
		}
	});
	dialog->AddToViewport(1000);
}

void UModCheckRowWidget::SetRowData(const FString& InDllPath, const FString& InConceptKey,
	const FString& InModId, bool bEnabled, bool bLocked, const TArray<FString>& InDependents,
	bool bConsumed, const TArray<FString>& InConsumers, TFunction<void()> InOnChanged) {
	dllPath = InDllPath;
	conceptKey = InConceptKey;
	modId = InModId;
	onChanged = MoveTemp(InOnChanged);

	// 被依赖(bLocked)有两种状态：已勾选=整行变灰、勾选框锁死不能取消；还没勾选=整行文字标红提醒必须勾上，
	// 勾选框保持未勾选且可点，勾上之后刷新成前一种状态。
	const bool bRequiredMissing = bLocked && !bEnabled;
	const bool bLockedOn = bLocked && bEnabled;
	// 消费依赖只提示：有已启用的mod消费它、它自己没勾选时标黄(标红优先)，不锁定也不拦开局。
	const bool bConsumedMissing = bConsumed && !bEnabled && !bRequiredMissing;

	if (ModIdLabel) {
		ModIdLabel->SetText(FText::FromString(modId));
		if (!bDefaultLabelColorCaptured) {
			defaultLabelColor = ModIdLabel->GetColorAndOpacity();
			bDefaultLabelColorCaptured = true;
		}
		ModIdLabel->SetColorAndOpacity(bRequiredMissing ? FSlateColor(FLinearColor::Red)
			: bConsumedMissing ? FSlateColor(FLinearColor::Yellow) : defaultLabelColor);
	}
	if (EnableCheckBox) {
		EnableCheckBox->SetIsChecked(bEnabled);
		// 单选concept(路网/取名)已选中的那个不能取消，只能选别的来切换。
		const bool bRadioSelected = bEnabled && Config::IsUniqueConcept(TCHAR_TO_UTF8(*conceptKey));
		EnableCheckBox->SetIsEnabled(!bLockedOn && !bRadioSelected);
	}
	// 整行保持可用(参数输入框/详情按钮要能点)；被依赖且已勾选时只有勾选框锁死，名字变灰表示锁定。
	SetIsEnabled(true);
	if (ModIdLabel) ModIdLabel->SetRenderOpacity(bLockedOn ? 0.5f : 1.f);

	if (ArgsBox) {
		FString args;
		if (UGameInstance* gameInstance = GetGameInstance()) {
			if (UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>()) {
				args = bridge->GetModArgs(conceptKey, modId);
			}
		}
		ArgsBox->SetText(FText::FromString(args));
	}

	// 悬停提示：Slate对禁用(变灰)的控件照样显示ToolTip。没被依赖时不设提示。
	UWidget* tooltip = nullptr;
	FString dependencyText;
	if (bLocked && InDependents.Num() > 0) {
		dependencyText = TEXT("被以下内容依赖(必须启用)：\n") + FString::Join(InDependents, TEXT("\n"));
	}
	if (bConsumed && InConsumers.Num() > 0) {
		if (!dependencyText.IsEmpty()) dependencyText += TEXT("\n\n");
		dependencyText += TEXT("被以下mod消费(不启用也能开局，只是它们可能不会生成)：\n") + FString::Join(InConsumers, TEXT("\n"));
	}
	if (!dependencyText.IsEmpty()) {
		tooltip = BuildDependentsToolTip(dependencyText);
	}
	if (!tooltip && bEnabled && Config::IsUniqueConcept(TCHAR_TO_UTF8(*conceptKey))) {
		tooltip = BuildDependentsToolTip(TEXT("这类mod必须且只能启用一个，选择其它项来切换"));
	}
	SetToolTip(tooltip);
	if (EnableCheckBox) {
		EnableCheckBox->SetToolTip(tooltip);
	}
}

void UModCheckRowWidget::SetSelectRowData(const FString& InModId, bool bSelected, TFunction<void(const FString&)> InOnSelect) {
	modId = InModId;
	onSelect = MoveTemp(InOnSelect);
	onChanged = nullptr;
	// 单选行(主线剧情)没有参数可编辑。
	if (ArgsBox) ArgsBox->SetVisibility(ESlateVisibility::Collapsed);
	if (ArgsDetailButton) ArgsDetailButton->SetVisibility(ESlateVisibility::Collapsed);

	if (ModIdLabel) {
		ModIdLabel->SetText(FText::FromString(modId));
		if (!bDefaultLabelColorCaptured) {
			defaultLabelColor = ModIdLabel->GetColorAndOpacity();
			bDefaultLabelColorCaptured = true;
		}
		ModIdLabel->SetColorAndOpacity(defaultLabelColor);
	}
	if (EnableCheckBox) {
		EnableCheckBox->SetIsChecked(bSelected);
		EnableCheckBox->SetIsEnabled(!bSelected);
	}
	SetIsEnabled(true);
	UWidget* tooltip = bSelected ? BuildDependentsToolTip(TEXT("主线剧情必须且只能选一个，选择其它项来切换")) : nullptr;
	SetToolTip(tooltip);
	if (EnableCheckBox) EnableCheckBox->SetToolTip(tooltip);
}

UWidget* UModCheckRowWidget::BuildDependentsToolTip(const FString& Text) {
	// 自定义ToolTip控件(而不是SetToolTipText)才能改字号。UMG把自定义ToolTip包进一个没有背景的
	// SToolTip，所以背景和内边距要自己用UBorder补上。
	UBorder* border = NewObject<UBorder>(this);
	border->SetBrushColor(FLinearColor(0.02f, 0.02f, 0.02f, 0.95f));
	border->SetPadding(FMargin(10.f, 6.f));

	UTextBlock* label = NewObject<UTextBlock>(this);
	FSlateFontInfo font = label->GetFont();
	font.Size = kModRowToolTipFontSize;
	label->SetFont(font);
	label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	label->SetText(FText::FromString(Text));
	border->SetContent(label);
	return border;
}

void UModCheckRowWidget::HandleCheckChanged(bool bIsChecked) {
	if (onSelect) {
		// 单选行：只响应"勾上"，取消由禁用的勾选框挡住；回调里会刷新整个列表。
		if (bIsChecked) onSelect(modId);
		else if (EnableCheckBox) EnableCheckBox->SetIsChecked(true);
		return;
	}
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>()) {
			bridge->SetModEnabled(conceptKey, modId, bIsChecked);
		}
	}
	if (onChanged) {
		onChanged();
	}
}
