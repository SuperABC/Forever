#include "room_stall.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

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

// 摊位：三面敞开，摊台和煎炉车朝街，背墙货架冰柜，边上折叠桌凳。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void StallRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.Keep({ p.W * 0.5f - 0.9f, p.W * 0.5f + 0.9f, 0.f, p.D * 0.5f });
	const float y = 1.6f;
	p.Put("StallCounter", p.W * 0.25f, y, 180);
	p.Put("GrillCart", p.W * 0.72f, y, 180);
	if (p.W > 10.f) p.Put("CoolerChest", p.W * 0.9f, y, 180);
	p.Line(Wall::Far, { "FridgeDouble", "PrepTable", "WallShelf_A", "DishSink" }, 0.4f, p.W - 0.4f, 0.1f, 4);
	for (float x : { 1.6f, p.W - 1.6f }) p.Table("FoldTableSmall", { "PlasticStool" }, x, p.D * 0.55f, 0, 1, true);
	p.HangAny({ Wall::Far }, "MenuBoard", 2.65f);
	p.Corner("TrashBin_A");
	p.Commit(*this);
}
