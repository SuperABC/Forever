#include "room_airport.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int AirportRoom::count = 0;

AirportRoom::AirportRoom() : id(count++) {
}

const char* AirportRoom::GetName() {
	name = "AirportRoom" + to_string(id);
	return name.data();
}

void AirportRoom::SetProperty() {
	// 机位由AirportBuilding::Layout里的AssignParking按layout的停车位矩形生成，见building_airport.cpp。
}

// 候机厅：成排连排椅，登机口柜台，航班屏，售货机，充电桩。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void AirportRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	for (const Rect& door : p.Doors()) {
		// 登机口(非主门)旁边放柜台。
		if (door.y0 < 0.1f && door.y1 < 0.1f) continue;
		const float x = (door.x0 + door.x1) * 0.5f, y = (door.y0 + door.y1) * 0.5f;
		if (y > p.D - 0.1f) { p.Put("GateDesk", x + 4.6f, p.D - 2.6f, 180); p.Put("BoardFlight", x - 5.2f, p.D - 2.2f, 180); p.Put("StanchionLine", x - 3.3f, p.D - 3.4f, 90); }
	}
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "VendingDrink");
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "VendingSnack");
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "WaterDispenser");
	for (int i = 0; i < 2; i++) p.Any({ Wall::Left, Wall::Right, Wall::Near, Wall::Far }, "TrashBin_B");
	for (int i = 0; i < 2; i++) p.Any({ Wall::Left, Wall::Right, Wall::Near, Wall::Far }, "ChargeStation");
	p.HangAny({ Wall::Left, Wall::Right }, "WallBoardFlight", 1.9f);
	CeilingSign(p, "SignHang_Gate", p.W * 0.5f, p.D * 0.5f, 180);
	p.Grid({ 2.6f, p.W - 2.6f, 3.2f, p.D - 4.4f }, { "WaitSeatDouble" }, 0, 1.5f, 1.8f);
	FinishRoom(p, { true, false, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
