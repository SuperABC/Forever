#include "UI/InventoryWidget.h"
#include "Player/ForeverPlayerController.h"
#include "UI/AssetButtonWidget.h"

#include "Components/ScrollBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Framework/Application/SlateApplication.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/CoreGuard.h"
#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Framework/ForeverUISubsystem.h"
#include "Player/ForeverCharacter.h"
#include "Player/ForeverThrowableComponent.h"
#include "Player/ForeverPlacementComponent.h"

#include "player/player.h"
#include "player/asset.h"
#include "populace/citizen.h"
#include "map/room.h"

namespace {

	constexpr EInvZone kSlotZones[] = {
		EInvZone::LeftShoulder, EInvZone::RightShoulder, EInvZone::LeftHand, EInvZone::RightHand, EInvZone::Back,
	};

	// 进入过的容器栈只存名字。刷新时从栈底起逐层按名字重新查找并确认还在上一层里，
	// 找不到/换了对象就截断到这里；不会留下悬空Asset*。
	void TrimStack(TArray<FString>& stack, Player* player, TFunctionRef<bool(Asset*, Asset*)> inBase) {
		for (int32 i = 0; i < stack.Num(); ++i) {
			Asset* asset = InventoryTransfer::FindLiveAsset(player, stack[i]);
			if (!asset || !asset->IsContainer()) {
				stack.SetNum(i);
				return;
			}
			if (i == 0) {
				if (!inBase(asset, nullptr)) { stack.SetNum(i); return; }
			}
			else {
				Asset* parent = InventoryTransfer::FindLiveAsset(player, stack[i - 1]);
				bool found = false;
				if (parent) {
					const auto& contents = parent->GetContents();
					auto it = contents.find(TCHAR_TO_UTF8(*stack[i]));
					found = it != contents.end() && it->second == asset;
				}
				if (!found) { stack.SetNum(i); return; }
			}
		}
	}

	void SortAssets(TArray<Asset*>& assets) {
		assets.Sort([](const Asset& a, const Asset& b) {
			if (a.GetType() != b.GetType()) return a.GetType() < b.GetType();
			return a.GetName() < b.GetName();
		});
	}

}

Player* UInventoryWidget::GetPlayer() const {
	if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		return framework->GetPlayer();
	}
	return nullptr;
}

UForeverAssetFrameworkComponent* UInventoryWidget::GetAssetFramework() const {
	if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		return framework->GetAssetFramework();
	}
	return nullptr;
}

FString UInventoryWidget::SlotName(EInvZone zone) {
	switch (zone) {
	case EInvZone::LeftShoulder: return TEXT("LeftShoulder");
	case EInvZone::RightShoulder: return TEXT("RightShoulder");
	case EInvZone::LeftHand: return TEXT("LeftHand");
	case EInvZone::RightHand: return TEXT("RightHand");
	case EInvZone::Back: return TEXT("BackPack");
	default: return FString();
	}
}

FString UInventoryWidget::DescribeAsset(const Asset* asset, int amount) {
	FString label = UTF8_TO_TCHAR(asset->GetDisplayName().c_str());
	if (amount != 1) label += FString::Printf(TEXT(" x%d"), amount);
	if (asset->IsContainer()) label += TEXT(" [容器]");
	return label;
}

UButton* UInventoryWidget::SlotButton(EInvZone zone) const {
	switch (zone) {
	case EInvZone::LeftShoulder: return LeftShoulderButton;
	case EInvZone::RightShoulder: return RightShoulderButton;
	case EInvZone::LeftHand: return LeftHandButton;
	case EInvZone::RightHand: return RightHandButton;
	case EInvZone::Back: return BackPackButton;
	default: return nullptr;
	}
}

Asset* UInventoryWidget::GetSlotAsset(EInvZone zone) const {
	Player* player = GetPlayer();
	if (!player || !InventoryTransfer::IsSlot(zone)) return nullptr;
	return player->GetByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(zone)));
}

bool UInventoryWidget::FindSlotAt(const FVector2D& screenPosition, EInvZone& outZone) const {
	for (EInvZone zone : kSlotZones) {
		UButton* button = SlotButton(zone);
		if (button && button->IsVisible() && button->GetCachedGeometry().IsUnderLocation(screenPosition)) {
			outZone = zone;
			return true;
		}
	}
	return false;
}

Asset* UInventoryWidget::ResolveBodyContainer() const {
	if (bodyContainerStack.Num() > 0) return InventoryTransfer::FindLiveAsset(GetPlayer(), bodyContainerStack.Last());
	Asset* slotAsset = GetSlotAsset(currentSlot);
	return (slotAsset && slotAsset->IsContainer()) ? slotAsset : nullptr;
}

Asset* UInventoryWidget::ResolveRoomContainer() const {
	return roomContainerStack.Num() > 0 ? InventoryTransfer::FindLiveAsset(GetPlayer(), roomContainerStack.Last()) : nullptr;
}

Asset* UInventoryWidget::ResolveNearbyContainer() const {
	return nearbyContainerStack.Num() > 0 ? InventoryTransfer::FindLiveAsset(GetPlayer(), nearbyContainerStack.Last()) : nullptr;
}

FString UInventoryWidget::BuildBreadcrumb(const FString& root, const TArray<FString>& stack) const {
	FString text = root;
	for (const FString& containerName : stack) {
		Asset* container = InventoryTransfer::FindLiveAsset(GetPlayer(), containerName);
		text += TEXT(" > ") + (container ? FString(UTF8_TO_TCHAR(container->GetDisplayName().c_str())) : containerName);
	}
	return text;
}

Asset* UInventoryWidget::ResolveRowAsset(const UAssetButtonWidget* row) const {
	if (!row || row->IsBackRow() || row->GetAssetName().IsEmpty()) return nullptr;
	FInvSource source;
	source.zone = row->GetZone();
	source.assetName = row->GetAssetName();
	source.parentName = row->GetParentName();
	Asset* asset = nullptr;
	Asset* parent = nullptr;
	return InventoryTransfer::ResolveSource(GetPlayer(), source, asset, parent) ? asset : nullptr;
}

void UInventoryWidget::NativeConstruct() {
	Super::NativeConstruct();
	// 打开背包时控制器切UIOnly输入模式并给这个面板焦点，不开可聚焦会报"Attempting to focus Non-Focusable widget"。
	SetIsFocusable(true);

	// 槽位按钮只负责外观：鼠标事件让它直接落到整个面板上，由面板按位置判断点中/拖中了哪个槽位
	// (SButton会吞掉按下事件，拖拽检测和松手落点都到不了这一层)。
	for (EInvZone zone : kSlotZones) {
		if (UButton* button = SlotButton(zone)) {
			slotStyles[static_cast<int32>(zone)].Capture(button); // 先记下WBP里配置的样式
			button->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	if (UseButton) UseButton->OnClicked.AddDynamic(this, &UInventoryWidget::HandleUse);
	if (PlaceButton) PlaceButton->OnClicked.AddDynamic(this, &UInventoryWidget::HandlePlace);
	if (CloseButton) CloseButton->OnClicked.AddDynamic(this, &UInventoryWidget::HandleClose);

	SetVisibility(ESlateVisibility::Collapsed); // 默认不显示，没按B就不弹出
}

void UInventoryWidget::TogglePanel() {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::TogglePanel")
	if (GetVisibility() == ESlateVisibility::Visible) ClosePanel();
	else InitPanel();
	CORE_BOUNDARY_GUARD_END
}

void UInventoryWidget::InitPanel() {
	UForeverUISubsystem* ui = UForeverUISubsystem::Get(this);
	if (ui && !ui->CanOpen(this)) return;
	CancelPress(); // 上一次拖拽可能因切窗口丢了松开事件，重新打开前先清干净
	SetVisibility(ESlateVisibility::Visible);

	currentSlot = EInvZone::Back;
	bodyContainerStack.Empty();
	roomContainerStack.Empty();
	nearbyContainerStack.Empty();
	bSlotPressed = false;
	ClearSelect();
	if (MessageText) MessageText->SetText(FText::GetEmpty());
	RefreshAll();

	if (ui) {
		ui->PushPanel(this, EForeverUIInputMode::UIOnly);
		ui->BindPanelKeys(this, FName(TEXT("ToggleInventory")), NAME_None, NAME_None, true, [this]() { ClosePanel(); });
	}
}

void UInventoryWidget::ClosePanel() {
	CancelPress(); // 玩家死亡等路径会直接关闭面板：拖拽框不能留着盖住死亡界面
	SetVisibility(ESlateVisibility::Collapsed);
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);
}

void UInventoryWidget::ClickSlot(EInvZone zone) {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::ClickSlot")
	currentSlot = zone;
	bodyContainerStack.Empty();
	ClearSelect();
	RefreshBody();
	CORE_BOUNDARY_GUARD_END
}

void UInventoryWidget::ClearSelect() {
	if (UAssetButtonWidget* row = selectedBody.Get()) row->SetRowSelected(false);
	if (UAssetButtonWidget* row = selectedOther.Get()) row->SetRowSelected(false);
	selectedBody = nullptr;
	selectedOther = nullptr;
	UpdateUseButton();
}

Asset* UInventoryWidget::GetUseTarget() const {
	if (UAssetButtonWidget* row = selectedBody.Get()) return ResolveRowAsset(row);
	return GetSlotAsset(currentSlot);
}

void UInventoryWidget::UpdateUseButton() {
	if (UseButton) {
		Asset* target = GetUseTarget();
		const bool bUsable = target && target->IsUsable() && target->GetCount() > 0;
		UseButton->SetVisibility(bUsable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	UpdatePlaceButton();
}

void UInventoryWidget::UpdatePlaceButton() {
	if (!PlaceButton) return;
	Player* player = GetPlayer();
	Asset* target = GetUseTarget();
	const bool bDirectHand = player && target && (player->GetLeftHand() == target || player->GetRightHand() == target);
	const bool bCanPlace = bDirectHand && target->GetCount() == 1
		&& (target->GetMobility() == AssetMobility::Object || target->GetMobility() == AssetMobility::Fixture);
	PlaceButton->SetVisibility(bCanPlace ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UInventoryWidget::SelectRow(UAssetButtonWidget* row) {
	if (!row || row->IsBackRow()) return;

	if (row->GetZone() == EInvZone::Container) {
		if (UAssetButtonWidget* prev = selectedBody.Get()) prev->SetRowSelected(false);
		selectedBody = row;
	} else {
		if (UAssetButtonWidget* prev = selectedOther.Get()) prev->SetRowSelected(false);
		selectedOther = row;
	}
	row->SetRowSelected(true);
	UpdateUseButton();
}

void UInventoryWidget::ShowMessage(const FString& text) {
	if (MessageText) {
		MessageText->SetText(FText::FromString(text));
	} else if (GEngine) {
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow, text);
	}
}

void UInventoryWidget::RefreshAll() {
	Player* player = GetPlayer();
	if (player) {
		// 拖拽可能把进入过的容器移走或销毁(合并)，先把失效的栈截断，再刷新各列表。
		Asset* slotAsset = GetSlotAsset(currentSlot);
		TrimStack(bodyContainerStack, player, [slotAsset](Asset* a, Asset*) {
			if (!slotAsset || !slotAsset->IsContainer()) return false;
			auto it = slotAsset->GetContents().find(a->GetName());
			return it != slotAsset->GetContents().end() && it->second == a;
		});
		TrimStack(roomContainerStack, player, [player](Asset* a, Asset*) {
			Room* room = player->GetCurrentRoom();
			if (!room) return false;
			auto it = room->GetAssets().find(a->GetName());
			return it != room->GetAssets().end() && it->second == a;
		});
		TrimStack(nearbyContainerStack, player, [player](Asset* a, Asset*) {
			auto it = player->GetWorldAssets().find(a->GetName());
			return it != player->GetWorldAssets().end() && it->second.asset == a;
		});
	}

	RefreshSlots();
	RefreshBody();
	RefreshRoom();
	RefreshNearby();
	UpdateUseButton();
}

void UInventoryWidget::RefreshSlots() {
	Player* player = GetPlayer();
	for (EInvZone zone : kSlotZones) {
		UButton* button = SlotButton(zone);
		UTextBlock* text = button ? Cast<UTextBlock>(button->GetChildAt(0)) : nullptr;
		if (!text) continue;

		int32 index = static_cast<int32>(zone);
		if (!bSlotLabelsCaptured) slotBaseLabels[index] = text->GetText().ToString();

		// 槽位按钮尺寸有限，有物品时只显示物品内容，空槽位才显示WBP里原来的部位标签。
		FString label = slotBaseLabels[index];
		if (Asset* asset = player ? GetSlotAsset(zone) : nullptr) {
			label = DescribeAsset(asset, asset->GetCount());
		}
		text->SetText(FText::FromString(label));
	}
	bSlotLabelsCaptured = true;
}

void UInventoryWidget::FillList(UScrollBox* list, TArray<TObjectPtr<UAssetButtonWidget>>& pool, EInvZone zone,
	Asset* parent, bool bBack, const TArray<Asset*>& assets) {
	if (!list || !AssetButtonClass) return;

	// 行对象复用：刷新只重新Setup，不反复CreateWidget(附近的物品可能有很多)。
	int32 needed = assets.Num() + (bBack ? 1 : 0);
	while (pool.Num() < needed) {
		UAssetButtonWidget* row = CreateWidget<UAssetButtonWidget>(this, AssetButtonClass);
		if (!row) break;
		list->AddChild(row);
		pool.Add(row);
	}

	int32 index = 0;
	if (bBack && index < pool.Num()) {
		pool[index]->SetupAsBack(this, zone);
		pool[index]->SetVisibility(ESlateVisibility::Visible);
		++index;
	}
	for (Asset* asset : assets) {
		if (index >= pool.Num()) break;
		pool[index]->Setup(this, asset, zone, parent);
		pool[index]->SetVisibility(ESlateVisibility::Visible);
		++index;
	}
	for (; index < pool.Num(); ++index) pool[index]->SetVisibility(ESlateVisibility::Collapsed);
}

void UInventoryWidget::RefreshBody() {
	// 背包没有变化事件，所有放入/取出/使用/丢弃之后都会走到这里——顺便刷新投掷物缓存，
	// 激活的投掷物被拿走/用完时也能及时切换。
	if (AForeverCharacter* character = Cast<AForeverCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0))) {
		if (UForeverThrowableComponent* throwable = character->GetThrowableComponent()) throwable->Refresh();
	}

	selectedBody = nullptr;

	TArray<Asset*> assets;
	Asset* container = ResolveBodyContainer();
	if (container) {
		for (const auto& [name, asset] : container->GetContents()) if (asset && asset->GetCount() > 0) assets.Add(asset);
		SortAssets(assets);
	}
	FillList(BodyList, bodyPool, EInvZone::Container, container, bodyContainerStack.Num() > 0, assets);

	if (BodyLabel) BodyLabel->SetText(FText::FromString(BuildBreadcrumb(SlotName(currentSlot), bodyContainerStack)));
}

void UInventoryWidget::RefreshRoom() {
	selectedOther = nullptr;

	Player* player = GetPlayer();
	Room* room = player ? player->GetCurrentRoom() : nullptr;

	// 不在房间内整块隐藏。
	ESlateVisibility roomVisibility = room ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (RoomList) RoomList->SetVisibility(roomVisibility);
	if (RoomLabel) RoomLabel->SetVisibility(roomVisibility);
	if (!room) {
		roomContainerStack.Empty();
		return;
	}

	if (RoomLabel) {
		FString root = UTF8_TO_TCHAR(room->GetAddress().c_str());
		RoomLabel->SetText(FText::FromString(BuildBreadcrumb(root, roomContainerStack)));
	}

	TArray<Asset*> assets;
	Asset* container = ResolveRoomContainer();
	if (container) {
		for (const auto& [name, asset] : container->GetContents()) if (asset && asset->GetCount() > 0) assets.Add(asset);
	} else {
		// 固定物品(床之类)拿不走，不进列表。
		for (const auto& [name, asset] : room->GetAssets()) if (asset && asset->GetCount() > 0 && !asset->IsFixture()) assets.Add(asset);
	}
	SortAssets(assets);
	FillList(RoomList, roomPool, EInvZone::Room, container, container != nullptr, assets);
}

void UInventoryWidget::RefreshNearby() {
	if (!NearbyList) return;

	Player* player = GetPlayer();
	if (!player) return;

	TArray<Asset*> assets;
	Asset* container = ResolveNearbyContainer();
	if (container) {
		for (const auto& [name, asset] : container->GetContents()) if (asset && asset->GetCount() > 0) assets.Add(asset);
		SortAssets(assets);
	} else if (UForeverAssetFrameworkComponent* assetFramework = GetAssetFramework()) {
		// 已按距离从近到远排好，不再按名字重排。
		APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
		assetFramework->CollectNearby(pawn ? pawn->GetActorLocation() : FVector::ZeroVector, InventoryTransfer::NearbyRadiusCm, assets);
	}
	FillList(NearbyList, nearbyPool, EInvZone::Nearby, container, container != nullptr, assets);

	if (NearbyLabel) NearbyLabel->SetText(FText::FromString(BuildBreadcrumb(TEXT("附近"), nearbyContainerStack)));
}

void UInventoryWidget::HandleClose() { ClosePanel(); }

void UInventoryWidget::HandlePlace() {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::HandlePlace")
	Player* player = GetPlayer();
	if (!player) return;
	Asset* target = GetUseTarget();
	if (!target || (player->GetLeftHand() != target && player->GetRightHand() != target)) return;
	const AssetMobility Mobility = target->GetMobility();
	if (target->GetCount() != 1 || (Mobility != AssetMobility::Object && Mobility != AssetMobility::Fixture)) return;
	AForeverCharacter* character = Cast<AForeverCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!character || !character->GetPlacementComponent()) return;
	// 先关掉面板，再让对象瞄准状态接管输入；否则物件组件下一帧会认为面板还开着并把预览取消。
	ClosePanel();
	character->GetPlacementComponent()->BeginPlacement(target);
	CORE_BOUNDARY_GUARD_END
}

void UInventoryWidget::HandleUse() {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::HandleUse")
	Player* player = GetPlayer();
	if (!player) return;

	FInvSource source;
	if (UAssetButtonWidget* row = selectedBody.Get()) {
		source.zone = row->GetZone();
		source.assetName = row->GetAssetName();
		source.parentName = row->GetParentName();
	} else {
		Asset* slotAsset = GetSlotAsset(currentSlot);
		if (!slotAsset || slotAsset->GetCount() <= 0) return;
		source.zone = currentSlot;
		source.assetName = UTF8_TO_TCHAR(slotAsset->GetName().c_str());
	}
	Asset* asset = nullptr;
	Asset* container = nullptr;
	if (!InventoryTransfer::ResolveSource(player, source, asset, container)) {
		ClearSelect();
		RefreshAll();
		return;
	}
	if (!asset) return;
	bool bUsed = false; // 真的使用了才关背包，点在不可用物品上什么都不发生

	// 使用可用物品(汉堡)：发use_asset事件给这件资产自己的脚本，效果(加饱食度等)由脚本的Change完成；
	// 事件同步处理完才往下走，之后再由Use()扣数量/销毁。没有脚本就只消耗不产生效果。
	if (asset->IsUsable() && asset->GetCount() > 0) {
		bUsed = true;
		if (AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
			UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
			if (UForeverStoryFrameworkComponent* story = framework->GetStoryFramework()) {
				Citizen* citizen = framework->GetControlledCitizen();
				story->NotifyUseAsset(asset, citizen ? citizen->GetName() : std::string());
			}
		}
	}

	// use_asset脚本可能已经调用扣物品/销毁；事件返回后不能继续用刚才的Asset*，必须按名字和原位置重新解析。
	container = nullptr;
	if (!InventoryTransfer::ResolveSource(player, source, asset, container)) {
		ClearSelect();
		RefreshAll();
		if (bUsed) ClosePanel();
		return;
	}
	if (asset->Use()) {
		if (container) container->RemoveContent(asset->GetName());
		else player->RemoveByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(currentSlot)));
		player->DestroyAsset(asset);
	}

	ClearSelect();
	RefreshAll();
	if (bUsed) ClosePanel(); // 使用之后自动关闭背包
	CORE_BOUNDARY_GUARD_END
}

void UInventoryWidget::EnterRow(UAssetButtonWidget* row) {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::EnterRow")
	if (!row) return;
	Asset* asset = ResolveRowAsset(row);
	if (!asset || !asset->IsContainer()) return;

	ClearSelect();
	switch (row->GetZone()) {
	case EInvZone::Container: bodyContainerStack.Add(row->GetAssetName()); RefreshBody(); break;
	case EInvZone::Room: roomContainerStack.Add(row->GetAssetName()); RefreshRoom(); break;
	case EInvZone::Nearby: nearbyContainerStack.Add(row->GetAssetName()); RefreshNearby(); break;
	default: break;
	}
	CORE_BOUNDARY_GUARD_END
}

void UInventoryWidget::ExitRow(UAssetButtonWidget* row) {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::ExitRow")
	if (!row || !row->IsBackRow()) return;

	ClearSelect();
	switch (row->GetZone()) {
	case EInvZone::Container: if (bodyContainerStack.Num() > 0) bodyContainerStack.Pop(); RefreshBody(); break;
	case EInvZone::Room: if (roomContainerStack.Num() > 0) roomContainerStack.Pop(); RefreshRoom(); break;
	case EInvZone::Nearby: if (nearbyContainerStack.Num() > 0) nearbyContainerStack.Pop(); RefreshNearby(); break;
	default: break;
	}
	CORE_BOUNDARY_GUARD_END
}

FReply UInventoryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	EInvZone zone = EInvZone::Back;
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && FindSlotAt(InMouseEvent.GetScreenSpacePosition(), zone)) {
		bPressActive = true;
		bSlotPressed = true;
		pressedSlot = zone;
		pressedRow = nullptr;
		pressSource.zone = zone;
		Asset* slotAsset = GetSlotAsset(zone);
		pressSource.assetName = slotAsset ? UTF8_TO_TCHAR(slotAsset->GetName().c_str()) : FString();
		pressSource.parentName.Empty();
		slotPressPos = InMouseEvent.GetScreenSpacePosition();
		bSlotDragging = false;
		UpdateSlotTints();
		// 拖拽不走UMG的DragDropOperation：它的拖拽框会从"发起拖拽的控件左上角"插值滑向鼠标
		// (150ms)，槽位是整个面板发起的，框就会从屏幕左上角飞过来。这里自己捕获鼠标，超过
		// 拖动阈值后生成一个贴着鼠标的框，松手时在NativeOnMouseButtonUp里结算。列表行同理
		// (见BeginRowPress)，两者用同一套逻辑。
		return FReply::Handled().CaptureMouse(TakeWidget());
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UInventoryWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleKeyDown(this, InKeyEvent.GetKey())) return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UInventoryWidget::BeginRowPress(UAssetButtonWidget* row, const FPointerEvent& InMouseEvent) {
	if (!row) return FReply::Unhandled();
	bPressActive = true;
	bSlotPressed = false;
	pressedRow = row;
	pressSource.zone = row->GetZone();
	pressSource.assetName = row->GetAssetName(); // 返回行为空，不能拖
	pressSource.parentName = row->GetParentName();
	slotPressPos = InMouseEvent.GetScreenSpacePosition();
	bSlotDragging = false;
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UInventoryWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (bPressActive && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) {
		bPressActive = false;
		bool bWasSlot = bSlotPressed;
		bSlotPressed = false;
		FVector2D position = InMouseEvent.GetScreenSpacePosition();
		UAssetButtonWidget* row = pressedRow.Get();
		pressedRow = nullptr;
		if (row) row->FinishPress(position); // 先还原行的按下样式，下面的刷新可能复用这一行

		if (bSlotDragging) {
			bSlotDragging = false;
			DestroyGhost();
			if (!pressSource.assetName.IsEmpty()) PerformDrop(pressSource, bSlotDragAll, position);
		} else if (bWasSlot) {
			EInvZone zone = EInvZone::Back;
			if (FindSlotAt(position, zone) && zone == pressedSlot) ClickSlot(zone);
		} else if (row && row->IsUnderScreenPosition(position)) {
			row->Click();
		}
		bSlotHovered = FindSlotAt(position, hoveredSlot);
		UpdateSlotTints();
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply UInventoryWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	FVector2D position = InMouseEvent.GetScreenSpacePosition();

	if (bPressActive) {
		if (!bSlotDragging && FVector2D::Distance(position, slotPressPos) >= FSlateApplication::Get().GetDragTriggerDistance()) {
			// 空槽位/返回行(asset为空)不能拖；Ctrl在拖拽开始的这一刻取。
			Asset* dragAsset = pressSource.assetName.IsEmpty() ? nullptr : InventoryTransfer::FindLiveAsset(GetPlayer(), pressSource.assetName);
			if (dragAsset) {
				bSlotDragging = true;
				bSlotDragAll = InMouseEvent.IsControlDown();
				CreateGhost(pressSource.assetName, bSlotDragAll);
			}
		}
		if (bSlotDragging) UpdateGhost(position);
		return FReply::Handled();
	}

	EInvZone zone = EInvZone::Back;
	bool bHover = FindSlotAt(position, zone);
	if (bHover != bSlotHovered || (bHover && zone != hoveredSlot)) {
		bSlotHovered = bHover;
		hoveredSlot = zone;
		UpdateSlotTints();
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void UInventoryWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent) {
	Super::NativeOnMouseLeave(InMouseEvent);
	bSlotHovered = false;
	UpdateSlotTints();
}

void UInventoryWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) {
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
	CancelPress(); // 切窗口/别的控件抢走捕获后不会再收到MouseUp，按取消处理
}

void UInventoryWidget::NativeOnFocusLost(const FFocusEvent& InFocusEvent) {
	Super::NativeOnFocusLost(InFocusEvent);
	CancelPress(); // 窗口失去焦点不一定走CaptureLost；失焦同样取消，不结算掉落
}

void UInventoryWidget::NativeDestruct() {
	CancelPress();
	Super::NativeDestruct();
}

void UInventoryWidget::CancelPress() {
	if (UAssetButtonWidget* row = pressedRow.Get()) row->FinishPress(FVector2D(-100000.f, -100000.f));
	bPressActive = false;
	bSlotPressed = false;
	bSlotDragging = false;
	bSlotDragAll = false;
	pressedRow = nullptr;
	pressSource = FInvSource();
	bSlotHovered = false;
	DestroyGhost();
	UpdateSlotTints();
}

void UInventoryWidget::UpdateSlotTints() {
	// 槽位按钮是HitTestInvisible，原生悬停/按下样式不再生效；这里按状态把按钮样式的Normal换成
	// 它自己样式里的Hovered/Pressed，效果和默认响应一致。
	for (EInvZone zone : kSlotZones) {
		UButton* button = SlotButton(zone);
		if (!button) continue;
		FInvButtonStyleState::EState state = FInvButtonStyleState::EState::Normal;
		if (bSlotPressed && zone == pressedSlot) state = FInvButtonStyleState::EState::Pressed;
		else if (!bSlotPressed && bSlotHovered && zone == hoveredSlot) state = FInvButtonStyleState::EState::Hovered;
		slotStyles[static_cast<int32>(zone)].Apply(button, state);
	}
}

void UInventoryWidget::CreateGhost(const FString& assetName, bool bAll) {
	DestroyGhost();
	Asset* asset = InventoryTransfer::FindLiveAsset(GetPlayer(), assetName);
	if (!AssetButtonClass || !asset) return;

	dragGhost = CreateWidget<UAssetButtonWidget>(GetOwningPlayer(), AssetButtonClass);
	if (!dragGhost) return;
	int amount = bAll ? asset->GetCount() : FMath::Min(1, asset->GetCount());
	dragGhost->SetLabel(FString::Printf(TEXT("%s x%d"), UTF8_TO_TCHAR(asset->GetDisplayName().c_str()), amount));
	dragGhost->SetVisibility(ESlateVisibility::HitTestInvisible);
	dragGhost->AddToViewport(1000);
	dragGhost->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UInventoryWidget::UpdateGhost(const FVector2D& screenPosition) {
	if (!dragGhost) return;
	FVector2D pixelPosition, viewportPosition;
	USlateBlueprintLibrary::AbsoluteToViewport(this, screenPosition, pixelPosition, viewportPosition);
	dragGhost->SetPositionInViewport(viewportPosition, false);
}

void UInventoryWidget::DestroyGhost() {
	if (dragGhost) {
		dragGhost->RemoveFromParent();
		dragGhost = nullptr;
	}
}

void UInventoryWidget::PerformDrop(const FInvSource& source, bool bAll, const FVector2D& screenPosition) {
	CORE_BOUNDARY_GUARD_BEGIN("UInventoryWidget::PerformDrop")
	FInvDest dest;
	if (!ResolveDropTarget(screenPosition, dest)) return; // 落在空白处：什么都不做

	Player* player = GetPlayer();
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	FVector location = pawn ? pawn->GetActorLocation() : FVector::ZeroVector;

	// 松手这一刻才校验并真正移动。
	FString error;
	if (InventoryTransfer::Transfer(player, GetAssetFramework(), location, source, dest, bAll, error)) {
		ClearSelect();
		if (MessageText) MessageText->SetText(FText::GetEmpty());
		RefreshAll();
	} else if (!error.IsEmpty()) {
		ShowMessage(error);
	}
	CORE_BOUNDARY_GUARD_END
}

bool UInventoryWidget::ResolveDropTarget(const FVector2D& screenPosition, FInvDest& outDest) const {
	EInvZone slot;
	if (FindSlotAt(screenPosition, slot)) {
		outDest.zone = slot;
		outDest.containerName.Empty();
		return true;
	}

	auto hit = [&](UWidget* widget) {
		return widget && widget->IsVisible() && widget->GetCachedGeometry().IsUnderLocation(screenPosition);
	};
	if (hit(BodyList)) {
		outDest.zone = EInvZone::Container;
		Asset* container = ResolveBodyContainer();
		outDest.containerName = container ? UTF8_TO_TCHAR(container->GetName().c_str()) : FString();
		return true;
	}
	if (hit(RoomList)) {
		outDest.zone = EInvZone::Room;
		Asset* container = ResolveRoomContainer();
		outDest.containerName = container ? UTF8_TO_TCHAR(container->GetName().c_str()) : FString();
		return true;
	}
	if (hit(NearbyList)) {
		outDest.zone = EInvZone::Nearby;
		Asset* container = ResolveNearbyContainer();
		outDest.containerName = container ? UTF8_TO_TCHAR(container->GetName().c_str()) : FString();
		return true;
	}
	return false;
}
