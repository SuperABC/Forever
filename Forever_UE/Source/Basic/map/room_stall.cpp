#include "room_stall.h"

using namespace std;

int StallRoom::count = 0;

StallRoom::StallRoom() : id(count++) {
}

const char* StallRoom::GetName() {
	name = "StallRoom" + to_string(id);
	return name.data();
}

void StallRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 1; // 每个摊位一个摊主(2026-12-09用户定)
	rent = 1500; // 每日房租15元(2026-12-11从20元改)
	isStorage = true;
	storageType = "storage_stall"; // 一点food库存，向汉堡厂拉货，摊主按零售价卖

	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	// 商店房间的门有名字、挂脚本，可以交互("敲门")。商店用的一楼模板(preset_lobby_linear_fg+/
	// preset_circle_double_fg+-)里门标签全是"room"、没有"entrance"，ShopBuilding的
	// doorSpecs["entrance"]对不上任何门，所以挂在这里，见Resource/Story/door_shop_entrance.script。
	doorSpecs["room"].name = "摊位";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}
