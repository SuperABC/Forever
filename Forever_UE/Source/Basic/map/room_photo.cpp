#include "room_photo.h"

using namespace std;

int PhotoRoom::count = 0;

PhotoRoom::PhotoRoom() : id(count++) {
}

const char* PhotoRoom::GetName() {
	name = "PhotoRoom" + to_string(id);
	return name.data();
}

void PhotoRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "照相馆大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
