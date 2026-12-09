#include "room_market.h"

using namespace std;

int MarketRoom::count = 0;

MarketRoom::MarketRoom() : id(count++) {
}

const char* MarketRoom::GetName() {
	name = "MarketRoom" + to_string(id);
	return name.data();
}

void MarketRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;

	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	// 商店房间的门有名字、挂脚本，可以交互("敲门")。商店用的一楼模板(preset_lobby_linear_fg+/
	// preset_circle_double_fg+-)里门标签全是"room"、没有"entrance"，ShopBuilding的
	// doorSpecs["entrance"]对不上任何门，所以挂在这里，见Resource/Story/door_shop_entrance.script。
	doorSpecs["room"].name = "超市大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
