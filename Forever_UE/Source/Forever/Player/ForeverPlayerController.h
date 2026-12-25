#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ForeverPlayerController.generated.h"

class UMeetOptionWidget;
class USectionSpeakingWidget;
class UBackgroundSpeakingWidget;
class USectionOptionWidget;
class UPuzzleWidget;
class UShopWidget;
class UPhoneWidget;
class UInventoryWidget;
class UMapWidget;
class UPausePanelWidget;
class UThrowListWidget;
class UDialogHistoryWidget;
class UFadeWidget;
class UDeathWidget;
class UModWidget;
class UForeverIdentifyComponent;
class UInputComponent;

// 玩家Controller：常驻创建全部游玩期UI Widget，承载不随Pawn变化的全局热键，见ForeverPlayerController.md。
UCLASS()
class FOREVER_API AForeverPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AForeverPlayerController();

	// 复位界面栈、加动态Mapping Context、创建全部常驻Widget、登记开局黑屏。幂等；调用时机见md。
	void InitializeOnce();

protected:
	virtual void BeginPlay() override;
	// 手机关着时让打开过的App在后台跑逻辑(UPhoneWidget::TickHidden)。PlayerController暂停时也Tick。
	virtual void Tick(float DeltaSeconds) override;

	// 全局热键绑在这里而不是Pawn上：换人操控/换乘载具时Controller不变，见md。
	virtual void SetupInputComponent() override;

	// 换人操控/上下载具时Controller不变但Pawn变了：刷新玩家导航线并重判电梯选项，见md。
	virtual void OnPossess(APawn* inPawn) override;

	// TestNavigate绑定（默认T，测试）：随机选一个带活动圆的绿化区，设成Core导航目标并同步给交通组件。
	void TestNavigate();

	bool bInitialized = false;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UMeetOptionWidget> meetOptionWidgetClass;

	UPROPERTY()
	TObjectPtr<UMeetOptionWidget> meetOptionWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<USectionSpeakingWidget> sectionSpeakingWidgetClass;

	UPROPERTY()
	TObjectPtr<USectionSpeakingWidget> sectionSpeakingWidget;

	// 后台对话(屏幕上方、不抢操控、计时结束)，见UForeverStoryFrameworkComponent::ShowCurrentBackground。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBackgroundSpeakingWidget> backgroundSpeakingWidgetClass;

	UPROPERTY()
	TObjectPtr<UBackgroundSpeakingWidget> backgroundSpeakingWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<USectionOptionWidget> sectionOptionWidgetClass;

	UPROPERTY()
	TObjectPtr<USectionOptionWidget> sectionOptionWidget;

	// 由StartPuzzleChange触发(UForeverStoryFrameworkComponent::ApplyStartPuzzle)，自己默认不显示。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UPuzzleWidget> puzzleWidgetClass;

	UPROPERTY()
	TObjectPtr<UPuzzleWidget> puzzleWidget;

	// 商店界面，由open_shop Change触发(UForeverStoryFrameworkComponent::ApplyOpenShop)，自己默认不显示。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UShopWidget> shopWidgetClass;

	UPROPERTY()
	TObjectPtr<UShopWidget> shopWidget;

	// 由TogglePhone绑定(默认P)控制开关，自己默认不显示。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UPhoneWidget> phoneWidgetClass;

	UPROPERTY()
	TObjectPtr<UPhoneWidget> phoneWidget;

	// TogglePhone的处理函数，转发给phoneWidget->TogglePhone()。
	void TogglePhone();

	// 由ToggleInventory绑定(默认B)控制开关；打开许可、输入和焦点由界面栈处理。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInventoryWidget> inventoryWidgetClass;

	UPROPERTY()
	TObjectPtr<UInventoryWidget> inventoryWidget;

	void ToggleInventory();

	// 游戏内地图：由ToggleMap绑定(默认M)控制开关；界面栈绑定统一关闭键，只关不开。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UMapWidget> mapWidgetClass;

	UPROPERTY()
	TObjectPtr<UMapWidget> mapWidget;

	void ToggleMap();

	// 暂停界面(保存/加载)：由TogglePause绑定(默认Tab)打开；以UIOnly登记到界面栈，关闭走其绑定的回调。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UPausePanelWidget> pauseWidgetClass;

	UPROPERTY()
	TObjectPtr<UPausePanelWidget> pauseWidget;

	// 转发给UPausePanelWidget::TogglePanel；能否打开(死亡、跳时间、已有别的面板等)由界面栈的CanOpen判断。
	void TogglePause();

	// 识别模式(按住鼠标中键)：热键绑在Controller上(换人/上下载具时Controller不变)，实际逻辑在
	// UForeverIdentifyComponent里。
	UPROPERTY(VisibleAnywhere, Category = "Identify")
	TObjectPtr<UForeverIdentifyComponent> identifyComponent;

	void EnterIdentify();
	void ExitIdentify();

	// 按住Alt(ShowCursor)显示鼠标，松开恢复：兜底，任何时候鼠标被吞了都能叫出来。鼠标本来就显示着(面板/对话/独占mod界面)时不管。
	void BeginShowCursor();
	void EndShowCursor();

	// 长按ThrowItem绑定(默认3)的投掷物选择列表，由AForeverCharacter在长按时Open。WBP_ThrowList在BP_ForeverPlayerController的类默认值里指定。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UThrowListWidget> throwListWidgetClass;

	UPROPERTY()
	TObjectPtr<UThrowListWidget> throwListWidget;

	// 对话历史面板：由ToggleDialogHistory绑定(默认H)开关。WBP_DialogHistory在BP_ForeverPlayerController的类默认值里指定。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UDialogHistoryWidget> dialogHistoryWidgetClass;

	UPROPERTY()
	TObjectPtr<UDialogHistoryWidget> dialogHistoryWidget;

	// 转发给UDialogHistoryWidget::TogglePanel；能否打开由界面栈的CanOpen判断。
	void ToggleDialogHistory();

	// 开局黑屏的类：只登记给UFadeSubsystem(控件由它持有、跨关卡存活)。WBP_Fade在BP_ForeverPlayerController的类默认值里指定。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UFadeWidget> fadeWidgetClass;

	// 死亡界面(渐暗+继续游戏/退出游戏)，由UForeverDeathFrameworkComponent驱动，自己默认不显示。WBP_Death在BP_ForeverPlayerController的类默认值里指定。
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UDeathWidget> deathWidgetClass;

	UPROPERTY()
	TObjectPtr<UDeathWidget> deathWidget;

	// 玩家正处在死亡流程里(慢镜头/结算界面/复活跳时间)：手机/背包/地图/暂停/识别等热键都不响应。
	bool IsPlayerDead() const;

public:
	// 关闭手机/背包/地图/投掷物列表/对话历史/识别模式/商店，取消小游戏并关独占mod界面(玩家死亡时调用)。
	void CloseGameplayPanels();

	// 第一/第三视角(V键)：步行和驾驶共用这一个选择，换了操控对象(上下车、换人)新的Pawn按它摆视角。
	// 没有第一视角的载具和搭乘时临时用第三视角，不改这个选择。不存档。
	bool IsFirstPersonView() const { return bFirstPersonView; }
	void SetFirstPersonView(bool bFirstPerson) { bFirstPersonView = bFirstPerson; }
private:
	bool bFirstPersonView = false;
public:

	FORCEINLINE UMeetOptionWidget* GetMeetOptionWidget() const { return meetOptionWidget; }
	FORCEINLINE USectionSpeakingWidget* GetSectionSpeakingWidget() const { return sectionSpeakingWidget; }
	FORCEINLINE UBackgroundSpeakingWidget* GetBackgroundSpeakingWidget() const { return backgroundSpeakingWidget; }
	FORCEINLINE USectionOptionWidget* GetSectionOptionWidget() const { return sectionOptionWidget; }
	FORCEINLINE UPuzzleWidget* GetPuzzleWidget() const { return puzzleWidget; }
	FORCEINLINE UShopWidget* GetShopWidget() const { return shopWidget; }
	FORCEINLINE UPhoneWidget* GetPhoneWidget() const { return phoneWidget; }
	FORCEINLINE UInventoryWidget* GetInventoryWidget() const { return inventoryWidget; }
	FORCEINLINE UMapWidget* GetMapWidget() const { return mapWidget; }
	FORCEINLINE UPausePanelWidget* GetPauseWidget() const { return pauseWidget; }
	FORCEINLINE UThrowListWidget* GetThrowListWidget() const { return throwListWidget; }
	FORCEINLINE UDialogHistoryWidget* GetDialogHistoryWidget() const { return dialogHistoryWidget; }
	FORCEINLINE UDeathWidget* GetDeathWidget() const { return deathWidget; }

	// ---- mod插件里的界面蓝图(UModWidget，见UI/ModWidget.md) ----
	// 显示widgetClass。按"owner+类"识别，已经显示着就直接返回它。bModal=独占(显示鼠标、焦点给界面的initialFocus控件)。
	// scriptKey：界面里$$self(ApplyChange/EvaluateXxx)是哪个脚本的稳定键。open_widget=执行它的脚本，武器HUD=武器的脚本；蓝图打开的留空，按owner找。
	UModWidget* ShowModWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass, bool bModal, const FString& scriptKey = FString());
	// 关掉owner打开的widgetClass。
	void HideModWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass);
	// 关掉这个类正显示着的全部界面，不管是谁打开的(close_widget)。
	void HideModWidgetsOfClass(TSubclassOf<UModWidget> widgetClass);
	// 关掉owner打开的全部界面(载具在玩家下车时调)。
	void HideModWidgetsOwnedBy(AActor* owner);
	// 关掉这一个(UModWidget::CloseSelf)。
	void CloseModWidget(UModWidget* widget);
	bool HasModalModWidget() const;

	const TArray<TObjectPtr<UModWidget>>& GetModWidgets() const { return modWidgets; }

protected:
	// 正显示着的mod界面。
	UPROPERTY()
	TArray<TObjectPtr<UModWidget>> modWidgets;

	// 把modWidgets里满足条件的全部关掉；独占项从界面栈注销，由栈恢复输入和暂停状态。
	void RemoveModWidgets(TFunctionRef<bool(const UModWidget*)> match);
	// 界面栈里是否有可见界面(含主程序面板、前台对话和独占mod界面)。
	bool IsPanelShown() const;
};
