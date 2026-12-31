#include "asset_clothes_cheap.h"

using namespace std;

int CheapClothesAsset::count = 0;

CheapClothesAsset::CheapClothesAsset(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* CheapClothesAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void CheapClothesAsset::SetProperty() {
	mobility = AssetMobility::Object; // Object才能拿在手上
	weight = 0.5f;
	size = 0.5f;
	usable = 1; // 用一次就用完(count-1，到0销毁)
	// 脚本：使用(use_asset)时满足1份clothing，见Resource/Story/asset_clothes_cheap.script。
	milestoneNames = { "asset_clothes_cheap" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本
	productType = "product_clothes_cheap"; // 商店按这个Product的零售价卖
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.2倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_ClothesCheap.SM_Item_ClothesCheap";
	meshScale = 1.2f;
}
