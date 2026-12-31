#include "UI/WeaponHudWidget.h"

#include "Player/ForeverCharacter.h"
#include "Player/ForeverWeaponComponent.h"

AForeverCharacter* UWeaponHudWidget::GetCharacter() const
{
	return Cast<AForeverCharacter>(GetOwnerActor());
}

UForeverWeaponComponent* UWeaponHudWidget::GetWeaponComponent() const
{
	AForeverCharacter* character = GetCharacter();
	return character ? character->GetWeaponComponent() : nullptr;
}

bool UWeaponHudWidget::IsAiming() const
{
	AForeverCharacter* character = GetCharacter();
	return character && character->IsAiming() && !character->IsAimingThrow();
}

int32 UWeaponHudWidget::GetCurrentAmmo() const
{
	UForeverWeaponComponent* weapon = GetWeaponComponent();
	return weapon ? weapon->GetCurrentAmmo() : 0;
}

int32 UWeaponHudWidget::GetMagazineCapacity() const
{
	UForeverWeaponComponent* weapon = GetWeaponComponent();
	return weapon ? weapon->GetMagazineCapacity() : 0;
}

int32 UWeaponHudWidget::GetReserveAmmo() const
{
	UForeverWeaponComponent* weapon = GetWeaponComponent();
	return weapon ? weapon->GetReserveAmmo() : 0;
}

bool UWeaponHudWidget::IsReloading() const
{
	UForeverWeaponComponent* weapon = GetWeaponComponent();
	return weapon && weapon->IsReloading();
}

float UWeaponHudWidget::GetReloadProgress() const
{
	UForeverWeaponComponent* weapon = GetWeaponComponent();
	return weapon ? weapon->GetReloadProgress() : 0.f;
}
