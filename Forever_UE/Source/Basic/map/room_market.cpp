#include "room_market.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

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

// 超市大厅：门口收银通道和购物车，南北向成列货架，两侧立式冷柜，里面生鲜和冰柜岛。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void MarketRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float front = p.D > 12.f ? 7.6f : 4.6f; // 收银区进深
	// 收银通道：排在门和货架之间，避开进门的通道。
	if (p.D > 12.f) {
		p.Grid({ 1.2f, p.W * 0.5f - 1.4f, 2.7f, 2.7f + p.Wide("CheckoutLane") }, { "CheckoutLane" }, 90, 1.5f, 0.f, 4);
		p.Grid({ p.W * 0.5f + 1.4f, p.W - 1.2f, 2.7f, 2.7f + p.Wide("CheckoutLane") }, { "CheckoutLane" }, 90, 1.5f, 0.f, 4);
	}
	else p.Any({ Wall::Near }, "CashierCounter");
	for (int i = 0; i < (p.W > 25.f ? 4 : 1); i++) p.Any({ Wall::Near, Wall::Left, Wall::Right }, "CartRow");
	p.Any({ Wall::Near }, "BasketStack");
	p.Line(Wall::Left, { "FreezerUpright" }, front, p.D - 3.f, 0.02f);
	p.Line(Wall::Right, { "FreezerUpright" }, front, p.D - 3.f, 0.02f, p.D > 12.f ? 0 : 1);
	p.Line(Wall::Far, { "FreshStand" }, 1.2f, p.W - 1.2f, 0.05f);
	const float shelf = p.Deep("MarketShelf_A"), module = p.Wide("MarketShelf_A"), aisle = 2.3f;
	const float y0 = front, y1 = p.D - 4.6f;
	const int rows = static_cast<int>((y1 - y0 - 1.6f) / module);
	const int columns = static_cast<int>((p.W - 5.6f + aisle) / (shelf + aisle));
	const float x0 = p.W * 0.5f - ((columns - 1) * (shelf + aisle)) * 0.5f;
	const char* kinds[3] = { "MarketShelf_A", "MarketShelf_B", "MarketShelf_C" };
	for (int c = 0; c < columns; c++) {
		const float x = x0 + c * (shelf + aisle);
		// 每列中间断开一个横向过道；一列里商品连续同类。最靠边的一列换成卧式冰柜。
		const bool chest = columns >= 5 && c == columns - 1;
		const string kind = kinds[(c + GetRandom(2)) % 3];
		for (int r = 0; r < rows; r++) {
			if (rows >= 7 && r == rows / 2) continue;
			const float y = y0 + 0.8f + (r + 0.5f) * module;
			if (chest) { if (r % 2 == 0) p.Put("FreezerChest", x, y + module * 0.5f, 90); }
			else p.Put(Chance(85) ? kind : kinds[GetRandom(3)], x, y, 90);
		}
		if (!chest) p.Put("MarketShelfEnd", x, y0 + 0.8f - p.Deep("MarketShelfEnd") * 0.5f - 0.02f, 180);
	}
	FinishRoom(p, { true, true, false, false, true, true });
	p.Commit(*this);
}
