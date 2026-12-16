#include "room_bookstore.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int BookstoreRoom::count = 0;

BookstoreRoom::BookstoreRoom() : id(count++) {
}

const char* BookstoreRoom::GetName() {
	name = "BookstoreRoom" + to_string(id);
	return name.data();
}

void BookstoreRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	isStorage = true;
	storageType = "storage_bookstore"; // 书的库存，全靠进口补货

	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "书店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 书店：四面高书架，中间书台和背靠背书架，窗边阅读椅。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BookstoreRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 书店：米色漆、胡桃木地板。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallCream"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorWalnut"));
	Planner p(info);
	const bool left = Chance(50);
	p.Against(Wall::Near, "CashierCounter", left ? 1.7f : p.W - 1.7f, 1.2f);
	for (Wall wall : { Wall::Far, Wall::Left, Wall::Right }) p.Line(wall, { "TallBookcase" }, wall == Wall::Far ? 0.3f : 3.2f, 1000.f, 0.02f);
	// 靠里：两列背靠背书架；靠门：书台。
	const float caseDeep = p.Deep("TallBookcase"), caseWide = p.Wide("TallBookcase");
	for (float x = 3.4f; x < p.W - 3.f; x += caseDeep * 2.f + 2.3f) {
		for (float y = p.D * 0.55f; y + caseWide < p.D - 2.2f; y += caseWide + 0.02f) {
			p.Put("TallBookcase", x - caseDeep * 0.5f - 0.01f, y + caseWide * 0.5f, 90);
			p.Put("TallBookcase", x + caseDeep * 0.5f + 0.01f, y + caseWide * 0.5f, -90);
		}
	}
	p.Grid({ 2.8f, p.W - 2.8f, 4.f, p.D * 0.55f - 0.8f }, { "BookTable" }, 0, 1.8f, 1.8f);
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "Armchair_B");
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "FloorLamp");
	FinishRoom(p, { true, true, true, false, true, false });
	p.Commit(*this);
}
