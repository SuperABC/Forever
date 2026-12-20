#include "room_phone.h"

#include "door_style.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int PhoneRoom::count = 0;

PhoneRoom::PhoneRoom() : id(count++) {
}

const char* PhoneRoom::GetName() {
	name = "PhoneRoom" + to_string(id);
	return name.data();
}

void PhoneRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	door_style::Register(doorSpecs); // 门洞标签 -> 门，见door_style.h
	doorSpecs["room"].name = "手机店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 手机店：中间展示桌，两侧玻璃柜和配件墙，里面维修台。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void PhoneRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 手机店：白漆、灰色大砖、平顶。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallWhite"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorTileGrey"));
	SetSurfaceMaterial(ROOM_SURFACE_CEILING, building_style::Material("CeilingWhite"));
	Planner p(info);
	const bool left = Chance(50);
	p.Line(Wall::Far, { "RepairBench" }, left ? 0.5f : p.W * 0.45f, left ? p.W * 0.55f : p.W, 0.4f, 3);
	p.Against(Wall::Far, "CashierCounter", left ? p.W - 2.2f : 2.2f, 1.3f);
	p.Line(Wall::Left, { "DisplayCase" }, 3.2f, p.D - 2.6f, 0.04f, 5);
	p.Line(Wall::Right, { "WallShelf_B" }, 3.2f, p.D - 2.6f, 0.04f, 5);
	p.Grid({ 3.f, p.W - 3.f, 4.f, p.D - 3.6f }, { "PhoneTable" }, 90, 2.0f, 1.4f);
	p.HangAny({ Wall::Left }, "WallArt_C", 1.9f);
	FinishRoom(p, { true, true, true, false, true, false });
	p.HangLamps("Lamp_Shop");
	p.Commit(*this);
}
