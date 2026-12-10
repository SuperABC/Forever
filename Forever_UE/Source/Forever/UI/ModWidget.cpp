#include "UI/ModWidget.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Player/ForeverPlayerController.h"

#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"

namespace {
	AForeverPlayerController* FindController(const UObject* context) {
		UWorld* world = context ? context->GetWorld() : nullptr;
		return world ? Cast<AForeverPlayerController>(world->GetFirstPlayerController()) : nullptr;
	}
}

AActor* UModWidget::GetOwnerActor() const
{
	return ownerActor.Get();
}

bool UModWidget::ApplyChange(const FString& change)
{
	UWorld* world = GetWorld();
	if (!world) return false;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
	UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr;
	return story && story->ApplyChangeAs(ownerActor.Get(), ownerScriptKey, change);
}

void UModWidget::CloseSelf()
{
	if (AForeverPlayerController* controller = FindController(this)) controller->CloseModWidget(this);
	else RemoveFromParent();
}

void UModWidget::SetupModWidget(AActor* owner, const FString& scriptKey, bool bModal)
{
	ownerActor = owner;
	bHadOwner = owner != nullptr;
	ownerScriptKey = scriptKey;
	bModalWidget = bModal;
}

UWidget* UModWidget::GetInitialFocusWidget() const
{
	return initialFocus.IsNone() || !WidgetTree ? nullptr : WidgetTree->FindWidget(initialFocus);
}

UModWidget* UModWidgetLibrary::ShowWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass, bool bModal)
{
	AForeverPlayerController* controller = FindController(owner);
	return controller ? controller->ShowModWidget(owner, widgetClass, bModal) : nullptr;
}

void UModWidgetLibrary::HideWidget(AActor* owner, TSubclassOf<UModWidget> widgetClass)
{
	if (AForeverPlayerController* controller = FindController(owner)) controller->HideModWidget(owner, widgetClass);
}
