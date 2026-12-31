#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ForeverChangeLibrary.generated.h"

// 给蓝图(主要是mod插件里的蓝图)用的脚本接口：任何Actor都能直接执行任意Change，或者给它所属的脚本发事件。
// 不需要给Actor挂任何组件；什么时候调(命中、重叠、定时器、按键……)由蓝图自己的事件决定。见ForeverChangeLibrary.md。
UCLASS()
class FOREVER_API UForeverChangeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 立即执行一个或一组Change。change是JSON文本，写法和.script里"changes"的条目完全一样：一个对象
	//   { "type": "area_damage", "position": "$$local.position", "radius": "800", "damage": "250" }
	// 或一个由这样的对象组成的数组。所有Change类型都支持(set_value、jump_time、spawn_actor、sound_effect……)。
	// 字段值是脚本表达式：$$self=caller所属的脚本的变量，$$local=caller用SetLocalXxx登记的变量，不带前缀的是全局变量。
	// caller所属的脚本：caller是spawn_actor/spawn_effect生成的=生成它的那个脚本；caller是载具/物品=它自己的脚本；
	// 都不是=没有$$self(读出来是空)。JSON写错、类型不认识：打一条Warning，返回false，什么都不执行。
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static bool ApplyChange(AActor* caller, const FString& change);

	// 给caller所属的脚本发一个actor_event事件(见Dependence/story/event.md)：$$local.name=name，另带caller登记的全部局部变量。
	// 由.script里的触发器决定做什么，想把数值留在脚本里时用它。caller不属于任何脚本返回false。
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static bool SendScriptEvent(AActor* caller, const FString& name);

	// 登记caller的局部变量，之后ApplyChange的表达式和SendScriptEvent的事件里用$$local.<name>读。
	// 一直保留到再次设置同名变量、ClearLocals或caller销毁。向量同时提供"(x, y, z)"字符串形式($$local.name，
	// 可以直接填给position/direction/normal字段)和$$local.name.x/.y/.z分量。
	// 变量名不能叫name(被事件名占用)：打一条Warning，不登记。
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static void SetLocalString(AActor* caller, const FString& name, const FString& value);
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static void SetLocalNumber(AActor* caller, const FString& name, float value);
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static void SetLocalVector(AActor* caller, const FString& name, FVector value);
	UFUNCTION(BlueprintCallable, Category = "Forever|Script", meta = (DefaultToSelf = "caller"))
	static void ClearLocals(AActor* caller);
};
