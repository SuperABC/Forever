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
	// 还没有廉价服装的模型，先用缩小的方块占位。
	meshPath = "/Game/Asset/Common/Mesh/Cube.Cube";
	meshScale = 0.4f;
}
