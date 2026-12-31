#include "asset_ammo_shotgun.h"

using namespace std;

int ShotgunAmmoAsset::count = 0;

ShotgunAmmoAsset::ShotgunAmmoAsset() : id(count++) {
}

const char* ShotgunAmmoAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void ShotgunAmmoAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.02f;
	size = 0.02f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大2.0倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoShotgun.SM_Item_AmmoShotgun";
	meshScale = 2.f;
}
