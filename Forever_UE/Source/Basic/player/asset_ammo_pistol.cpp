#include "asset_ammo_pistol.h"

using namespace std;

int PistolAmmoAsset::count = 0;

PistolAmmoAsset::PistolAmmoAsset() : id(count++) {
}

const char* PistolAmmoAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void PistolAmmoAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.01f;
	size = 0.01f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大2.0倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_AmmoPistol.SM_Item_AmmoPistol";
	meshScale = 2.f;
}
