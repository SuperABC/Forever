#include "asset_ammo_sniper.h"

using namespace std;

int SniperAmmoAsset::count = 0;

SniperAmmoAsset::SniperAmmoAsset() : id(count++) {
}

const char* SniperAmmoAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void SniperAmmoAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.015f;
	size = 0.015f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.5倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoSniper.SM_Item_AmmoSniper";
	meshScale = 1.5f;
}
