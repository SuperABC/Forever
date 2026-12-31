#include "room_airport_office.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int AirportOfficeRoom::count = 0;

AirportOfficeRoom::AirportOfficeRoom() : id(count++) {
}

const char* AirportOfficeRoom::GetName() {
	name = "AirportOfficeRoom" + to_string(id);
	return name.data();
}

// 机场员工办公室：工位、会议桌、文件柜、储物柜、休息沙发。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void AirportOfficeRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const bool left = Chance(50);
	const Wall side = left ? Wall::Left : Wall::Right, other = left ? Wall::Right : Wall::Left;
	p.Line(side, { "Locker" }, 3.f, p.D - 0.5f, 0.04f, 4);
	p.Line(other, { "FileCabinet_A", "FileCabinet_A", "FileCabinet_B" }, 3.f, p.D - 0.5f, 0.06f, 5);
	p.Table("MeetingTable", { "ConfChair" }, left ? p.W - 5.5f : 5.5f, p.D - 3.6f, 0, 4, false);
	p.Against(Wall::Far, "OfficeSofa", left ? 4.5f : p.W - 4.5f);
	p.Any({ Wall::Near }, "Copier");
	p.Any({ Wall::Near, Wall::Far }, "WaterDispenser");
	p.Any({ Wall::Near, Wall::Far }, "ServerRack");
	p.HangAny({ Wall::Near, Wall::Far }, "WallBoardFlight", 1.5f);
	p.HangAny({ Wall::Near, Wall::Far, Wall::Left, Wall::Right }, "NoticeBoard", 1.5f);
	Desks(p, { 2.2f, p.W - 2.2f, 2.8f, p.D - 6.5f });
	FinishRoom(p, { true, true, true, false, true, true });
	p.HangLamps("Lamp_Office");
	p.Commit(*this);
}
