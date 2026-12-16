#include "room_balcony.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int BalconyRoom::count = 0;

BalconyRoom::BalconyRoom() : id(count++) {
}

const char* BalconyRoom::GetName() {
	name = "BalconyRoom" + to_string(id);
	return name.data();
}

void BalconyRoom::SetProperty() {
	// 先留成空房间：不设任何功能属性、不配门、不摆家具。
}

// 阳台：晾衣架、藤椅小桌、花架、洗衣机、空调外机。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BalconyRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.Any({ Wall::Left, Wall::Right }, "AcOutdoor");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "WashingMachine");
	const bool left = Chance(50);
	const float x = left ? p.W * 0.24f : p.W * 0.76f, y = p.D - 1.1f;
	if (p.Put("WickerTable", x, y, 0)) {
		p.Put("WickerChair", x - 1.2f, y, -90);
		p.Put("WickerChair", x + 1.2f, y, 90);
	}
	p.Put("ClothesRack", left ? p.W * 0.78f : p.W * 0.22f, p.D - 1.f, 0);
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "PlantStand");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "FlowerBox");
	p.Corner("Plant_B");
	p.Commit(*this);
}
