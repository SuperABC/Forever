#include "weapon_pistol.h"

#include "common/handle.h"
#include "common/json.h"

using namespace std;

int PistolWeapon::count = 0;

PistolWeapon::PistolWeapon(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* PistolWeapon::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void PistolWeapon::SetProperty() {
	fireMode = FireMode::Hitscan;
	// 开火后的特效和伤害由武器脚本(Resource/Story/weapon_pistol.script)响应weapon_fire事件完成。
	milestoneNames = { "weapon_pistol" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本
	fireRate = 0.2f;     // 每秒最多5发
	fullAuto = false;
	maxRange = 5000.f;    // 50米
	baseSpread = 0.f;      // 随机散射半角(度)，暂时设成0=没有散射
	magazineCapacity = 8;
	reloadDuration = 2.f;

	// 武器模型：自己建的静态网格(Tools/Internal/Props/fam_weapon.py)，带瞄具和sight/muzzle/grip插槽，见weapon_mod.h/ForeverWeaponVisualComponent.md。
	firstPersonMeshPath = "/Game/Asset/Weapon/Mesh/SM_Weapon_Pistol.SM_Weapon_Pistol";

	// 模型是真实尺寸(长20cm)，不缩放。
	modelScale = 1.f;

	// 瞄准锚点/背枪锚点(枪托)在Core给的基础位置上的微调(不填=基础位置)，见weapon_mod.h。
	// 只调这两个，不用anchorOffset：手枪瞄准时更靠前+20(第一视角才看得到)。
	attachOffsetX = 19.3f;
	attachOffsetZ = 12.f;
	backOffsetX = -5.f;
	backOffsetY = -8.f;
	backOffsetZ = 6.5f;
	muzzleOffsetX = 18.95f;
	muzzleOffsetZ = 0.f;

	// 后坐力比步枪轻——手枪单手持握，仿PUBG手枪的后坐力手感，垂直方向按范围随机取值。
	recoilPitchMin = 1.2f;
	recoilPitchMax = 2.f;
	recoilYawMin = -1.2f;
	recoilYawMax = 1.2f;

	ammoType = "asset_ammo_pistol";
	// 武器HUD(准星/弹药/换弹进度)，Tools/Internal/make_weapon_huds.py生成，见UI/WeaponHudWidget.md。
	hudWidgetPath = "/Game/Blueprint/UI/Weapon/WBP_PistolHud";
}
