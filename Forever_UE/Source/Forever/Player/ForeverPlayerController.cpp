#include "ForeverPlayerController.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"

#include "Input/ForeverKeyBindingSubsystem.h"
#include "UI/MeetOptionWidget.h"
#include "UI/SectionSpeakingWidget.h"
#include "UI/BackgroundSpeakingWidget.h"
#include "UI/SectionOptionWidget.h"
#include "UI/PuzzleWidget.h"
#include "UI/ShopWidget.h"
#include "UI/PhoneWidget.h"
#include "UI/InventoryWidget.h"
#include "UI/MapWidget.h"
#include "UI/PausePanelWidget.h"
#include "UI/ThrowListWidget.h"
#include "UI/DialogHistoryWidget.h"
#include "UI/FadeSubsystem.h"
#include "UI/FadeWidget.h"
#include "UI/DeathWidget.h"
#include "UI/ModWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Framework/ForeverDeathFrameworkComponent.h"
#include "Player/ForeverIdentifyComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "Element/BuildingElement.h"
#include "Kismet/GameplayStatics.h"
#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "map/green.h"
#include "player/player.h"

AForeverPlayerController::AForeverPlayerController() {
	identifyComponent = CreateDefaultSubobject<UForeverIdentifyComponent>(TEXT("IdentifyComponent"));
}

void AForeverPlayerController::OnPossess(APawn* inPawn) {
	Super::OnPossess(inPawn);
	// 切换操控（上下车、换人）后导航线要按新Pawn重新规划；没有活动导航时RefreshGuide什么都不做。
	if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		if (UForeverTrafficFrameworkComponent* traffic = framework->GetTrafficFramework()) traffic->RefreshGuide();
	}
	// 换Pawn不产生新的Begin/EndOverlap：电梯触发盒按新Pawn重新判定，旧Pawn(比如下车后留在电梯里的车)弹的选项要收起。
	ABuildingElement::SyncElevatorOptionsForPlayer();
}

void AForeverPlayerController::TestNavigate() {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Map* map = framework ? framework->GetMap() : nullptr;
	::Player* corePlayer = framework ? framework->GetPlayer() : nullptr;
	UForeverTrafficFrameworkComponent* traffic = framework ? framework->GetTrafficFramework() : nullptr;
	if (!map || !traffic || !corePlayer) return;

	// 所有带活动圆的绿化区(不看是哪个绿化mod)里随机取一个，设成导航目标(圆和圆内终点由交通组件随机)；找不到就跳过。
	TArray<Green*> candidates;
	for (Green* green : map->GetGreens()) {
		if (green && !green->GetCircles().empty()) candidates.Add(green);
	}
	if (candidates.Num() == 0) {
		UE_LOG(LogTemp, Warning, TEXT("TestNavigate: 没有带活动圆的绿化区，跳过"));
		return;
	}
	// 这里是UE层的测试入口，不走Core的确定性随机。
	Green* target = candidates[FMath::RandRange(0, candidates.Num() - 1)];
	UE_LOG(LogTemp, Log, TEXT("TestNavigate: 导航到绿化 %s(%d个绿化候选)"), UTF8_TO_TCHAR(target->GetAddress().c_str()), candidates.Num());
	corePlayer->SetNavigationTarget(target->GetAddress());
	traffic->SyncNavigationTarget();
}

#include "Misc/App.h"

void AForeverPlayerController::Tick(float DeltaSeconds) {
	Super::Tick(DeltaSeconds);
	// 用不受时间缩放影响的真实帧时长：暂停/跳时间冻结世界时，后台App(音乐)照常跑。
	if (phoneWidget) phoneWidget->TickHidden(FApp::GetDeltaTime());
	// 所有者Actor已经销毁的mod界面跟着关掉。
	if (modWidgets.Num() > 0) {
		RemoveModWidgets([](const UModWidget* widget) { return widget->HadOwner() && !widget->GetOwnerActor(); });
	}
}

void AForeverPlayerController::BeginPlay() {
	Super::BeginPlay();
	InitializeOnce();
}

void AForeverPlayerController::InitializeOnce() {
	// 打包版里FrameworkActor的BeginPlay(含game_start广播)先于本Controller的BeginPlay，所以这里做成幂等函数，两边都调(见md)。
	if (bInitialized) return;
	bInitialized = true;

	// 菜单关卡留下的UI Only+鼠标指针状态挂在ViewportClient/LocalPlayer上，不会随旧Controller销毁还原，必须显式重置。
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;

	// 全局热键的动态Context常驻加在Controller上，Pawn侧不重复加(见md)。
	if (UEnhancedInputLocalPlayerSubsystem* subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) {
		if (UGameInstance* gameInstance = GetGameInstance()) {
			if (UForeverKeyBindingSubsystem* keyBindings = gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>()) {
				subsystem->AddMappingContext(keyBindings->GetBindingContext(), 0);
			}
		}
	}

	if (meetOptionWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: meetOptionWidgetClass未设置,跳过MeetOption创建。"));
	}
	else if ((meetOptionWidget = CreateWidget<UMeetOptionWidget>(this, meetOptionWidgetClass)) != nullptr) {
		meetOptionWidget->AddToViewport();
	}

	if (sectionSpeakingWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: sectionSpeakingWidgetClass未设置,跳过SectionSpeaking创建。"));
	}
	else if ((sectionSpeakingWidget = CreateWidget<USectionSpeakingWidget>(this, sectionSpeakingWidgetClass)) != nullptr) {
		sectionSpeakingWidget->AddToViewport();
		sectionSpeakingWidget->HideLine();
	}

	if (backgroundSpeakingWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: backgroundSpeakingWidgetClass未设置,跳过BackgroundSpeaking创建。"));
	}
	else if ((backgroundSpeakingWidget = CreateWidget<UBackgroundSpeakingWidget>(this, backgroundSpeakingWidgetClass)) != nullptr) {
		backgroundSpeakingWidget->AddToViewport();
		backgroundSpeakingWidget->HideLine();
	}

	if (sectionOptionWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: sectionOptionWidgetClass未设置,跳过SectionOption创建。"));
	}
	else if ((sectionOptionWidget = CreateWidget<USectionOptionWidget>(this, sectionOptionWidgetClass)) != nullptr) {
		sectionOptionWidget->AddToViewport();
		sectionOptionWidget->HideOptions();
	}

	if (puzzleWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: puzzleWidgetClass未设置,跳过PuzzleWidget创建。"));
	}
	else if ((puzzleWidget = CreateWidget<UPuzzleWidget>(this, puzzleWidgetClass)) != nullptr) {
		puzzleWidget->AddToViewport();
	}

	if (shopWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: shopWidgetClass未设置,跳过ShopWidget创建。"));
	}
	else if ((shopWidget = CreateWidget<UShopWidget>(this, shopWidgetClass)) != nullptr) {
		shopWidget->AddToViewport();
	}

	if (phoneWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: phoneWidgetClass未设置,跳过PhoneWidget创建。"));
	}
	else if ((phoneWidget = CreateWidget<UPhoneWidget>(this, phoneWidgetClass)) != nullptr) {
		phoneWidget->AddToViewport();
	}

	if (inventoryWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: inventoryWidgetClass未设置,跳过InventoryWidget创建。"));
	}
	else if ((inventoryWidget = CreateWidget<UInventoryWidget>(this, inventoryWidgetClass)) != nullptr) {
		inventoryWidget->AddToViewport();
	}

	if (mapWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: mapWidgetClass未设置,跳过MapWidget创建。"));
	}
	else if ((mapWidget = CreateWidget<UMapWidget>(this, mapWidgetClass)) != nullptr) {
		mapWidget->AddToViewport();
	}

	if (pauseWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: pauseWidgetClass未设置,跳过PausePanel创建。"));
	}
	else if ((pauseWidget = CreateWidget<UPausePanelWidget>(this, pauseWidgetClass)) != nullptr) {
		// ZOrder比其它常驻Widget高，暂停界面盖在最上面。
		pauseWidget->AddToViewport(10);
	}

	if (deathWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: deathWidgetClass未设置,跳过DeathWidget创建(死亡后没有结算界面,慢镜头完直接复活)。"));
	}
	else if ((deathWidget = CreateWidget<UDeathWidget>(this, deathWidgetClass)) != nullptr) {
		// 在暂停界面(10)之下、其它常驻界面之上。
		deathWidget->AddToViewport(9);
	}

	if (throwListWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: throwListWidgetClass未设置,跳过ThrowList创建(长按3不会弹出列表)。"));
	}
	else if ((throwListWidget = CreateWidget<UThrowListWidget>(this, throwListWidgetClass)) != nullptr) {
		throwListWidget->AddToViewport(5);
	}

	if (dialogHistoryWidgetClass == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: dialogHistoryWidgetClass未设置,跳过DialogHistory创建(H键不会打开对话历史)。"));
	}
	else if ((dialogHistoryWidget = CreateWidget<UDialogHistoryWidget>(this, dialogHistoryWidgetClass)) != nullptr) {
		dialogHistoryWidget->AddToViewport();
	}

	// 菜单按下开始/加载时已经变黑并盖到这里；这里登记类并保证黑着(编辑器直接PIE时补一个)。
	if (UGameInstance* gameInstance = GetGameInstance()) {
		if (UFadeSubsystem* fade = gameInstance->GetSubsystem<UFadeSubsystem>()) {
			if (fadeWidgetClass == nullptr) {
				UE_LOG(LogTemp, Warning, TEXT("AForeverPlayerController: fadeWidgetClass未设置,可能没有开局黑屏。"));
			}
			fade->RegisterWidgetClass(fadeWidgetClass);
			fade->EnsureBlack();
		}
	}
}

void AForeverPlayerController::SetupInputComponent() {
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* enhancedInput = Cast<UEnhancedInputComponent>(InputComponent)) {
		if (UGameInstance* gameInstance = GetGameInstance()) {
			if (UForeverKeyBindingSubsystem* keyBindings = gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>()) {
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("TogglePhone")), ETriggerEvent::Started, this, &AForeverPlayerController::TogglePhone);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("ToggleInventory")), ETriggerEvent::Started, this, &AForeverPlayerController::ToggleInventory);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("ToggleMap")), ETriggerEvent::Started, this, &AForeverPlayerController::ToggleMap);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("CloseMap")), ETriggerEvent::Started, this, &AForeverPlayerController::HandleCloseMap);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("TogglePause")), ETriggerEvent::Started, this, &AForeverPlayerController::TogglePause);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("ToggleDialogHistory")), ETriggerEvent::Started, this, &AForeverPlayerController::ToggleDialogHistory);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("TestNavigate")), ETriggerEvent::Started, this, &AForeverPlayerController::TestNavigate);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("Identify")), ETriggerEvent::Started, this, &AForeverPlayerController::EnterIdentify);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("Identify")), ETriggerEvent::Completed, this, &AForeverPlayerController::ExitIdentify);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("ShowCursor")), ETriggerEvent::Started, this, &AForeverPlayerController::BeginShowCursor);
				enhancedInput->BindAction(keyBindings->GetAction(TEXT("ShowCursor")), ETriggerEvent::Completed, this, &AForeverPlayerController::EndShowCursor);
			}
		}
	}
}

bool AForeverPlayerController::IsPlayerDead() const {
	const AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	const UForeverDeathFrameworkComponent* death = framework ? framework->GetDeathFramework() : nullptr;
	return death && death->IsPlayerDead();
}

void AForeverPlayerController::CloseGameplayPanels() {
	if (phoneWidget && phoneWidget->IsVisible()) phoneWidget->TogglePhone();
	if (inventoryWidget && inventoryWidget->IsVisible()) inventoryWidget->TogglePanel();
	if (mapWidget && mapWidget->IsVisible()) mapWidget->CloseMap();
	if (throwListWidget && throwListWidget->IsOpen()) throwListWidget->Close();
	// 对话历史打开时把世界时间缩放置0，同商店，必须在死亡慢镜头设时间缩放之前关。
	if (dialogHistoryWidget && dialogHistoryWidget->IsOpen()) dialogHistoryWidget->ClosePanel();
	if (identifyComponent && identifyComponent->IsActive()) identifyComponent->Exit();
	// 商店和小游戏打开时把世界时间缩放置0，关掉时还原成打开前的值——必须在死亡慢镜头设时间缩放之前关。
	// 小游戏是取消(不发puzzle_result)，不是正常结束。
	if (shopWidget && shopWidget->IsOpen()) shopWidget->CloseShop();
	if (puzzleWidget && puzzleWidget->IsRunning()) puzzleWidget->CancelPuzzle();
	// mod的独占界面一起关(HUD那种不独占的留着，跟着它的所有者走)。
	RemoveModWidgets([](const UModWidget* widget) { return widget->IsModal(); });
}

void AForeverPlayerController::EnterIdentify() {
	if (IsPlayerDead()) return;
	if (identifyComponent) identifyComponent->Enter();
}

void AForeverPlayerController::ExitIdentify() {
	if (identifyComponent) identifyComponent->Exit();
}

void AForeverPlayerController::BeginShowCursor() {
	// 面板/对话/独占mod界面开着时鼠标本来就在，不管(松开时也就不用恢复)。
	if (bShowMouseCursor) return;
	bAltCursor = true;
	bShowMouseCursor = true;
	// 不指定焦点控件：键盘仍然走游戏(按着Alt照样能走路开车)；鼠标没被视口捕获，视角不跟着转，可以去点界面。
	FInputModeGameAndUI mode;
	mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	mode.SetHideCursorDuringCapture(false);
	SetInputMode(mode);
}

void AForeverPlayerController::EndShowCursor() {
	if (!bAltCursor) return;
	bAltCursor = false;
	// 按着Alt期间打开了面板，或者玩家死了：输入归它们管。
	if (IsPanelShown() || IsPlayerDead()) return;
	RestoreGameInput();
}

void AForeverPlayerController::RestoreGameInput() {
	bAltCursor = false;
	for (int32 index = modWidgets.Num() - 1; index >= 0; --index) {
		UModWidget* widget = modWidgets[index];
		if (widget && widget->IsModal()) {
			ApplyModalModInput(widget);
			return;
		}
	}
	// 光改SetInputMode不够：UI期间点击会把Slate焦点转到按钮上，焦点留在UI时Look收不到鼠标移动，要显式抢回游戏视口。
	bShowMouseCursor = false;
	UWidgetBlueprintLibrary::SetInputMode_GameOnly(this);
	UWidgetBlueprintLibrary::SetFocusToGameViewport();
}

void AForeverPlayerController::RestoreGameInputOf(APlayerController* playerController) {
	if (!playerController) return;
	if (AForeverPlayerController* forever = Cast<AForeverPlayerController>(playerController)) {
		forever->RestoreGameInput();
		return;
	}
	playerController->bShowMouseCursor = false;
	UWidgetBlueprintLibrary::SetInputMode_GameOnly(playerController);
	UWidgetBlueprintLibrary::SetFocusToGameViewport();
}

void AForeverPlayerController::ApplyModalModInput(UModWidget* widget) {
	// 游戏输入不屏蔽(车还能开)，只是鼠标点击和有焦点的控件先拿到输入。
	bShowMouseCursor = true;
	UWidget* focus = widget ? widget->GetInitialFocusWidget() : nullptr;
	FInputModeGameAndUI mode;
	mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	mode.SetHideCursorDuringCapture(false);
	if (focus) mode.SetWidgetToFocus(focus->TakeWidget());
	SetInputMode(mode);
	// 光SetInputMode不一定拿得到焦点(同PuzzleWidget)，再显式设一次。
	if (focus) focus->SetUserFocus(this);
}

void AForeverPlayerController::TogglePhone() {
	if (IsPlayerDead()) return;
	if (phoneWidget) phoneWidget->TogglePhone();
}

void AForeverPlayerController::ToggleInventory() {
	if (IsPlayerDead()) return;
	if (inventoryWidget) inventoryWidget->TogglePanel();
}

void AForeverPlayerController::ToggleMap() {
	if (IsPlayerDead()) return;
	if (mapWidget) mapWidget->ToggleMap();
}

void AForeverPlayerController::ToggleDialogHistory() {
	if (!dialogHistoryWidget || IsPlayerDead()) return;
	if (dialogHistoryWidget->IsOpen()) {
		dialogHistoryWidget->ClosePanel();
		return;
	}
	if (IsPanelShown() || HasModalModWidget()) return;
	dialogHistoryWidget->OpenPanel();
}

void AForeverPlayerController::HandleCloseMap() {
	if (mapWidget) mapWidget->CloseMap();
}

void AForeverPlayerController::TogglePause() {
	if (!pauseWidget || IsPlayerDead()) return;
	if (pauseWidget->IsOpen()) {
		pauseWidget->ClosePanel();
		return;
	}

	if (IsPanelShown() || HasModalModWidget()) return;
	pauseWidget->OpenPanel();
}

bool AForeverPlayerController::IsPanelShown() const {
	auto isShown = [](const UUserWidget* widget) { return widget && widget->IsVisible(); };
	return isShown(mapWidget) || isShown(phoneWidget) || isShown(inventoryWidget) || isShown(puzzleWidget) || isShown(shopWidget)
		|| isShown(sectionSpeakingWidget) || isShown(sectionOptionWidget) || isShown(throwListWidget) || isShown(dialogHistoryWidget)
		|| (pauseWidget && pauseWidget->IsOpen());
}

UModWidget* AForeverPlayerController::ShowModWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass, bool bModal, const FString& scriptKey) {
	if (!widgetClass || !IsLocalController()) return nullptr;
	for (UModWidget* shown : modWidgets) {
		if (shown && shown->GetClass() == widgetClass.Get() && shown->GetOwnerActor() == owner) return shown;
	}
	UModWidget* widget = CreateWidget<UModWidget>(this, widgetClass);
	if (!widget) return nullptr;
	widget->SetupModWidget(owner, scriptKey, bModal);
	// 独占的盖在不独占的(HUD/准星)上面；ZOrder取负数，都压在主程序自己的界面(默认0)下面。
	widget->AddToViewport(bModal ? -10 : -20);
	modWidgets.Add(widget);

	if (bModal) {
		bAltCursor = false;
		ApplyModalModInput(widget);
	}
	return widget;
}

void AForeverPlayerController::HideModWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass) {
	if (!widgetClass) return;
	RemoveModWidgets([&](const UModWidget* widget) { return widget->GetClass() == widgetClass.Get() && widget->GetOwnerActor() == owner; });
}

void AForeverPlayerController::HideModWidgetsOfClass(TSubclassOf<UModWidget> widgetClass) {
	if (!widgetClass) return;
	RemoveModWidgets([&](const UModWidget* widget) { return widget->GetClass() == widgetClass.Get(); });
}

void AForeverPlayerController::HideModWidgetsOwnedBy(AActor* owner) {
	if (!owner) return;
	RemoveModWidgets([&](const UModWidget* widget) { return widget->GetOwnerActor() == owner; });
}

void AForeverPlayerController::CloseModWidget(UModWidget* widget) {
	if (!widget) return;
	RemoveModWidgets([&](const UModWidget* shown) { return shown == widget; });
	// 不在表里的(不是通过这里显示的)也照样从屏幕上拿掉。
	if (widget->IsInViewport()) widget->RemoveFromParent();
}

bool AForeverPlayerController::HasModalModWidget() const {
	for (const UModWidget* widget : modWidgets) {
		if (widget && widget->IsModal()) return true;
	}
	return false;
}

void AForeverPlayerController::RemoveModWidgets(TFunctionRef<bool(const UModWidget*)> match) {
	bool bRemovedModal = false;
	for (int32 index = modWidgets.Num() - 1; index >= 0; --index) {
		UModWidget* widget = modWidgets[index];
		if (widget && !match(widget)) continue;
		modWidgets.RemoveAt(index);
		if (!widget) continue;
		bRemovedModal |= widget->IsModal();
		widget->RemoveFromParent();
	}
	// 最后一个独占界面关了：鼠标和焦点还给游戏。主程序自己的面板开着时输入归它们管，不动。
	if (bRemovedModal && !HasModalModWidget() && !IsPanelShown()) RestoreGameInput();
}
