#include "asset_wheat.h"

using namespace std;

int WheatAsset::count = 0;

WheatAsset::WheatAsset() : id(count++) {
}

const char* WheatAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void WheatAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.1f;
	size = 0.1f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_Wheat.SM_Item_Wheat";
	meshScale = 1.f;
}
