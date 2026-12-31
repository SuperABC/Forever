#include "asset_rifle.h"

using namespace std;

int RifleWeaponAsset::count = 0;

RifleWeaponAsset::RifleWeaponAsset() : id(count++) {
}

const char* RifleWeaponAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void RifleWeaponAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 3.0f;
	size = 8.0f;
	weapon = true;
	stackable = false; // 带单件弹匣/使用状态，不能和另一把合并成一堆
	weaponType = "weapon_rifle";
	milestoneNames = { "asset_test" }; // 测试脚本：捡起/获得/扣除/丢弃选项，见Resource/Story/asset_test.script
	// 掉在地上/摆在房间里时显示的网格：武器自己的模型(真实尺寸)。
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Rifle.SM_Weapon_Rifle";
	meshScale = 1.f;
}
