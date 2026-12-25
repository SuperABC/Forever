#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForeverUISubsystem.generated.h"

class UWidget;

enum class EForeverUIInputMode : uint8
{
	UIOnly,
	GameAndUI,
};

struct FForeverUIOpenPolicy
{
	bool bExclusive = true;          // 栈里已有别的面板时不允许打开
	bool bBlockWhenPaused = false;   // 世界已被别的原因暂停时不允许打开
	bool bBlockDuringTimeSkip = true;
	bool bIgnorePlayerDead = false;
};

// 当前输入型界面的唯一管理者。面板只登记自己，不直接SetInputMode/切鼠标/抢焦点；
// 栈顶决定输入，关闭栈顶后自动恢复下一个。暂停/慢放仍由UForeverTimeDilationSubsystem负责。
UCLASS()
class FOREVER_API UForeverUISubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UForeverUISubsystem* Get(const UObject* worldContext);

	// 登记/更新一个界面并把它放到栈顶。同一个Widget重复登记只更新策略，不新增第二份。
	// Layer越大越靠上：普通面板0，前台对话10，投掷列表15，商店/小游戏20，死亡菜单40。
	// 这样从对话里打开商店后，ShowCurrentItem重新登记对话不会把对话顶到商店上面。
	void PushPanel(UWidget* Widget, EForeverUIInputMode InputMode = EForeverUIInputMode::UIOnly,
		FName PauseReason = NAME_None, UWidget* FocusWidget = nullptr, int32 Layer = 0);
	// 注销一个界面并重新应用栈顶输入。可以关闭任意层级；不在栈中时也会重新确认当前输入。
	void RemovePanel(const UWidget* Widget);
	// 某个界面自己改SetVisibility后调用：清掉已不可见的项，再按栈顶重设输入。
	void Refresh();

	// 统一的打开许可：面板在自己的Open*里先问它。死亡、跳时间、已有面板、世界已暂停都在这里判断。
	bool CanOpen(const UWidget* Widget, const FForeverUIOpenPolicy& Policy = FForeverUIOpenPolicy()) const;

	// 给已经入栈的面板绑定关闭键。ToggleBinding/CloseBinding/ReleaseBinding是KeyBinding名字；
	// CloseAction由面板提供(只做自己的Close业务，不处理键位)。HandleKeyDown由面板的NativeOnKeyDown在
	// 转发按键前调用；只有该面板是当前栈顶且按键命中时才调用CloseAction。
	void BindPanelKeys(UWidget* Widget, FName ToggleBinding, FName CloseBinding, FName ReleaseBinding,
		bool bCloseOnEscape, TFunction<void()> CloseAction);
	bool HandleKeyDown(UWidget* Owner, const FKey& Key, bool bAllowToggle = true);
	bool HandleInputReleased(UWidget* Owner, const FKey& Key);
	// 给长按触发的面板在Tick里查：绑定键是鼠标键时，NativeOnKeyUp收不到抬起，按Slate真实按键状态收尾。
	bool HandleInputReleasedByMouseState(UWidget* Owner);

	bool HasPanels() const;
	bool HasPanel(const UWidget* Widget) const;
	bool IsTop(const UWidget* Widget) const;
	void SetAltCursor(bool bEnabled);
	bool IsAltCursor() const { return bAltCursor; }

private:
	struct FPanel
	{
		TWeakObjectPtr<UWidget> Widget;
		EForeverUIInputMode InputMode = EForeverUIInputMode::UIOnly;
		FName PauseReason;
		TWeakObjectPtr<UWidget> FocusWidget;
		int32 Layer = 0;
		FName ToggleBinding;
		FName CloseBinding;
		FName ReleaseBinding;
		bool bCloseOnEscape = false;
		TFunction<void()> CloseAction;
	};

	void Prune();
	void ApplyTopInput();
	FPanel* FindPanel(const UWidget* Widget);
	const FPanel* FindPanel(const UWidget* Widget) const;

	TArray<FPanel> panels;
	bool bAltCursor = false;
};
