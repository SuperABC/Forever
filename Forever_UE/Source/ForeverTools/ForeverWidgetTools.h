#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ForeverWidgetTools.generated.h"

class UBlueprint;
class UWidget;

// 用脚本生成界面蓝图(Widget Blueprint)的工具，只在编辑器里，给Python调。这里只管界面蓝图特有的部分：
// 建资产、往控件树里加控件、加控件事件节点(按钮的OnClicked)。事件图里的其余节点(Tick、函数调用、读控件变量……)
// 用UForeverBlueprintTools——界面蓝图也是蓝图，返回的对象两边通用。见ForeverTools.md"界面蓝图"。
UCLASS()
class FOREVERTOOLS_API UForeverWidgetTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 取已有的界面蓝图，没有就新建一个父类是parentClass(UUserWidget的子类)的。assetPath是包路径。
	// 已有的父类不一样、或者那个路径上不是界面蓝图：返回nullptr并打Error。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Widget")
	static UBlueprint* GetOrCreateWidgetBlueprint(const FString& assetPath, UClass* parentClass);

	// 删掉控件树里的全部控件(重新生成之前调)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Widget")
	static void ClearWidgets(UBlueprint* blueprint);

	// 往控件树里加一个控件，返回它的模板对象，之后用set_editor_property改属性、用它的slot改布局(锚点/位置/对齐)。
	// parentName：挂到哪个面板控件下面(必须是能放子控件的，如CanvasPanel/Overlay/Button)；NAME_None=当根控件。
	// 加出来的控件都是变量：事件图里可以用UForeverBlueprintTools::AddVariableGet(name)读到它。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Widget")
	static UWidget* AddWidget(UBlueprint* blueprint, UClass* widgetClass, FName name, FName parentName);

	// 加一个控件事件节点：名叫widgetName的控件的eventName事件(多播委托属性的名字，如按钮的OnClicked)。
	// 返回节点id(同UForeverBlueprintTools)，执行输出是"then"。要在控件加完之后调。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Widget")
	static FString AddWidgetEvent(UBlueprint* blueprint, FName widgetName, FName eventName);
};
