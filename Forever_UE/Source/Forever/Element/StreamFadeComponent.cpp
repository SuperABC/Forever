#include "Element/StreamFadeComponent.h"

#include "Element/StreamFadeMaterials.h"

#include "Components/MeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

namespace {
	TAutoConsoleVariable<float> CVarStreamFadeSeconds(TEXT("Forever.FadeSeconds"), 2.f,
		TEXT("车和市民流式生成/销毁时渐显渐隐的时长(秒)，0=不渐变。"));
}

UStreamFadeComponent::UStreamFadeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UStreamFadeComponent::Appear()
{
	if (CVarStreamFadeSeconds.GetValueOnGameThread() <= 0.f) return;
	SetHidden(1.f);
	bHiding = true; // 让FadeIn认为方向变了
	FadeIn();
}

void UStreamFadeComponent::FadeIn()
{
	if (bHiding) Start(false);
}

void UStreamFadeComponent::FadeOut()
{
	if (!bHiding) Start(true);
}

void UStreamFadeComponent::Start(bool bInHiding)
{
	bHiding = bInHiding;
	if (CVarStreamFadeSeconds.GetValueOnGameThread() > 0.f) {
		SetComponentTickEnabled(true);
	}
	else if (bHiding) {
		hidden = 1.f; // 不渐变：调用方马上就会销毁它，不用换材质
	}
	else {
		ShowNow();
	}
}

void UStreamFadeComponent::ShowNow()
{
	bHiding = false;
	SetHidden(0.f);
	SetComponentTickEnabled(false);
}

void UStreamFadeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float step = DeltaTime / FMath::Max(CVarStreamFadeSeconds.GetValueOnGameThread(), 0.01f);
	SetHidden(FMath::Clamp(hidden + (bHiding ? step : -step), 0.f, 1.f));
	if (hidden == (bHiding ? 1.f : 0.f)) SetComponentTickEnabled(false);
}

void UStreamFadeComponent::SetHidden(float value)
{
	hidden = value;
	if (hidden > 0.f && !bSwapped) SwapToTemplates();
	for (const FStreamFadeSlot& slot : slots) {
		if (UMeshComponent* mesh = slot.mesh.Get()) mesh->SetCustomPrimitiveDataFloat(kHiddenDataIndex, hidden);
	}
	if (hidden <= 0.f && bSwapped) RestoreMaterials();
}

void UStreamFadeComponent::SwapToTemplates()
{
	bSwapped = true;
	UStreamFadeMaterials* materials = GetWorld() ? GetWorld()->GetSubsystem<UStreamFadeMaterials>() : nullptr;
	if (!materials || !GetOwner()) return;
	TInlineComponentArray<UMeshComponent*> meshes;
	GetOwner()->GetComponents(meshes, /*bIncludeFromChildActors=*/true);
	for (UMeshComponent* mesh : meshes) {
		// 只管骨骼网格和静态网格；控件等别的网格组件不是用表面材质画的。
		// 游戏里不显示的(比如相机组件在编辑器里的示意模型)也跳过。
		if (!mesh || mesh->bHiddenInGame || (!mesh->IsA<USkinnedMeshComponent>() && !mesh->IsA<UStaticMeshComponent>())) continue;
		for (int32 i = 0; i < mesh->GetNumMaterials(); i++) {
			UMaterialInterface* source = mesh->GetMaterial(i);
			UMaterialInterface* fade = materials->Acquire(source);
			if (!fade) continue;
			FStreamFadeSlot& slot = slots.AddDefaulted_GetRef();
			slot.mesh = mesh;
			slot.index = i;
			slot.source = source;
			slot.sourceOverride = mesh->OverrideMaterials.IsValidIndex(i) ? mesh->OverrideMaterials[i].Get() : nullptr;
			slot.fade = fade;
			mesh->SetMaterial(i, fade);
		}
	}
}

void UStreamFadeComponent::RestoreMaterials()
{
	bSwapped = false;
	UStreamFadeMaterials* materials = GetWorld() ? GetWorld()->GetSubsystem<UStreamFadeMaterials>() : nullptr;
	for (const FStreamFadeSlot& slot : slots) {
		// 渐变期间别处又换过材质的槽不动。
		UMeshComponent* mesh = slot.mesh.Get();
		if (mesh && mesh->GetMaterial(slot.index) == slot.fade) mesh->SetMaterial(slot.index, slot.sourceOverride);
		if (materials) materials->Release(slot.source);
	}
	slots.Reset();
}

void UStreamFadeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Actor要没了，材质不用换回去，只归还借用计数。
	if (UStreamFadeMaterials* materials = GetWorld() ? GetWorld()->GetSubsystem<UStreamFadeMaterials>() : nullptr) {
		for (const FStreamFadeSlot& slot : slots) materials->Release(slot.source);
	}
	slots.Reset();
	Super::EndPlay(EndPlayReason);
}
