#pragma once

#include "CoreMinimal.h"
#include "UI/ModWidget.h"
#include "WeaponHudWidget.generated.h"

class AForeverCharacter;
class UForeverWeaponComponent;

// 武器HUD界面蓝图的父类(WeaponMod::hudWidgetPath指向的蓝图要继承它)：玩家操控的角色装备这把武器时由
// UForeverWeaponComponent显示，卸下/切换/下车时关掉。所有者(GetOwnerActor)是拿着武器的角色。
// 这里只提供读数，准星/弹药/换弹进度条怎么画全在蓝图里(每帧Tick自己来取)。见WeaponHudWidget.md。
UCLASS()
class FOREVER_API UWeaponHudWidget : public UModWidget
{
	GENERATED_BODY()

public:
	// 正在用这把武器瞄准(按住右键)、且HUD该画准星：投掷物瞄准不算；从枪自己的瞄具看(AForeverCharacter::IsLookingThroughSight)也不算，那时准星就是枪上的瞄具。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	bool IsAiming() const;

	// 弹匣里还剩几发。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	int32 GetCurrentAmmo() const;

	// 弹匣容量，0=这把武器不用弹药(相机)。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	int32 GetMagazineCapacity() const;

	// 背包里这把武器的备弹总数(按WeaponMod::ammoType数)。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	int32 GetReserveAmmo() const;

	// 正在换弹。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	bool IsReloading() const;

	// 换弹进度0~1，不在换弹时为0。
	UFUNCTION(BlueprintPure, Category = "Forever|Weapon")
	float GetReloadProgress() const;

	// 开火回调：每次开火(通过了瞄准/冷却/弹药检查)调一次，在射线或截屏之前、同一帧里。
	// 基类什么都不做，HUD蓝图按需重写(相机：这一帧隐藏手上的模型、快门闪白)。霰弹枪一次开火多颗弹丸也只调一次。
	UFUNCTION(BlueprintImplementableEvent, Category = "Forever|Weapon")
	void OnFire();

private:
	AForeverCharacter* GetCharacter() const;
	UForeverWeaponComponent* GetWeaponComponent() const;
};
