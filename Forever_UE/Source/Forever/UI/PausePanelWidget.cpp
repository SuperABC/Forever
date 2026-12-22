#include "UI/PausePanelWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Framework/CoreGuard.h"

#include "Input/ForeverKeyBindingSubsystem.h"
#include "UI/Settings/SettingsWidget.h"
#include "Mod/ForeverSaveSubsystem.h"
#include "Mod/ForeverModSubsystem.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"

#include "populace/citizen.h"
#include "society/society.h"
#include "society/ledger.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace {
	// 低于这个时间缩放就视为世界已经被别的系统停住(见OpenPanel)。
	constexpr float kPausedDilationThreshold = 0.01f;
}

void UPausePanelWidget::NativeConstruct() {
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);
	SetIsFocusable(true);

	if (SaveButton) SaveButton->OnClicked.AddDynamic(this, &UPausePanelWidget::HandleSaveClicked);
	if (LoadButton) LoadButton->OnClicked.AddDynamic(this, &UPausePanelWidget::HandleLoadClicked);
	if (CloseButton) CloseButton->OnClicked.AddDynamic(this, &UPausePanelWidget::HandleCloseClicked);
	if (ExitButton) ExitButton->OnClicked.AddDynamic(this, &UPausePanelWidget::HandleExitClicked);
	if (SettingsButton) SettingsButton->OnClicked.AddDynamic(this, &UPausePanelWidget::HandleSettingsClicked);
	if (MessageText) MessageText->SetVisibility(ESlateVisibility::Collapsed);
}

FReply UPausePanelWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	const FKey key = InKeyEvent.GetKey();
	// 开关键跟Controller上的TogglePause同一个(按配置)，Esc固定也能关。
	FKey toggleKey = EKeys::Tab;
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UForeverKeyBindingSubsystem* keyBindings = gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>()) {
			toggleKey = keyBindings->GetKey(TEXT("TogglePause"));
		}
	}
	if (key == toggleKey || key == EKeys::Escape) {
		ClosePanel();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void UPausePanelWidget::NativeTick(const FGeometry& MyGeometry, float DeltaTime) {
	Super::NativeTick(MyGeometry, DeltaTime);
	CORE_GUARD_BEGIN("UPausePanelWidget::NativeTick")
	if (IsOpen()) RefreshStatus();
	CORE_GUARD_END
}

void UPausePanelWidget::RefreshStatus() {
	if (!StatusText) return;
	// 一行一项：现金、存款、国债、股票、清醒度(特例，不和service挂钩)，然后每个服务大类一行"<显示名>：百分数"(按大类id排序)。
	// 都取玩家扮演的市民(开车坐车时也算)；取不到的显示"--"。
	FString money = TEXT("现金：--\n存款：--\n国债：--\n股票：--");
	FString sleepiness = TEXT("--");
	FString services;
	if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		const Citizen* citizen = framework->GetPlayerCitizen();
		if (citizen) sleepiness = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(citizen->GetSleepiness() * 100.f));
		// 四项都是被操控市民自己的资产(分)，股票按当前股价折算；随时能花的是现金+存款，见Core/society/economy.md"玩家参与经济"。
		if (Society* society = framework->GetSociety()) {
			if (citizen) {
				const Society::Account account = society->AccountOf(Holder::Of(citizen));
				money = FString::Printf(TEXT("现金：%.2f元\n存款：%.2f元\n国债：%.2f元\n股票：%.2f元"),
					account.cash / 100.0, account.deposit / 100.0, account.bond / 100.0, account.stock / 100.0);
			}
			const auto& categories = society->GetServiceCategories();
			for (size_t i = 0; i < categories.size(); i++) {
				float percent = 0.f;
				const FString value = society->GetPlayerServicePercent(citizen, i, percent)
					? FString::Printf(TEXT("%d%%"), FMath::RoundToInt(percent)) : FString(TEXT("--"));
				services += FString::Printf(TEXT("\n%s：%s"), UTF8_TO_TCHAR(categories[i].statusName.c_str()), *value);
			}
		}
	}
	StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n清醒度：%s%s"), *money, *sleepiness, *services)));
}

void UPausePanelWidget::RefreshGoals() {
	if (!GoalText) return;
	FString goals;
	CORE_GUARD_BEGIN("UPausePanelWidget::RefreshGoals")
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	if (UForeverStoryFrameworkComponent* storyFramework = framework ? framework->GetStoryFramework() : nullptr) {
		goals = UTF8_TO_TCHAR(storyFramework->GetActiveTasks().c_str());
		goals.TrimEndInline();
	}
	CORE_GUARD_END
	GoalText->SetText(FText::FromString(goals));
	// 没有任何写了goal的active里程碑：整块收起，不留空白。
	GoalText->SetVisibility(goals.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
}

void UPausePanelWidget::TogglePanel() {
	if (IsOpen()) ClosePanel();
	else OpenPanel();
}

void UPausePanelWidget::OpenPanel() {
	if (IsOpen()) return;
	// 暂停用全局时间缩放。建筑LOD冻结(ForeverBuildingFrameworkComponent)和谜题(PuzzleWidget)
	// 也用时间缩放=0，并且结束时会改回1——它们已经把时间停住的时候不允许打开暂停界面，
	// 否则它们结束时会把这里的暂停意外解除，关暂停界面时又会把它们的冻结解除。
	// UE会把时间缩放夹到WorldSettings的最小值(默认0.0001)，不是精确的0，所以按阈值判断。
	if (UGameplayStatics::GetGlobalTimeDilation(this) < kPausedDilationThreshold) return;

	SetVisibility(ESlateVisibility::Visible);
	if (MessageText) MessageText->SetVisibility(ESlateVisibility::Collapsed);
	RefreshGoals(); // 世界暂停期间里程碑不会变，打开时写一次就够
	previousDilation = UGameplayStatics::GetGlobalTimeDilation(this);
	UGameplayStatics::SetGlobalTimeDilation(this, 0.f);

	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = true;
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(playerController, this, EMouseLockMode::DoNotLock, false);
		SetKeyboardFocus();
	}
}

void UPausePanelWidget::ClosePanel() {
	if (!IsOpen()) return;

	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGlobalTimeDilation(this, previousDilation);

	AForeverPlayerController::RestoreGameInputOf(GetOwningPlayer());
}

void UPausePanelWidget::HandleSaveClicked() {
	UGameInstance* gameInstance = GetGameInstance();
	UForeverSaveSubsystem* saveSubsystem = gameInstance ? gameInstance->GetSubsystem<UForeverSaveSubsystem>() : nullptr;
	if (!saveSubsystem) return;

	FString error;
	bool ok = saveSubsystem->SaveWithDialog(error);
	RefocusSelf();
	if (ok) ShowMessage(TEXT("已保存"), false);
	else if (!error.IsEmpty()) ShowMessage(error, true);
	// 取消对话框：什么都不提示。
}

void UPausePanelWidget::HandleSettingsClicked() {
	// 游戏保持暂停；设置界面关掉后焦点回到暂停界面(它自己的开关键/Esc判断靠键盘焦点)。
	USettingsWidget::Open(this, SettingsWidgetClass, [weakThis = TWeakObjectPtr<UPausePanelWidget>(this)]() {
		if (UPausePanelWidget* panel = weakThis.Get()) panel->RefocusSelf();
	});
}

void UPausePanelWidget::HandleLoadClicked() {
	UGameInstance* gameInstance = GetGameInstance();
	UForeverSaveSubsystem* saveSubsystem = gameInstance ? gameInstance->GetSubsystem<UForeverSaveSubsystem>() : nullptr;
	if (!saveSubsystem) return;

	// 成功时RequestLoad已经发起OpenLevel，这个关卡(连同暂停状态和这个widget)随之销毁，
	// 新关卡的AForeverPlayerController::BeginPlay会把输入模式重置成Game Only，不用这里收尾。
	FString error;
	bool ok = saveSubsystem->LoadWithDialog(error);
	if (ok) return;
	RefocusSelf();
	if (!error.IsEmpty()) ShowMessage(error, true);
}

void UPausePanelWidget::HandleCloseClicked() {
	ClosePanel();
}

void UPausePanelWidget::HandleExitClicked() {
	// 先走一遍关闭流程把时间缩放/输入模式还原(暂停时时间缩放是0)，再切关卡：OpenLevel会销毁
	// 当前世界——所有Actor/组件随之销毁，AForeverFrameworkActor::EndPlay同步释放Core侧的
	// map/populace/society等对象，新关卡(菜单)的AForeverMenuController会重新接管输入。
	// 没有存档确认：和Tab关掉界面一样，没保存的进度直接丢弃。
	ClosePanel();
	ExitToMainMenu(this);
}

void UPausePanelWidget::ExitToMainMenu(UObject* worldContext) {
	if (!worldContext) return;
	// 时间缩放挂在关卡的WorldSettings上，切关卡本来就会丢；这里还原只是防止切关卡这一帧里还有东西按0缩放跑。
	UGameplayStatics::SetGlobalTimeDilation(worldContext, 1.f);
	// 命令行带了配置文件启动的：不回菜单，直接退出程序(见UForeverModSubsystem::IsCommandLineSession)。
	if (UForeverModSubsystem::IsCommandLineSession()) {
		UForeverModSubsystem::QuitCommandLineSession(worldContext, FString());
		return;
	}
	UGameplayStatics::OpenLevel(worldContext, FName(TEXT("/Game/Levels/Menu")));
}

void UPausePanelWidget::ShowMessage(const FString& message, bool bError) {
	if (bError) UE_LOG(LogTemp, Warning, TEXT("PausePanel: %s"), *message);
	if (MessageText) {
		MessageText->SetText(FText::FromString(message));
		MessageText->SetColorAndOpacity(FSlateColor(bError ? FLinearColor(1.f, 0.3f, 0.3f) : FLinearColor::White));
		MessageText->SetVisibility(ESlateVisibility::Visible);
	}
	else if (GEngine) {
		GEngine->AddOnScreenDebugMessage(202, 5.f, bError ? FColor::Red : FColor::Green, message);
	}
}

void UPausePanelWidget::RefocusSelf() {
	if (!IsOpen()) return;
	if (APlayerController* playerController = GetOwningPlayer()) {
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(playerController, this, EMouseLockMode::DoNotLock, false);
	}
	SetKeyboardFocus();
}
