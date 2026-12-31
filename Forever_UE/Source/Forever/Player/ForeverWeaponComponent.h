#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ForeverWeaponComponent.generated.h"

class Weapon;
class AForeverCharacter;
class UModWidget;

// 挂在AForeverCharacter上的武器组件：开火/换弹/切枪等逻辑在本类，每次开火通过Story发weapon_fire
// 给武器脚本，伤害/击杀由脚本里的Change结算，见ForeverWeaponComponent.md。
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FOREVER_API UForeverWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UForeverWeaponComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 按WeaponFactory里注册的id切换武器；id未注册/未启用时静默保留当前武器。
	// 返回是否装备成功(id没启用则保持原状返回false)。
	bool EquipWeapon(const FString& weaponId);

	// 按下/松开开火键。单发武器只在按下瞬间打一发；全自动武器按住期间由TickComponent按冷却连发。
	void StartFire();
	void StopFire();

	// 手动换弹，备弹在换弹计时结束时才扣(见md)。
	void Reload();

	bool IsReloading() const { return bReloading; }
	// 换弹进度0~1，不在换弹时为0(武器HUD的进度条用)。
	float GetReloadProgress() const;
	// 背包里当前武器的备弹总数(Player::CountByType(ammoType))，没有武器/不用弹药为0。
	int32 GetReserveAmmo() const;
	int32 GetCurrentAmmo() const { return currentAmmo; }
	// 读档恢复弹匣余量(夹到[0, 弹匣容量])。
	void SetCurrentAmmo(int32 value);
	// 弹匣余量跟着肩膀槽位上的Asset走(1=左肩，2=右肩，0=不绑定)：ActivateShoulderWeapon装备后调，余量变化时写回那个Asset。
	// 只存槽位、写回时现取Asset，不缓存Asset指针(拖走/丢掉后不会悬空)。
	void SetSourceSlot(int32 slot) { sourceSlot = slot; }
	int32 GetMagazineCapacity() const;

	// 手上是否激活了武器。
	bool HasWeapon() const { return currentWeapon != nullptr; }
	// 当前装备的武器(没有则nullptr)，只读用：UForeverStoryFrameworkComponent::FindScriptByKey按"weapon:<id>"找武器脚本。
	Weapon* GetWeapon() const { return currentWeapon; }

	// 清空当前武器，不装备新的(切到空肩膀时手上要跟着空下来)。
	void ClearWeapon();

	// 预热截屏的GPU回读：第一次截屏要初始化回读资源(约0.5s卡顿)，先偷偷截一张丢掉，
	// 把这次卡顿放到加载界面(AForeverFrameworkActor的"预热截屏"阶段)。整个进程只做一次。
	static void WarmUpScreenshot();

private:
	// 一次开火：瞄准/冷却/弹药检查通过后，按WeaponMod的FireMode分派到下面各自的结算路径。
	void Fire();
	// Hitscan/Launch：pelletCount颗弹丸各从摄像机打一条射线，每颗发一次weapon_fire事件给武器脚本，特效和伤害由脚本的Change完成。
	void FireHitscan(AForeverCharacter* character);
	// 每次开火的后坐力(一次开火只踢一次)。
	void ApplyRecoil(AForeverCharacter* character);
	// Custom(相机等)：调Weapon::FireCustom → WeaponMod::OnFire，mod通过RequestHandle向Core发请求(相机=截屏)。
	void FireCustom(AForeverCharacter* character);

	// 非拥有引用：Weapon由Player常驻持有、不随装备增删(见ForeverWeaponComponent.md"武器装备")。
	Weapon* currentWeapon = nullptr;

	int32 currentAmmo = 0;
	int32 sourceSlot = 0;
	// 把currentAmmo写回sourceSlot上的Asset(没有绑定/不用弹药的武器什么都不做)。
	void SyncAmmoToAsset();
	// 武器HUD(WeaponMod::hudWidgetPath)：装备时加载类；TickComponent里按"有武器且正被玩家操控"开关，
	// 所以切枪、卸下、上下车、换人都不用各自去关。界面归AForeverPlayerController管，这里只记弱引用。
	UPROPERTY()
	TSubclassOf<UModWidget> hudClass;
	TWeakObjectPtr<UModWidget> hudWidget;
	void UpdateHud();
	void CloseHud();

	float lastFireTime = -1000.f;
	bool bWantsToFire = false;
	bool bReloading = false;
	float reloadEndTime = 0.f;
};
