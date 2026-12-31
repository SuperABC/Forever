#include "asset_beef.h"

using namespace std;

int BeefAsset::count = 0;

BeefAsset::BeefAsset() : id(count++) {
}

const char* BeefAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void BeefAsset::SetProperty() {
	mobility = AssetMobility::Containee;
	weight = 0.1f;
	size = 0.1f;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.5倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_Beef.SM_Item_Beef";
	meshScale = 1.5f;
}
