#include "asset_clothes_luxury.h"

using namespace std;

int LuxuryClothesAsset::count = 0;

LuxuryClothesAsset::LuxuryClothesAsset(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* LuxuryClothesAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void LuxuryClothesAsset::SetProperty() {
	mobility = AssetMobility::Object; // Object才能拿在手上
	weight = 0.5f;
	size = 0.5f;
	usable = 1; // 用一次就用完(count-1，到0销毁)
	// 脚本：使用(use_asset)时满足1份clothing，见Resource/Story/asset_clothes_luxury.script。
	milestoneNames = { "asset_clothes_luxury" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本
	productType = "product_clothes_luxury"; // 商店按这个Product的零售价卖
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.2倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_ClothesLuxury.SM_Item_ClothesLuxury";
	meshScale = 1.2f;
}
