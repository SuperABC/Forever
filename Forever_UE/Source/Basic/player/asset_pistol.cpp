#include "asset_pistol.h"

using namespace std;

int PistolWeaponAsset::count = 0;

PistolWeaponAsset::PistolWeaponAsset() : id(count++) {
}

const char* PistolWeaponAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void PistolWeaponAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 3.0f;
	size = 8.0f;
	weapon = true; // 能挂左肩/右肩；左右手拒绝武器(见AssetMod::weapon)
	stackable = false; // 带单件弹匣/使用状态，不能和另一把合并成一堆
	weaponType = "weapon_pistol";
	milestoneNames = { "asset_test" }; // 测试脚本：捡起/获得/扣除/丢弃选项，见Resource/Story/asset_test.script
	// 掉在地上/摆在房间里时显示的网格：武器自己的模型(真实尺寸)。
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Pistol.SM_Weapon_Pistol";
	meshScale = 1.f;
}
