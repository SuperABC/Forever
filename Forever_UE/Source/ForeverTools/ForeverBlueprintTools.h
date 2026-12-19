#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ForeverBlueprintTools.generated.h"

class UBlueprint;

// 用脚本生成蓝图(含事件图里的节点)的工具，只在编辑器里，给Python调。UE自带的Python接口能建蓝图、改默认值，
// 但不能往事件图里加节点、连线，这里用C++包一层。见ForeverTools.md"蓝图节点图"。
// 节点用字符串id指代(AddXxx的返回值，其实是节点的Guid)；引脚用名字指代(函数调用节点的引脚名=参数名，
// 执行引脚是"execute"/"then"，返回值是"ReturnValue"，目标对象是"self"；拿不准就用GetPins看)。
// 只支持事件图(EventGraph)，节点种类：事件(重写父类事件)、函数调用、变量读/写、分支、顺序。没有宏、循环、时间轴。
UCLASS()
class FOREVERTOOLS_API UForeverBlueprintTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 取已有的蓝图，没有就新建一个父类是parentClass的。assetPath是包路径(如/Sample/T-34-85/Actor/BP_TankElement)。
	// 已有蓝图的父类和parentClass不一样时返回nullptr并打Error(不改父类)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static UBlueprint* GetOrCreateBlueprint(const FString& assetPath, UClass* parentClass);

	// ---- 组件 ----

	// 给蓝图加一个组件(已有同名的就复用)，返回它的模板对象，之后用set_editor_property改属性。
	// attachParent：挂到哪个组件下面，可以是本蓝图加的组件名，也可以是父类C++里的组件名(如CarMesh)；NAME_None=根组件。
	// socket：挂到父组件的哪个插槽/骨骼上，NAME_None=不指定。
	// attachParent=NAME_None且蓝图的根还是自带的占位DefaultSceneRoot时，新加的场景组件顶替它成为根组件(之后加的再挂到它下面)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static UObject* AddComponent(UBlueprint* blueprint, UClass* componentClass, FName name, FName attachParent, FName socket);

	// 取父类C++里创建的组件在本蓝图里的模板(如CarMesh、VehicleMovement)，用来改它的属性(骨骼网格、轮子设置……)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static UObject* GetInheritedComponent(UBlueprint* blueprint, FName name);

	// ---- 变量 ----

	// 加一个成员变量(已有同名的先删再加)。type：bool/int/float/name/string/vector/rotator，后面加"[]"是数组(如"int[]")。
	// defaultValue是引脚默认值的文本写法：数字"1.5"，布尔"true"，向量"1.0,2.0,3.0"，数组"(0,2,4)"；空=类型默认值。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static bool AddVariable(UBlueprint* blueprint, FName name, const FString& type, const FString& defaultValue);

	// ---- 事件图 ----

	// 删掉事件图里的全部节点(重新生成之前调)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static void ClearEventGraph(UBlueprint* blueprint);

	// 加一个"重写父类事件"的节点：functionName是父类里BlueprintNativeEvent/BlueprintImplementableEvent的函数名，
	// 比如ControlDrive、ReceiveTick(Tick)、ReceiveBeginPlay、ReceiveHit(命中)。输出引脚名=参数名，执行输出是"then"。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddEvent(UBlueprint* blueprint, FName functionName);

	// 加一个函数调用节点：ownerClass里名叫functionName的BlueprintCallable/BlueprintPure函数(成员函数或静态函数)。
	// 成员函数的"self"引脚不连=对蓝图自己调用；要对某个组件调用就把组件的读节点连到"self"。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddCall(UBlueprint* blueprint, UClass* ownerClass, FName functionName);

	// 读/写一个成员变量(本蓝图的变量、本蓝图加的组件、父类里蓝图可见的属性)。读节点的输出引脚名=变量名；
	// 写节点的输入引脚名=变量名，带执行引脚。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddVariableGet(UBlueprint* blueprint, FName name);
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddVariableSet(UBlueprint* blueprint, FName name);

	// 读/写**别的对象**的属性(比如某个组件的属性：弹簧臂的TargetArmLength)：ownerClass里蓝图可读/可写的属性name。
	// 目标对象连到"self"引脚(一般是组件的读节点)；值引脚名=属性名。写节点带执行引脚。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddPropertyGet(UBlueprint* blueprint, UClass* ownerClass, FName name);
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddPropertySet(UBlueprint* blueprint, UClass* ownerClass, FName name);

	// 分支：输入"execute"、"Condition"，输出"then"(真)、"else"(假)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddBranch(UBlueprint* blueprint);
	// 顺序：输入"execute"，输出"then_0"、"then_1"……共outputs个，依次执行。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddSequence(UBlueprint* blueprint, int32 outputs);
	// 数组遍历(引擎StandardMacros里的ForEachLoop宏)。输入：执行"Exec"、数组"Array"(连上数组后元素类型自动确定)；
	// 输出：每个元素执行一次"LoopBody"，当前元素"Array Element"、下标"Array Index"，全部走完执行"Completed"。
	// 引脚名以引擎宏为准，不确定时用GetPins看。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString AddForEachLoop(UBlueprint* blueprint);

	// 连线。类型不完全一样但能自动转换的(比如float连到double)会自动插转换节点。连不上返回false并打Error。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static bool Connect(UBlueprint* blueprint, const FString& fromNode, FName fromPin, const FString& toNode, FName toPin);

	// 设输入引脚的默认值(文本写法同AddVariable的defaultValue；对象/类引脚写资产路径)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static bool SetPinDefault(UBlueprint* blueprint, const FString& node, FName pin, const FString& value);

	// 一个节点的全部引脚："名字 (in/out, 类型)"，拿不准引脚名时用。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static TArray<FString> GetPins(UBlueprint* blueprint, const FString& node);

	// 编译并存盘。返回编译的错误和警告文本(每条一行，错误以"Error: "开头)，空串=没有任何问题。有Error时不存盘。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString CompileAndSave(UBlueprint* blueprint);

	// 把事件图导成文本(每个节点一段：标题、引脚、连到哪)，核对生成结果用。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static FString DumpEventGraph(UBlueprint* blueprint);

	// 改蓝图(含动画蓝图)所有图里某类节点的属性：节点类名(如"AnimGraphNode_ControlRig")、节点里的属性名(动画节点的属性在它的"Node"结构里，
	// 先在节点上找、找不到再到Node结构里找)、值(属性的文本形式)。返回改了几个节点。不编译不存盘，改完调CompileAndSave。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static int32 SetNodeProperty(UBlueprint* blueprint, const FString& nodeClassName, const FString& propertyName, const FString& value);

	// 把蓝图所有图里输入引脚默认值(文本)中的from换成to，返回改了几个引脚。不编译不存盘，改完调CompileAndSave。
	// 用途：挂载路径改名后修节点里写成文本的资产路径(比如ApplyChange的change参数里的"/Test/..."，改名时引擎不会跟着改)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools|Blueprint")
	static int32 ReplaceInPinDefaults(UBlueprint* blueprint, const FString& from, const FString& to);
};
