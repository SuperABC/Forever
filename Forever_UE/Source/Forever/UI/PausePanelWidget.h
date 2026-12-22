#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PausePanelWidget.generated.h"

class UButton;
class UTextBlock;
class USettingsWidget;

// 游戏内暂停界面：打开时全局时间缩放设0，提供保存/加载/退出，详见PausePanelWidget.md。
UCLASS()
class FOREVER_API UPausePanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 可见就ClosePanel，不可见就OpenPanel。
	void TogglePanel();
	void OpenPanel();
	void ClosePanel();
	bool IsOpen() const { return GetVisibility() == ESlateVisibility::Visible; }

	// 退出这一局、回主菜单(暂停界面的退出按钮、死亡界面的退出游戏共用)：时间缩放还原成1再OpenLevel(Menu)，不存档。
	// 命令行带了配置文件启动的进程不回菜单，直接退出程序(UForeverModSubsystem::IsCommandLineSession)。
	static void ExitToMainMenu(UObject* worldContext);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float DeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> SaveButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> LoadButton;

	// 关闭按钮：和Tab/Esc一样关闭界面、继续游戏。
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> CloseButton;

	// 退出游戏：关掉暂停、销毁当前世界(AForeverFrameworkActor::EndPlay释放Core对象)，回到主菜单关卡。
	// BindWidgetOptional：WBP_PausePanel里还没放这个按钮时不影响蓝图编译。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> ExitButton;
	// 设置：弹出设置界面(USettingsWidget::Open)，关掉后焦点回到暂停界面。BindWidgetOptional：WBP里还没放时不影响编译。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> SettingsButton;
	// 弹出的设置界面类，空=默认的/Game/Blueprint/UI/Settings/WBP_Settings。
	UPROPERTY(EditDefaultsOnly, Category = "Settings") TSubclassOf<USettingsWidget> SettingsWidgetClass;

	// 可选：显示保存成功/失败原因的文字。没放的话结果打在屏幕左上角的调试信息里。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> MessageText;

	// 可选：状态文本框(现金/存款/国债/股票/清醒度/各服务大类)，见md。暂停时NativeTick不受时间缩放影响，打开期间每帧刷新。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;

	// 可选：当前目标文本框(所有脚本active里程碑的goal/description)，见md。打开时写一次，没有目标时收起。
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> GoalText;

	UFUNCTION() void HandleSaveClicked();
	UFUNCTION() void HandleLoadClicked();
	UFUNCTION() void HandleCloseClicked();
	UFUNCTION() void HandleExitClicked();
	UFUNCTION() void HandleSettingsClicked();

private:
	// 打开时记下的全局时间膨胀，关闭时还原(打开时置0暂停世界)。
	float previousDilation = 1.f;
	// 打开时把"当前目标"(所有脚本active里程碑的goal/description，见md)写进GoalText，暂停期间不变所以不每帧刷新。
	void RefreshGoals();
	void RefreshStatus();
	void ShowMessage(const FString& message, bool bError);
	// 文件对话框关掉之后键盘焦点不一定回到这个widget，重新抢一次，Tab/Esc才能继续关界面。
	void RefocusSelf();
};
