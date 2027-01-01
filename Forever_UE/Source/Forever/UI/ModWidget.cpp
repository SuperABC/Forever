#include "UI/ModWidget.h"

#include "Framework/CoreGuard.h"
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

	UForeverStoryFrameworkComponent* FindStory(const UObject* context) {
		UWorld* world = context ? context->GetWorld() : nullptr;
		AForeverFrameworkActor* framework = world ? Cast<AForeverFrameworkActor>(
			UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass())) : nullptr;
		return framework ? framework->GetStoryFramework() : nullptr;
	}
}

AActor* UModWidget::GetOwnerActor() const
{
	return ownerActor.Get();
}

bool UModWidget::ApplyChange(const FString& change)
{
	bool result = false;
	CoreGuard::RunBoundary(TEXT("UModWidget::ApplyChange"), [&]() {
		UForeverStoryFrameworkComponent* story = FindStory(this);
		result = story && story->ApplyChangeAs(ownerActor.Get(), ownerScriptKey, change);
	});
	return result;
}

double UModWidget::EvaluateNumber(const FString& expression) const
{
	double result = 0.0;
	CoreGuard::RunBoundary(TEXT("UModWidget::EvaluateNumber"), [&]() {
		UForeverStoryFrameworkComponent* story = FindStory(this);
		ValueType value;
		result = story && story->EvaluateAs(ownerActor.Get(), ownerScriptKey, expression, value) ? ToDouble(value) : 0.0;
	});
	return result;
}

FString UModWidget::EvaluateString(const FString& expression) const
{
	FString result;
	CoreGuard::RunBoundary(TEXT("UModWidget::EvaluateString"), [&]() {
		UForeverStoryFrameworkComponent* story = FindStory(this);
		ValueType value;
		result = story && story->EvaluateAs(ownerActor.Get(), ownerScriptKey, expression, value) ? FString(UTF8_TO_TCHAR(ToString(value).c_str())) : FString();
	});
	return result;
}

bool UModWidget::EvaluateBool(const FString& expression) const
{
	bool result = false;
	CoreGuard::RunBoundary(TEXT("UModWidget::EvaluateBool"), [&]() {
		UForeverStoryFrameworkComponent* story = FindStory(this);
		ValueType value;
		result = story && story->EvaluateAs(ownerActor.Get(), ownerScriptKey, expression, value) && ToBool(value);
	});
	return result;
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

UClass* UModWidgetLibrary::LoadWidgetClass(const FString& rawPath, const TCHAR* who)
{
	FString path = rawPath;
	if (path.IsEmpty()) return nullptr;
	if (!path.Contains(TEXT("."))) path += TEXT(".") + FPackageName::GetShortName(path) + TEXT("_C");
	UClass* widgetClass = LoadClass<UModWidget>(nullptr, *path);
	if (!widgetClass) {
		UE_LOG(LogTemp, Warning, TEXT("%s: failed to load widget class %s (missing, or not a UModWidget blueprint), skipped."), who, *path);
	}
	return widgetClass;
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
