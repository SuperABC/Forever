#include "room_ticket_hall.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int TicketHallRoom::count = 0;

TicketHallRoom::TicketHallRoom() : id(count++) {
}

const char* TicketHallRoom::GetName() {
	name = "TicketHallRoom" + to_string(id);
	return name.data();
}

// 售票厅：里面一排售票窗口，前面排队隔离带，侧墙自助售票机，等候座椅。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void TicketHallRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float clerk = p.D > 12.f ? 2.6f : 1.8f; // 窗口里面给售票员的空间
	const float y = p.D - clerk - p.Deep("TicketCounter") * 0.5f;
	const float w = p.Wide("TicketCounter");
	const int count = min(6, static_cast<int>((p.W - 2.f) / (w + 0.1f)));
	for (int i = 0; i < count; i++) {
		const float x = p.W * 0.5f + (i - (count - 1) * 0.5f) * (w + 0.1f);
		if (!p.Put("TicketCounter", x, y, 180)) continue;
		p.Put("OfficeChair_A", x, y + p.Deep("TicketCounter") * 0.5f + p.Deep("OfficeChair_A") * 0.5f + 0.1f, 180, true);
		if (p.D > 12.f) p.Put("StanchionLine", x - w * 0.5f, y - p.Deep("TicketCounter") * 0.5f - p.Wide("StanchionLine") * 0.5f - 0.5f, 90);
	}
	p.Line(Wall::Far, { "FileCabinet_A", "FileCabinet_B" }, 0.6f, p.W - 0.6f, 0.4f, 6);
	p.Line(Wall::Left, { "TicketMachine" }, 2.8f, p.D * 0.7f, 0.35f, 6);
	p.Line(Wall::Right, { "TicketMachine" }, 2.8f, p.D * 0.5f, 0.35f, 4);
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "VendingDrink");
	p.HangAny({ Wall::Left, Wall::Right, Wall::Near }, "WallBoardTrain", 2.0f);
	CeilingSign(p, "SignHang_Ticket", p.W * 0.5f, p.D * 0.45f, 180);
	p.Grid({ 3.2f, p.W - 3.2f, 3.2f, y - 5.4f }, { "WaitSeatDouble" }, 0, 1.6f, 2.4f, 12);
	FinishRoom(p, { true, true, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
