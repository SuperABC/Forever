#include "room_arrival.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int ArrivalRoom::count = 0;

ArrivalRoom::ArrivalRoom() : id(count++) {
}

const char* ArrivalRoom::GetName() {
	name = "ArrivalRoom" + to_string(id);
	return name.data();
}

// 出站口：里侧出来的通道两边隔离带，外侧接机区座椅、问询台、到达屏。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void ArrivalRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.KeepPath(p.W * 0.5f, 0.f, p.W * 0.5f, p.D, 1.8f);
	const float line = p.Wide("StanchionLine");
	for (float y = p.D * 0.5f + line * 0.5f; y + line * 0.5f < p.D - 2.6f; y += line + 0.1f) {
		p.Put("StanchionLine", p.W * 0.5f - 2.6f, y, 90);
		p.Put("StanchionLine", p.W * 0.5f + 2.6f, y, 90);
	}
	const bool left = Chance(50);
	p.Put("InfoDesk", left ? p.W * 0.2f : p.W * 0.8f, p.D * 0.4f, 180);
	p.Put("BoardFlight", left ? p.W * 0.8f : p.W * 0.2f, p.D * 0.62f, 180);
	p.Grid({ left ? p.W * 0.62f : 2.f, left ? p.W - 2.f : p.W * 0.38f, 3.2f, p.D * 0.55f }, { "WaitSeatDouble" }, 0, 1.2f, 2.f, 4);
	p.Any({ Wall::Left, Wall::Right }, "VendingDrink");
	p.Any({ Wall::Left, Wall::Right }, "VendingSnack");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "LuggageCartRow");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "TrashBin_B");
	CeilingSign(p, "SignHang_Exit", p.W * 0.5f, p.D * 0.45f, 0);
	FinishRoom(p, { true, false, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
