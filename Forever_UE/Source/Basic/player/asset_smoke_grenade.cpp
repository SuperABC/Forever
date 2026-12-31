#include "asset_smoke_grenade.h"

using namespace std;

int SmokeGrenadeAsset::count = 0;

SmokeGrenadeAsset::SmokeGrenadeAsset() : id(count++) {
}

const char* SmokeGrenadeAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void SmokeGrenadeAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 0.4f;
	size = 0.3f;
	throwable = true;
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_SmokeGrenade.SM_Weapon_SmokeGrenade";
	meshScale = 1.f;
	// 脚本：扔出后(throw_asset)2秒开始冒烟，20秒后销毁自己，见Resource/Story/asset_smoke_grenade.script。
	milestoneNames = { "asset_smoke_grenade" };
}
