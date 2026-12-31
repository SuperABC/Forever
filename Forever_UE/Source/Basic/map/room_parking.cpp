#include "room_parking.h"

#include "room_furnish.h"

#include <algorithm>

using namespace std;

int ParkingRoom::count = 0;

ParkingRoom::ParkingRoom() : id(count++) {
}

const char* ParkingRoom::GetName() {
	name = "ParkingRoom" + to_string(id);
	return name.data();
}

void ParkingRoom::SetProperty() {
	// 停车场只是语义类型；车位由BuildingMod::AssignParking按layout的停车位矩形生成，见building_mod.md。
}

// 停车房：只沿墙放消火栓、灭火器、垃圾桶。家具不挡车，绝不摆进车道和车位。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void ParkingRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float perimeter = 2.f * (p.W + p.D);
	const int sets = max(1, min(8, static_cast<int>(perimeter / 45.f)));
	const vector<Wall> walls = { Wall::Left, Wall::Right, Wall::Far, Wall::Near };
	for (int i = 0; i < sets; i++) {
		p.Any({ walls[i % 4] }, "HydrantCabinet");
		p.Any({ walls[(i + 1) % 4] }, "ExtinguisherBox");
	}
	for (int i = 0; i < max(1, sets / 3); i++) p.Any(walls, "TrashBin_B");
	// 吸顶灯盘：常亮(灯罩自发光，不放真光源)，约6米×8米一盏，避开坡道/楼梯洞口、电梯和车位，所以都落在车道上方。
	p.HangGrid("GarageLight", max(1, static_cast<int>(p.W / 6.f)), max(1, static_cast<int>(p.D / 8.f)));
	p.Commit(*this);
}
