#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "player/canvas.h"
#include "player/puzzle.h"

#include "PuzzleWidget.generated.h"

class UImage;
class UTexture2D;

// 阶段5 Puzzle落地：小游戏UMG宿主，把Core层的Puzzle实例跑起来、把它的画布贴到一张Image上，
// 并把UE的键鼠事件转发进去。延续Source/Forever/UI/已有的Widget基类惯例（逻辑全在C++基类，
// Blueprint子类只摆布局），由AForeverPlayerController常驻持有一份实例，见
// UForeverStoryFrameworkComponent::ApplyStartPuzzle（StartPuzzleChange触发）。
UCLASS()
class FOREVER_API UPuzzleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 由ApplyStartPuzzle调用：创建Core层Puzzle、Init()、设为可见、切UIOnly输入(原因见md)。
	// puzzleId是PuzzleFactory里注册的id；param是脚本传的启动参数，Init前经PuzzleMod::SetParam交给小游戏，
	// 与config.json里puzzle_mods的静态args不是一回事。
	void StartPuzzle(const FString& puzzleId, const FString& param = FString());

	// 丢弃正在进行的小游戏(不发结果事件)：一局结束时AForeverFrameworkActor::EndPlay调，Widget销毁时也调。
	// puzzle持有mod dll里创建的实例，必须在mod dll卸载之前销毁，见CONVENTIONS.md"mod dll的生命周期"。
	void AbortPuzzle();

	// 玩家死亡时取消正在进行的小游戏：同AbortPuzzle不发puzzle_result，另外把输入还给游戏、世界时间缩放还原成打开前的值。
	// 没有小游戏在跑时什么都不做。
	void CancelPuzzle();
	bool IsRunning() const { return puzzle != nullptr; }

protected:
	virtual void NativeConstruct() override; // 默认Collapsed，没有小游戏在跑就不显示
	virtual void NativeDestruct() override;  // 兜底：还有没结束的小游戏就丢弃
	virtual void NativeTick(const FGeometry& MyGeometry, float DeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	// 把鼠标事件位置换算成画布像素坐标写入canvas，见.cpp里的说明。
	void UpdateMousePos(const FGeometry& geometry, const FPointerEvent& mouseEvent);

	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 命名避开跟Core层Canvas类同名，Blueprint子类里摆一个铺满的Image控件绑到这个名字上。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> DisplayImage;

private:
	// 打开时记下的全局时间膨胀，关闭时还原(打开时置0暂停世界)。
	float previousDilation = 1.f;
	// 把canvas当前像素缓冲区贴到DisplayImage上(CreateTransient+Lock/Memcpy/Unlock/UpdateResource)。
	void BlitCanvasToImage();

	// 小游戏结束（Loop返回非0）时调用：delete puzzle、隐藏自己、恢复正常的游戏内输入——
	// 跟UForeverStoryFrameworkComponent::ShowCurrentItem队列清空分支的收尾逻辑一致
	// （bShowMouseCursor=false+SetInputMode_GameOnly+SetFocusToGameViewport找回视口焦点）。
	void EndPuzzle(const JsonValue& result);

	// 查真实视口像素分辨率，查不到时返回(fallbackWidth, fallbackHeight)——StartPuzzle()首次
	// 建画布、NativeTick()每帧比对是否发生了resize，共用这一份查询逻辑。
	static FIntPoint GetViewportSize(int32 fallbackWidth, int32 fallbackHeight);

	Canvas canvas; // 自己持有
	Puzzle* puzzle = nullptr; // 自己持有所有权，EndPuzzle()里delete

	UPROPERTY()
	TObjectPtr<UTexture2D> texture;

	// StartPuzzle()查不到真实视口分辨率时的兜底默认值（正常情况下不会用到）——不能再当成
	// "就是画布尺寸"来写死用了，见.cpp里StartPuzzle的实现：canvas.Init的实际参数是
	// GEngine->GameViewport->Viewport->GetSizeXY()查到的屏幕真实分辨率，DisplayImage是铺满
	// 整个屏幕的Image控件，画布尺寸跟屏幕分辨率不一致就会被拉伸变形。
	static constexpr int kFallbackCanvasWidth = 1280;
	static constexpr int kFallbackCanvasHeight = 720;
};
