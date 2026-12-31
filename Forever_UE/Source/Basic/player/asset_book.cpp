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
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.5倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_Book.SM_Item_Book";
	meshScale = 1.5f;
}
