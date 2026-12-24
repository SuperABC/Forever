#include "Framework/ForeverTimeDilationSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

const FName FForeverTimeReason::Pause(TEXT("pause"));
const FName FForeverTimeReason::Map(TEXT("map"));
const FName FForeverTimeReason::Puzzle(TEXT("puzzle"));
const FName FForeverTimeReason::Shop(TEXT("shop"));
const FName FForeverTimeReason::DialogHistory(TEXT("dialog_history"));
const FName FForeverTimeReason::ThrowList(TEXT("throw_list"));
const FName FForeverTimeReason::LodFreeze(TEXT("lod_freeze"));
const FName FForeverTimeReason::Death(TEXT("death"));

UForeverTimeDilationSubsystem* UForeverTimeDilationSubsystem::Get(const UObject* worldContext) {
	if (!worldContext || !GEngine) return nullptr;
	UWorld* world = GEngine->GetWorldFromContextObject(worldContext, EGetWorldErrorMode::ReturnNull);
	return world ? world->GetSubsystem<UForeverTimeDilationSubsystem>() : nullptr;
}

void UForeverTimeDilationSubsystem::SetPaused(const UObject* worldContext, FName reason, bool bPaused) {
	if (UForeverTimeDilationSubsystem* subsystem = Get(worldContext)) subsystem->Pause(reason, bPaused);
}

void UForeverTimeDilationSubsystem::SetSlowMotion(const UObject* worldContext, FName reason, float dilation) {
	if (UForeverTimeDilationSubsystem* subsystem = Get(worldContext)) subsystem->SlowMotion(reason, dilation);
}

bool UForeverTimeDilationSubsystem::IsPaused(const UObject* worldContext) {
	const UForeverTimeDilationSubsystem* subsystem = Get(worldContext);
	return subsystem && subsystem->HasPause();
}

void UForeverTimeDilationSubsystem::Reset(const UObject* worldContext) {
	if (UForeverTimeDilationSubsystem* subsystem = Get(worldContext)) subsystem->ResetAll();
}

void UForeverTimeDilationSubsystem::Pause(FName reason, bool bPaused) {
	if (bPaused) pauseReasons.Add(reason);
	else pauseReasons.Remove(reason);
	Apply();
}

void UForeverTimeDilationSubsystem::SlowMotion(FName reason, float dilation) {
	if (dilation >= 1.f) slowMotions.Remove(reason);
	else slowMotions.Add(reason, FMath::Max(dilation, 0.f));
	Apply();
}

void UForeverTimeDilationSubsystem::ResetAll() {
	pauseReasons.Reset();
	slowMotions.Reset();
	Apply();
}

void UForeverTimeDilationSubsystem::Apply() {
	UWorld* world = GetWorld();
	if (!world) return;
	// 有人要求暂停就是0(引擎会夹到WorldSettings的最小值，默认0.0001)；否则取最慢的那个慢放；都没有就是1。
	float dilation = 1.f;
	if (pauseReasons.Num() > 0) {
		dilation = 0.f;
	}
	else {
		for (const TPair<FName, float>& slow : slowMotions) dilation = FMath::Min(dilation, slow.Value);
	}
	UGameplayStatics::SetGlobalTimeDilation(world, dilation);
}
