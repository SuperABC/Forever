#include "asset_ammo_rifle.h"

using namespace std;

int RifleAmmoAsset::count = 0;

RifleAmmoAsset::RifleAmmoAsset() : id(count++) {
}

const char* RifleAmmoAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void RifleAmmoAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.01f;
	size = 0.01f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大2.0倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoRifle.SM_Item_AmmoRifle";
	meshScale = 2.f;
}
