#include "asset_book.h"

using namespace std;

int BookAsset::count = 0;

BookAsset::BookAsset(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* BookAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void BookAsset::SetProperty() {
	mobility = AssetMobility::Object; // Object才能拿在手上
	weight = 0.5f;
	size = 0.3f;
	usable = 1; // 用一次就用完(count-1，到0销毁)
	// 脚本：使用(use_asset)时满足1份book，见Resource/Story/asset_book.script。
	milestoneNames = { "asset_book" };
	milestoneNames.insert(milestoneNames.end(), extraScripts.begin(), extraScripts.end()); // --script追加的脚本
	productType = "product_book"; // 商店按这个Product的零售价卖
	// 还没有书的模型，先用缩小的方块占位。
	meshPath = "/Game/Asset/Common/Mesh/Cube.Cube";
	meshScale = 0.25f;
}
