#include "asset_camera.h"

using namespace std;

int CameraWeaponAsset::count = 0;

CameraWeaponAsset::CameraWeaponAsset() : id(count++) {
}

const char* CameraWeaponAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void CameraWeaponAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 0.8f;
	size = 3.0f;
	weapon = true;
	stackable = false; // 带单件弹匣/使用状态，不能和另一把合并成一堆
	weaponType = "weapon_camera";
	// 掉在地上/摆在房间里时显示的网格：武器自己的模型(真实尺寸)。
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Camera.SM_Weapon_Camera";
	meshScale = 1.f;
}
