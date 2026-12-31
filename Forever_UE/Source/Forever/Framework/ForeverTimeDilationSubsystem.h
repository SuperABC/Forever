#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForeverTimeDilationSubsystem.generated.h"

// 谁在要求暂停/慢放：每个要改全局时间缩放的系统用自己的名字登记，互不覆盖。
struct FOREVER_API FForeverTimeReason
{
	static const FName Pause;         // 暂停界面
	static const FName Map;           // 地图界面
	static const FName Puzzle;        // 小游戏
	static const FName Shop;          // 商店界面
	static const FName DialogHistory; // 对话历史界面
	static const FName ThrowList;     // 投掷物列表(慢放)
	static const FName LodFreeze;     // 换人/传送/读档后等近处细节建好
	static const FName Death;         // 玩家死亡：慢镜头，然后结算界面停住
};

// 全局时间缩放的唯一出口。暂停按"谁要求的"登记，全部撤销才恢复；慢放各给一个倍率，取最小的。
// 项目里别的地方不要再直接调UGameplayStatics::SetGlobalTimeDilation。详见ForeverTimeDilationSubsystem.md。
UCLASS()
class FOREVER_API UForeverTimeDilationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// worldContext取不到世界或子系统时返回空。
	static UForeverTimeDilationSubsystem* Get(const UObject* worldContext);

	// 便捷入口：取不到子系统时什么都不做。
	// 登记/撤销一个暂停请求。同一个名字重复登记只算一次。
	static void SetPaused(const UObject* worldContext, FName reason, bool bPaused);
	// 登记一个慢放倍率(0~1之间)；倍率>=1等于撤销。
	static void SetSlowMotion(const UObject* worldContext, FName reason, float dilation);
	// 世界现在是不是被停住了(有任何暂停请求)。
	static bool IsPaused(const UObject* worldContext);
	// 清掉全部请求，时间缩放回到1(离开这一局时用)。
	static void Reset(const UObject* worldContext);

	void Pause(FName reason, bool bPaused);
	void SlowMotion(FName reason, float dilation);
	bool HasPause() const { return pauseReasons.Num() > 0; }
	bool HasPause(FName reason) const { return pauseReasons.Contains(reason); }
	void ResetAll();

private:
	// 按当前登记的请求算出时间缩放并写进世界。
	void Apply();

	TSet<FName> pauseReasons;
	TMap<FName, float> slowMotions;
};
