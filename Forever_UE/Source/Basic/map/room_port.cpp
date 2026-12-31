#include "room_port.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int PortRoom::count = 0;

PortRoom::PortRoom() : id(count++) {
}

const char* PortRoom::GetName() {
	name = "PortRoom" + to_string(id);
	return name.data();
}

// 候船厅：长条形，成排连排椅，通栈桥的每个门边闸机和隔离带，两端售货机。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void PortRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	for (const Rect& door : p.Doors()) {
		if (door.y1 < 0.1f) continue; // 主厅过来的门
		const float x = (door.x0 + door.x1) * 0.5f;
		if (door.y0 < p.D - 0.1f) continue;
		p.KeepPath(x, p.D, x, p.D * 0.5f, 1.2f);
		p.Put("GateDesk", x + 4.4f, p.D - 2.2f, 180);
		p.Put("Turnstile", x - 2.f - p.Wide("Turnstile") * 0.5f, p.D - 3.6f, 0);
		p.Put("BoardTrain", x - 5.8f, p.D - 1.6f, 180);
	}
	for (Wall wall : { Wall::Left, Wall::Right }) {
		p.Line(wall, { "VendingDrink", "VendingSnack" }, 0.6f, p.D * 0.45f, 0.06f, 2);
		p.Any({ wall }, "WaterDispenser");
	}
	p.Grid({ 3.4f, p.W - 3.4f, 1.2f, p.D - 5.4f }, { "WaitSeatDouble" }, 0, 1.6f, 2.0f);
	for (int i = 0; i < 4; i++) p.Any({ Wall::Near, Wall::Far }, "TrashBin_B");
	for (int i = 0; i < 2; i++) p.Any({ Wall::Near, Wall::Far }, "ChargeStation");
	for (float f : { 0.25f, 0.75f }) CeilingSign(p, "SignHang_Ferry", p.W * f, p.D * 0.5f, 180);
	FinishRoom(p, { true, false, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
