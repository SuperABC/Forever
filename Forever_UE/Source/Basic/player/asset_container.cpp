#include "asset_container.h"

using namespace std;

int ContainerAsset::count = 0;

ContainerAsset::ContainerAsset() : id(count++) {
}

const char* ContainerAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void ContainerAsset::SetProperty() {
	mobility = AssetMobility::Object;
	weight = 2.0f;
	size = 5.0f;
	volume = 80.0f;
	backpack = true;
	// 掉在地上/摆在房间里时显示的网格：自己建的模型(真实尺寸，放大1.5倍是为了第三人称看得清)。
	assetPath = "/Game/Asset/Basic/Item/Mesh/SM_Item_Container.SM_Item_Container";
	meshScale = 1.5f;
}
