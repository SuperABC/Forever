#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ModWidget.generated.h"

// mod插件里的界面蓝图的父类：主程序负责显示/关闭它(UModWidgetLibrary、open_widget、载具的hudWidgetClass)，
// 它自己能拿到打开它的Actor、能直接执行Change、能关掉自己。详见ModWidget.md。
UCLASS()
class FOREVER_API UModWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 打开这个界面的Actor(载具HUD就是那辆车)。脚本用open_widget打开的没有，返回空；Actor已销毁也返回空。
	UFUNCTION(BlueprintPure, Category = "Forever|Widget")
	AActor* GetOwnerActor() const;

	// 立即执行Change，写法同UForeverChangeLibrary::ApplyChange(.script里"changes"的一个条目或数组)。
	// $$self：脚本打开的=那个脚本；蓝图打开的=所有者Actor所属的脚本。JSON写错返回false。
	UFUNCTION(BlueprintCallable, Category = "Forever|Widget")
	bool ApplyChange(const FString& change);

	// 读脚本里的值：expression是脚本表达式，写法同Change的字段("$$self.hp / $$self.max_hp"、"$$system.xxx"、"$$local.xxx"，
	// 不带前缀的是全局变量)，变量归属同ApplyChange。可以每帧调。变量不存在按0算(EvaluateString得"0")；
	// 表达式写错、求值出错(除以零)得0/空串/false，日志里报一次。
	UFUNCTION(BlueprintPure, Category = "Forever|Widget")
	double EvaluateNumber(const FString& expression) const;
	UFUNCTION(BlueprintPure, Category = "Forever|Widget")
	FString EvaluateString(const FString& expression) const;
	UFUNCTION(BlueprintPure, Category = "Forever|Widget")
	bool EvaluateBool(const FString& expression) const;

	// 关掉自己。
	UFUNCTION(BlueprintCallable, Category = "Forever|Widget")
	void CloseSelf();

	// 以独占方式打开时，键盘焦点给这个名字的控件(控件树里的名字)。留空=不指定。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Forever|Widget")
	FName initialFocus;

	// ---- 主程序用 ----
	// 显示之前由AForeverPlayerController填好。scriptKey是所属脚本的稳定键(open_widget打开的、武器HUD有)。
	void SetupModWidget(AActor* owner, const FString& scriptKey, bool bModal);
	bool IsModal() const { return bModalWidget; }
	// 打开时指定过所有者(不管它现在还在不在)。
	bool HadOwner() const { return bHadOwner; }
	// initialFocus指的控件，没填或找不到返回nullptr。
	UWidget* GetInitialFocusWidget() const;

private:
	TWeakObjectPtr<AActor> ownerActor;
	FString ownerScriptKey;
	bool bModalWidget = false;
	bool bHadOwner = false;
};

// 给mod蓝图用的显示/关闭函数。界面按"所有者+界面类"识别，蓝图不用自己存引用。
UCLASS()
class FOREVER_API UModWidgetLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 显示widgetClass。同一个owner的同一个类已经显示着就直接返回它，不重复开。
	// bModal=true独占：显示鼠标、键盘焦点给界面的initialFocus控件；false只是叠在画面上(HUD那种)，不碰输入。
	// owner销毁时界面自动关；owner是载具时，玩家下车也自动关。
	UFUNCTION(BlueprintCallable, Category = "Forever|Widget", meta = (DefaultToSelf = "owner"))
	static UModWidget* ShowWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass, bool bModal = false);

	// 关掉owner打开的widgetClass；没显示着就什么都不做。
	UFUNCTION(BlueprintCallable, Category = "Forever|Widget", meta = (DefaultToSelf = "owner"))
	static void HideWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass);

	// 主程序用(不给蓝图)：按UE资产路径加载界面蓝图类，路径可以不带".名字_C"；加载不到或不是UModWidget返回nullptr并打Warning(who=调用方，进日志)。
	// open_widget和武器HUD(WeaponMod::hudWidgetPath)共用。
	static UClass* LoadWidgetClass(const FString& path, const TCHAR* who);
};
