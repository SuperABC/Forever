#include "room_port_hall.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int PortHallRoom::count = 0;

PortHallRoom::PortHallRoom() : id(count++) {
}

const char* PortHallRoom::GetName() {
	name = "PortHallRoom" + to_string(id);
	return name.data();
}

// 港口主厅：两块大屏，通往候船厅的门前一排安检，边上问询台和座椅。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void PortHallRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float big = p.Wide("BigScreen");
	p.Against(Wall::Far, "BigScreenFerry", big * 0.5f + 1.2f, 0.4f);
	p.Against(Wall::Far, "BigScreen", p.W - big * 0.5f - 1.2f, 0.4f);
	p.KeepPath(p.W * 0.5f, 0.f, p.W * 0.5f, p.D, 2.0f);
	const float scan = p.Wide("SecurityScanner"), gate = p.Wide("MetalGate");
	const float y = p.D - 2.8f - p.Deep("SecurityScanner") * 0.5f;
	for (int i = 0; i < 3; i++) {
		for (float side : { -1.f, 1.f }) {
			const float x = p.W * 0.5f + side * (2.4f + i * (scan + gate + 1.4f));
			if (!p.Put("SecurityScanner", x + side * (gate + 0.5f + scan * 0.5f), y, 0)) continue;
			p.Put("MetalGate", x + side * gate * 0.5f, y, 0);
			p.Put("StanchionLine", x + side * (gate + 0.25f), y - p.Deep("SecurityScanner") * 0.5f - p.Wide("StanchionLine") * 0.5f - 0.3f, 90);
		}
	}
	p.Put("InfoDesk", p.W * 0.2f, p.D * 0.42f, 180);
	p.Grid({ p.W * 0.72f, p.W - 4.f, 4.f, p.D * 0.6f }, { "WaitSeatDouble" }, 0, 1.4f, 2.2f, 8);
	p.Put("BoardFlight", p.W * 0.1f, p.D * 0.3f, 180);
	for (int i = 0; i < 2; i++) p.Any({ Wall::Left, Wall::Right, Wall::Near }, "VendingDrink");
	for (int i = 0; i < 3; i++) p.Any({ Wall::Left, Wall::Right, Wall::Near, Wall::Far }, "TrashBin_B");
	CeilingSign(p, "SignHang_Security", p.W * 0.5f, p.D * 0.5f, 180);
	FinishRoom(p, { true, false, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
