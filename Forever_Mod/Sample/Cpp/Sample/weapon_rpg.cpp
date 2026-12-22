#include "weapon_rpg.h"

#include "common/handle.h"
#include "common/json.h"

using namespace std;

int RpgWeapon::count = 0;

RpgWeapon::RpgWeapon() : id(count++) {
}

const char* RpgWeapon::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void RpgWeapon::SetProperty() {
	// 火箭筒：单发(装填一发、换弹3秒)，射线只用来给脚本提供瞄准点(weapon_fire的hit)，射线本身不造成任何伤害；
	// 开火后脚本(Forever_Mod/Sample/Resource/weapon_rpg.script)用spawn_actor在枪口放出火箭弹蓝图(/Sample/RPG7/Actor/BP_RPG7Rocket)，
	// 撞到东西后的爆炸特效/音效/范围伤害都在火箭弹蓝图里用ApplyChange做(同坦克炮弹)。
	fireMode = FireMode::Launch;      // 射线只算瞄准点，伤害是火箭弹自己的(主程序不拿这条射线打碎窗)
	milestoneNames = { "weapon_rpg" };
	fireRate = 1.f;
	fullAuto = false;
	maxRange = 50000.f;    // 500米，瞄准点射线的最远距离
	baseSpread = 0.f;
	magazineCapacity = 1;
	reloadDuration = 3.f;

	// 发射器是空的(火箭弹是开火时才出现的独立Actor)。模型是自己建的(Forever_UE/Tools/Internal/Props/fam_weapon.py)：原点在筒尾轴线上、
	// 筒口朝+X，左侧带光学瞄具和折叠机械瞄具，网格上有sight/muzzle/grip三个插槽。资产在Sample插件里(/Sample/Model)，外部mod的武器验证用。
	assetPath = "/Sample/Model/Mesh/SM_Weapon_Rpg.SM_Weapon_Rpg";

	// 3D变换：缩放和枪口位置按实测模型尺寸估(见weapon_rpg.md)，挂载偏移先沿用步枪，后面再调。
	modelScale = 1.f;
	attachOffsetX = -24.f; // 瞄准时比步枪靠后：模型长95.7cm的1/4
	attachOffsetY = 7.5f;  // 瞄准时比步枪靠右：模型宽(瞄准时侧向约15cm)的一半
	attachOffsetZ = 15.f;  // 瞄准时比步枪高15cm
	// 背枪：模型长95cm，瞄具在左侧伸出8.6cm、背右肩时朝向后背，所以比步枪多往后退一点。
	backOffsetX = -7.2f;
	backOffsetY = -9.6f;
	backOffsetZ = -32.f;
	muzzleOffsetX = 95.f;
	muzzleOffsetZ = 0.f;

	// 单发后坐力很大。
	recoilPitchMin = 5.f;
	recoilPitchMax = 7.f;
	recoilYawMin = -1.f;
	recoilYawMax = 1.f;

	ammoType = "asset_ammo_rpg";
	// 武器HUD：测距刻度准星+弹药+换弹进度，Sample工程Scripts/make_rpg_hud.py生成。
	hudWidgetPath = "/Sample/RPG7/UI/WBP_RpgHud";
}
