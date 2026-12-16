#include "room_barber.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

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

// 理发店：两侧镜台配理发椅，里面洗头床，门口等候区和收银。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BarberRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 理发店：白墙砖、黑白格地砖。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallTileWhite"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorChecker"));
	Planner p(info);
	const bool left = Chance(50);
	p.Against(Wall::Near, "CashierCounter", left ? 1.6f : p.W - 1.6f, 1.1f);
	const float pitch = p.Wide("BarberStation") + 0.5f;
	for (Wall wall : { Wall::Left, Wall::Right }) {
		int placed = 0;
		for (float along = 3.8f; along < p.D - 3.6f && placed < 6; along += pitch) if (p.Pair(wall, "BarberStation", "BarberChair", along, 0.15f)) placed++;
	}
	p.Line(Wall::Far, { "WashChair" }, 0.8f, p.W - 0.8f, 0.5f, 4);
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "ShopBench");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "BeautyTrolley");
	// 大店中间再来一排双面镜台。
	if (p.W > 13.f && p.D > 13.f) {
		for (float y = 5.f; y < p.D - 4.5f; y += pitch) {
			for (float x : { p.W * 0.3f, p.W * 0.7f }) {
				const float back = p.Deep("BarberStation") * 0.5f, chair = p.Deep("BarberChair") * 0.5f;
				if (!p.Put("BarberStation", x - back - 0.02f, y, 90)) continue;
				p.Put("BarberStation", x + back + 0.02f, y, -90);
				p.Put("BarberChair", x - 2.f * back - 0.2f - chair, y, -90, true);
				p.Put("BarberChair", x + 2.f * back + 0.2f + chair, y, 90, true);
			}
		}
	}
	FinishRoom(p, { true, true, true, true, true, false });
	p.Commit(*this);
}
