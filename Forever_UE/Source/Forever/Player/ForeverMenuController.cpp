#include "ForeverMenuController.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/GameInstance.h"
#include "Framework/ForeverMemoryReport.h"
#include "Mod/ForeverModSubsystem.h"
#include "Mod/ForeverConfigBridgeSubsystem.h"
#include "UI/FadeSubsystem.h"
#include "UI/FadeWidget.h"
#include "UObject/UObjectGlobals.h"

void AForeverMenuController::BeginPlay()
{
	Super::BeginPlay();

	// 每次进入菜单(开局进来或从游戏里退出游戏回来)先强制GC，再打一行内存快照，反复进出几轮
	// 对比这一行就能看出有没有泄漏，见ForeverMemoryReport.md。
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	ForeverMemoryReport::Log(GetWorld(), TEXT("menu"));

	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UFadeSubsystem* fade = gameInstance->GetSubsystem<UFadeSubsystem>()) {
			if (fadeWidgetClass == nullptr) {
				UE_LOG(LogTemp, Warning, TEXT("AForeverMenuController: fadeWidgetClass未设置,按下开始/加载按钮时不会立刻变黑。"));
			}
			fade->RegisterWidgetClass(fadeWidgetClass);
		}

		// 命令行带了配置文件(Forever.exe <config路径>)：不显示菜单，直接用这份配置开局(只在进程里第一次进菜单时)。
		// 失败就打错误日志、弹框说明原因(无人值守时不弹)，以退出码1退出：不显示菜单，不给在菜单里改这份配置的机会。
		UForeverModSubsystem* modSubsystem = gameInstance->GetSubsystem<UForeverModSubsystem>();
		UForeverConfigBridgeSubsystem* bridge = gameInstance->GetSubsystem<UForeverConfigBridgeSubsystem>();
		if (modSubsystem && bridge && modSubsystem->ConsumeCommandLineStart()) {
			FString failure;
			if (bridge->StartGameWithCommandLineConfig(failure)) return;
			UE_LOG(LogTemp, Error, TEXT("AForeverMenuController: 用命令行配置文件%s开局失败"), *UForeverModSubsystem::GetCommandLineConfigPath());
			UForeverModSubsystem::QuitCommandLineSession(this, FString::Printf(TEXT("开局失败：\n%s"), *failure));
			return;
		}
	}

	if (startMenuWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverMenuController: startMenuWidgetClass未设置,跳过主菜单创建。"));
		return;
	}

	if (UUserWidget* startMenu = CreateWidget<UUserWidget>(this, startMenuWidgetClass)) {
		startMenu->AddToViewport();

		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(this, startMenu, EMouseLockMode::DoNotLock, false);
		bShowMouseCursor = true;
	}
}
