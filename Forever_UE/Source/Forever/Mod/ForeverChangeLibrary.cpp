#include "Mod/ForeverChangeLibrary.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"

namespace {
	// caller所在世界的故事框架组件；菜单关卡/编辑器预览里没有框架Actor，返回nullptr(所有接口都变成空操作)。
	UForeverStoryFrameworkComponent* FindStory(const AActor* caller) {
		UWorld* world = caller ? caller->GetWorld() : nullptr;
		if (!world) return nullptr;
		AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
			UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
		return framework ? framework->GetStoryFramework() : nullptr;
	}
}

bool UForeverChangeLibrary::ApplyChange(AActor* caller, const FString& change)
{
	UForeverStoryFrameworkComponent* story = FindStory(caller);
	return story && story->ApplyActorChange(caller, change);
}

bool UForeverChangeLibrary::SendScriptEvent(AActor* caller, const FString& name)
{
	UForeverStoryFrameworkComponent* story = FindStory(caller);
	return story && story->SendActorEvent(caller, name);
}

void UForeverChangeLibrary::SetLocalString(AActor* caller, const FString& name, const FString& value)
{
	if (UForeverStoryFrameworkComponent* story = FindStory(caller)) story->SetActorLocal(caller, name, value);
}

void UForeverChangeLibrary::SetLocalNumber(AActor* caller, const FString& name, float value)
{
	if (UForeverStoryFrameworkComponent* story = FindStory(caller)) story->SetActorLocal(caller, name, static_cast<double>(value));
}

void UForeverChangeLibrary::SetLocalVector(AActor* caller, const FString& name, FVector value)
{
	if (UForeverStoryFrameworkComponent* story = FindStory(caller)) story->SetActorLocal(caller, name, value);
}

void UForeverChangeLibrary::ClearLocals(AActor* caller)
{
	if (UForeverStoryFrameworkComponent* story = FindStory(caller)) story->ClearActorLocals(caller);
}
