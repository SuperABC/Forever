#include "asset_grenade.h"

using namespace std;

int GrenadeAsset::count = 0;

GrenadeAsset::GrenadeAsset(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* GrenadeAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void GrenadeAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 0.4f;
	size = 0.3f;
	throwable = true;
	assetPath = "/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Grenade.SM_Weapon_Grenade";
	meshScale = 1.f;
	// 脚本：扔出后(throw_asset)计时，到时生成爆炸特效并销毁自己，见Resource/Story/asset_grenade.script。
	milestoneNames = { "asset_grenade" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本
}
