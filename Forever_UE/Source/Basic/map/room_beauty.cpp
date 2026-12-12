#include "room_beauty.h"

using namespace std;

int BeautyRoom::count = 0;

BeautyRoom::BeautyRoom() : id(count++) {
}

const char* BeautyRoom::GetName() {
	name = "BeautyRoom" + to_string(id);
	return name.data();
}

void BeautyRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "美容院大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
