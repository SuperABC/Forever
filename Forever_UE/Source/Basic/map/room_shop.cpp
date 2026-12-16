#include "room_shop.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int ShopRoom::count = 0;

ShopRoom::ShopRoom() : id(count++) {
}

const char* ShopRoom::GetName() {
	name = "ShopRoom" + to_string(id);
	return name.data();
}

void ShopRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;

	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	// 商店房间的门有名字、挂脚本，可以交互("敲门")。商店用的一楼模板(preset_lobby_linear_fg+/
	// preset_circle_double_fg+-)里门标签全是"room"、没有"entrance"，ShopBuilding的
	// doorSpecs["entrance"]对不上任何门，所以挂在这里，见Resource/Story/door_shop_entrance.script。
	doorSpecs["room"].name = "商店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 通用店铺：收银台、靠墙货架、中岛货架。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void ShopRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const bool left = Chance(50);
	p.Against(Wall::Near, "CashierCounter", left ? 1.6f : p.W - 1.6f, 1.2f);
	p.Line(Wall::Far, { "WallShelf_A", "WallShelf_B" }, 0.3f, p.W, 0.03f);
	p.Line(Wall::Left, { "WallShelf_A", "WallShelf_A", "WallShelf_B" }, 3.2f, p.D - 1.2f, 0.03f);
	p.Line(Wall::Right, { "WallShelf_B", "WallShelf_A", "WallShelf_A" }, 3.2f, p.D - 1.2f, 0.03f);
	p.Grid({ 2.6f, p.W - 2.6f, 4.2f, p.D - 2.4f }, { "Gondola_A" }, 90, 1.7f, 0.0f);
	p.Any({ Wall::Near }, "BasketStack");
	FinishRoom(p, { true, true, true, false, true, false });
	p.Commit(*this);
}
