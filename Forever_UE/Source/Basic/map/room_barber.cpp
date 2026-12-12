#include "room_barber.h"

using namespace std;

int BarberRoom::count = 0;

BarberRoom::BarberRoom() : id(count++) {
}

const char* BarberRoom::GetName() {
	name = "BarberRoom" + to_string(id);
	return name.data();
}

void BarberRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "理发店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
