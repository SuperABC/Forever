#include "asset_shotgun.h"

using namespace std;

int ShotgunWeaponAsset::count = 0;

ShotgunWeaponAsset::ShotgunWeaponAsset() : id(count++) {
}

const char* ShotgunWeaponAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void ShotgunWeaponAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 3.5f;
	size = 9.0f;
	weapon = true;
	stackable = false; // 带单件弹匣/使用状态，不能和另一把合并成一堆
	weaponType = "weapon_shotgun";
	milestoneNames = { "asset_test" }; // 测试脚本：捡起/获得/扣除/丢弃选项，见Resource/Story/asset_test.script
	// 掉在地上/摆在房间里时显示的网格：武器自己的模型(真实尺寸)。
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Shotgun.SM_Weapon_Shotgun";
	meshScale = 1.f;
}
