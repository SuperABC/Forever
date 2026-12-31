#include "Framework/ForeverUISubsystem.h"

#include "Framework/ForeverTimeDilationSubsystem.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverDeathFrameworkComponent.h"
#include "Input/ForeverKeyBindingSubsystem.h"
#include "Player/ForeverPlayerController.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SWidget.h"
#include "Components/Widget.h"

UForeverUISubsystem* UForeverUISubsystem::Get(const UObject* worldContext) {
	if (!worldContext || !GEngine) return nullptr;
	UWorld* world = GEngine->GetWorldFromContextObject(worldContext, EGetWorldErrorMode::ReturnNull);
	return world ? world->GetSubsystem<UForeverUISubsystem>() : nullptr;
}

void UForeverUISubsystem::Prune() {
	for (int32 i = panels.Num() - 1; i >= 0; --i) {
		UWidget* widget = panels[i].Widget.Get();
		if (widget && widget->IsVisible() && widget->IsInViewport()) continue;
		if (widget && !panels[i].PauseReason.IsNone()) {
			UForeverTimeDilationSubsystem::SetPaused(widget, panels[i].PauseReason, false);
		}
		panels.RemoveAt(i);
	}
}

void UForeverUISubsystem::PushPanel(UWidget* Widget, EForeverUIInputMode InputMode, FName PauseReason,
	UWidget* FocusWidget, int32 Layer) {
	if (!Widget) return;
	Prune();
	if (FPanel* existing = FindPanel(Widget)) {
		if (existing->PauseReason != PauseReason) {
			if (!existing->PauseReason.IsNone()) {
				UForeverTimeDilationSubsystem::SetPaused(Widget, existing->PauseReason, false);
			}
			if (!PauseReason.IsNone()) {
				UForeverTimeDilationSubsystem::SetPaused(Widget, PauseReason, true);
			}
		}
		existing->InputMode = InputMode;
		existing->PauseReason = PauseReason;
		existing->FocusWidget = FocusWidget;
		existing->Layer = Layer;
		const FPanel copy = *existing;
		panels.RemoveAt(panels.IndexOfByPredicate([Widget](const FPanel& p) { return p.Widget.Get() == Widget; }));
		panels.Add(copy);
	}
	else {
		FPanel panel;
		panel.Widget = Widget;
		panel.InputMode = InputMode;
		panel.PauseReason = PauseReason;
		panel.FocusWidget = FocusWidget;
		panel.Layer = Layer;
		panels.Add(panel);
		if (!PauseReason.IsNone()) UForeverTimeDilationSubsystem::SetPaused(Widget, PauseReason, true);
	}
	panels.StableSort([](const FPanel& a, const FPanel& b) { return a.Layer < b.Layer; });
	ApplyTopInput();
}

void UForeverUISubsystem::RemovePanel(const UWidget* Widget) {
	Prune();
	bool removed = false;
	for (int32 i = panels.Num() - 1; i >= 0; --i) {
		if (panels[i].Widget.Get() != Widget) continue;
		UWidget* widget = panels[i].Widget.Get();
		if (widget && !panels[i].PauseReason.IsNone()) {
			UForeverTimeDilationSubsystem::SetPaused(widget, panels[i].PauseReason, false);
		}
		panels.RemoveAt(i);
		removed = true;
	}
	ApplyTopInput();
	(void)removed;
}

void UForeverUISubsystem::Refresh() {
	Prune();
	ApplyTopInput();
}

bool UForeverUISubsystem::CanOpen(const UWidget* Widget, const FForeverUIOpenPolicy& Policy) const {
	const_cast<UForeverUISubsystem*>(this)->Prune();
	UWorld* world = GetWorld();
	if (!world) return false;
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
	if (!Policy.bIgnorePlayerDead && framework) {
		const UForeverDeathFrameworkComponent* death = framework->GetDeathFramework();
		if (death && death->IsPlayerDead()) return false;
	}
	if (Policy.bBlockDuringTimeSkip && framework && framework->IsTimeSkipping()) return false;
	if (Policy.bBlockWhenPaused && UForeverTimeDilationSubsystem::IsPaused(this)) return false;
	if (Policy.bExclusive) {
		for (const FPanel& panel : panels) {
			if (panel.Widget.Get() != Widget) return false;
		}
	}
	return true;
}

void UForeverUISubsystem::BindPanelKeys(UWidget* Widget, FName ToggleBinding, FName CloseBinding,
	FName ReleaseBinding, bool bCloseOnEscape, TFunction<void()> CloseAction) {
	FPanel* panel = FindPanel(Widget);
	if (!panel) return;
	panel->ToggleBinding = ToggleBinding;
	panel->CloseBinding = CloseBinding;
	panel->ReleaseBinding = ReleaseBinding;
	panel->bCloseOnEscape = bCloseOnEscape;
	panel->CloseAction = MoveTemp(CloseAction);
}

namespace {
	FKey GetBindingKey(const UWorld* World, FName BindingName) {
		if (!World || BindingName.IsNone()) return EKeys::Invalid;
		UGameInstance* gameInstance = World->GetGameInstance();
		UForeverKeyBindingSubsystem* keyBindings = gameInstance ? gameInstance->GetSubsystem<UForeverKeyBindingSubsystem>() : nullptr;
		return keyBindings ? keyBindings->GetKey(BindingName) : EKeys::Invalid;
	}
}

bool UForeverUISubsystem::HandleKeyDown(UWidget* Owner, const FKey& Key, bool bAllowToggle) {
	Prune();
	if (panels.Num() == 0 || panels.Last().Widget.Get() != Owner) return false;
	const FPanel panel = panels.Last();
	bool close = panel.bCloseOnEscape && Key == GetBindingKey(GetWorld(), FName(TEXT("ClosePanel")));
	if (!close && !panel.CloseBinding.IsNone()) close = Key == GetBindingKey(GetWorld(), panel.CloseBinding);
	if (!close && bAllowToggle && !panel.ToggleBinding.IsNone()) close = Key == GetBindingKey(GetWorld(), panel.ToggleBinding);
	if (!close || !panel.CloseAction) return false;
	TFunction<void()> closeAction = panel.CloseAction;
	closeAction();
	return true;
}

bool UForeverUISubsystem::HandleInputReleased(UWidget* Owner, const FKey& Key) {
	Prune();
	if (panels.Num() == 0 || panels.Last().Widget.Get() != Owner) return false;
	const FPanel panel = panels.Last();
	if (panel.ReleaseBinding.IsNone() || Key != GetBindingKey(GetWorld(), panel.ReleaseBinding) || !panel.CloseAction) return false;
	TFunction<void()> closeAction = panel.CloseAction;
	closeAction();
	return true;
}

bool UForeverUISubsystem::HandleInputReleasedByMouseState(UWidget* Owner) {
	Prune();
	if (panels.Num() == 0 || panels.Last().Widget.Get() != Owner) return false;
	const FPanel panel = panels.Last();
	if (panel.ReleaseBinding.IsNone() || !panel.CloseAction) return false;
	const FKey key = GetBindingKey(GetWorld(), panel.ReleaseBinding);
	if (!key.IsMouseButton() || !FSlateApplication::IsInitialized()) return false;
	if (FSlateApplication::Get().GetPressedMouseButtons().Contains(key)) return false;
	TFunction<void()> closeAction = panel.CloseAction;
	closeAction();
	return true;
}

UForeverUISubsystem::FPanel* UForeverUISubsystem::FindPanel(const UWidget* Widget) {
	for (FPanel& panel : panels) if (panel.Widget.Get() == Widget) return &panel;
	return nullptr;
}

const UForeverUISubsystem::FPanel* UForeverUISubsystem::FindPanel(const UWidget* Widget) const {
	for (const FPanel& panel : panels) if (panel.Widget.Get() == Widget) return &panel;
	return nullptr;
}

bool UForeverUISubsystem::HasPanels() const {
	const_cast<UForeverUISubsystem*>(this)->Prune();
	return panels.Num() > 0;
}

bool UForeverUISubsystem::HasPanel(const UWidget* Widget) const {
	const_cast<UForeverUISubsystem*>(this)->Prune();
	return FindPanel(Widget) != nullptr;
}

bool UForeverUISubsystem::IsTop(const UWidget* Widget) const {
	const_cast<UForeverUISubsystem*>(this)->Prune();
	return panels.Num() > 0 && panels.Last().Widget.Get() == Widget;
}

void UForeverUISubsystem::SetAltCursor(bool bEnabled) {
	if (bAltCursor == bEnabled) return;
	bAltCursor = bEnabled;
	ApplyTopInput();
}

void UForeverUISubsystem::ApplyTopInput() {
	UWorld* world = GetWorld();
	if (!world) return;
	AForeverPlayerController* controller = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(world, 0));
	if (!controller) return;

	UWidget* topWidget = nullptr;
	FPanel* top = nullptr;
	for (int32 i = panels.Num() - 1; i >= 0; --i) {
		UWidget* widget = panels[i].Widget.Get();
		if (widget && widget->IsVisible() && widget->IsInViewport()) {
			top = &panels[i];
			topWidget = widget;
			break;
		}
	}
	if (!topWidget) {
		if (bAltCursor) {
			controller->bShowMouseCursor = true;
			FInputModeGameAndUI mode;
			mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			mode.SetHideCursorDuringCapture(false);
			controller->SetInputMode(mode);
		}
		else {
			controller->bShowMouseCursor = false;
			UWidgetBlueprintLibrary::SetInputMode_GameOnly(controller);
			UWidgetBlueprintLibrary::SetFocusToGameViewport();
		}
		return;
	}

	UWidget* focus = top->FocusWidget.Get() ? top->FocusWidget.Get() : topWidget;
	controller->bShowMouseCursor = true;
	if (top->InputMode == EForeverUIInputMode::GameAndUI) {
		FInputModeGameAndUI mode;
		mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		mode.SetHideCursorDuringCapture(false);
		if (focus) mode.SetWidgetToFocus(focus->TakeWidget());
		controller->SetInputMode(mode);
		if (focus) focus->SetUserFocus(controller);
	}
	else {
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(controller, focus, EMouseLockMode::DoNotLock, false);
		if (focus) focus->SetKeyboardFocus();
	}
}
