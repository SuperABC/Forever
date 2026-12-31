#include "asset_rpg.h"

using namespace std;

int RpgWeaponAsset::count = 0;

RpgWeaponAsset::RpgWeaponAsset() : id(count++) {
}

const char* RpgWeaponAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void RpgWeaponAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 7.0f;
	size = 12.0f;
	weapon = true;
	stackable = false; // 带单件弹匣/使用状态，不能和另一把合并成一堆
	weaponType = "weapon_rpg";
	milestoneNames = { "asset_test" }; // 测试脚本：捡起/获得/扣除/丢弃选项，见Resource/Story/asset_test.script
	// 掉在地上时显示的网格：火箭筒自己的模型(真实尺寸)。
	assetPath = "/Sample/Mesh/SM_Weapon_Rpg.SM_Weapon_Rpg";
	meshScale = 1.f;
}
