#include "weapon_shotgun.h"

#include "common/handle.h"
#include "common/json.h"

using namespace std;

int ShotgunWeapon::count = 0;

ShotgunWeapon::ShotgunWeapon() : id(count++) {
}

const char* ShotgunWeapon::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ShotgunWeapon::SetProperty() {
	// 近距离高伤害、射速慢、泵动式(单发)。一次开火射出pelletCount颗弹丸，每颗独立散射、各发一次weapon_fire事件、
	// 独立结算伤害，所以weapon_shotgun.script里的伤害是单颗弹丸的伤害(8颗全中约120)。
	fireMode = FireMode::Hitscan;
	// 开火后的特效和伤害由武器脚本(Resource/Story/weapon_shotgun.script)响应weapon_fire事件完成。
	milestoneNames = { "weapon_shotgun" };
	fireRate = 0.9f;
	fullAuto = false;
	maxRange = 2500.f;     // 25米，射程短
	baseSpread = 2.5f;     // 随机散射半角(度)
	pelletCount = 8;
	magazineCapacity = 6;
	reloadDuration = 2.5f;

	firstPersonMeshPath = "/Game/Asset/Weapon/Mesh/SM_Weapon_Shotgun.SM_Weapon_Shotgun";

	// 模型是真实尺寸，不缩放；挂载偏移是按新模型算的，没在游戏里调过。
	modelScale = 1.f;
	attachOffsetX = -18.2f;
	attachOffsetZ = 4.9f;
	backOffsetX = -7.4f;
	backOffsetY = -1.1f;
	backOffsetZ = -32.2f;
	muzzleOffsetX = 97.5f;
	muzzleOffsetZ = 4.5f;

	// 单发后坐力大，范围比步枪宽。
	recoilPitchMin = 3.f;
	recoilPitchMax = 4.5f;
	recoilYawMin = -1.5f;
	recoilYawMax = 1.5f;

	ammoType = "asset_ammo_shotgun";
	// 武器HUD(准星/弹药/换弹进度)，Tools/Internal/make_weapon_huds.py生成，见UI/WeaponHudWidget.md。
	hudWidgetPath = "/Game/Blueprint/UI/Weapon/WBP_ShotgunHud";
}
