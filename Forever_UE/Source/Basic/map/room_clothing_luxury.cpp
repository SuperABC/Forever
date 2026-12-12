#include "room_clothing_luxury.h"

using namespace std;

int LuxuryClothingRoom::count = 0;

LuxuryClothingRoom::LuxuryClothingRoom() : id(count++) {
}

const char* LuxuryClothingRoom::GetName() {
	name = "LuxuryClothingRoom" + to_string(id);
	return name.data();
}

void LuxuryClothingRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	isStorage = true;
	storageType = "storage_clothing_luxury"; // 高档服装的库存，全靠进口补货

	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "高档服装店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
