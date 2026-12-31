#include "room_burger_factory.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int BurgerFactoryRoom::count = 0;

BurgerFactoryRoom::BurgerFactoryRoom() : id(count++) {
}

const char* BurgerFactoryRoom::GetName() {
	name = "BurgerFactoryRoom" + to_string(id);
	return name.data();
}

void BurgerFactoryRoom::SetProperty() {
	isManufacture = true;
	manufactureTypes = { "manufacture_burger" };
	isWorkspace = true;
	workspaceCapacity = 10;
	rent = 5000; // 每日房租50元(工厂，2026-12-11从20元改)
}

// 汉堡车间：几条平行产线(搅拌-成型-烤炉-包装-码垛)，墙边控制柜、洗手台，原料和成品托盘。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BurgerFactoryRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	// 一条产线沿进深方向排，依次是：设备名、占的长度。传送带把设备接起来。
	const vector<string> line = { "Mixer", "Former", "Conveyor", "OvenTunnel", "Conveyor", "Conveyor", "Packer", "Conveyor" };
	float length = 0.f;
	for (const string& name : line) length += p.Wide(name);
	// 厂房很深就前后排两段，不然空一半。
	const int segments = p.D > length * 2.f + 16.f ? 2 : 1;
	for (int segment = 0; segment < segments; segment++) {
		const float start = segments == 1 ? max(6.f, (p.D - length) * 0.45f) : (segment == 0 ? 7.f : p.D * 0.5f + 5.f);
		int built = 0;
		for (float offset = 6.5f; offset < p.W * 0.5f - 4.f && built < 8; offset += 8.f) {
			for (float x : { p.W * 0.5f - offset, p.W * 0.5f + offset }) {
				float y = start;
				bool any = false;
				for (const string& name : line) {
					const float w = p.Wide(name);
					if (y + w > p.D - 3.f) break;
					any |= p.Put(name, x, y + w * 0.5f, 90);
					y += w;
				}
				if (!any) continue;
				built++;
				p.Put("PalletBoxes_A", x, y + 1.6f, 0);
				p.Put("SteelTable", x + 2.6f, start + 5.f, 90);
				p.Put("CoolingRack", x + 2.4f, start + 12.f, 90);
				p.Put("CoolingRack", x + 2.4f, start + 13.2f, 90);
				p.Put("MeatCart", x - 2.6f, start + 2.2f, 0);
			}
		}
	}
	p.Line(Wall::Near, { "HandWash" }, 1.f, p.W, 0.2f, 3);
	p.Line(Wall::Near, { "Locker" }, p.W * 0.7f, p.W, 0.04f, 4);
	p.Line(Wall::Left, { "ControlCabinet" }, 5.f, p.D - 8.f, 6.f, 4);
	p.Line(Wall::Right, { "ControlCabinet" }, 5.f, p.D - 8.f, 6.f, 4);
	p.Line(Wall::Far, { "FridgeDouble" }, 1.f, p.W * 0.35f, 0.05f, 6);
	p.Corner("FlourSilo");
	p.Corner("FlourSilo");
	p.Line(Wall::Far, { "PalletRack_A", "PalletRack_B" }, p.W * 0.62f, p.W - 4.f, 0.04f);
	p.Scatter({ 3.f, p.W - 3.f, 3.f, p.D - 3.f }, { "PalletBoxes_A", "PalletBoxes_B", "PalletBoxes_C" }, 8, { 0, 90 }, 120);
	p.Scatter({ 3.f, p.W - 3.f, 3.f, p.D - 3.f }, { "Forklift", "HandPallet" }, 2, { 0, 90, 180 }, 60);
	for (int i = 0; i < 2; i++) p.Any({ Wall::Near, Wall::Left, Wall::Right }, "ExtinguisherBox");
	FinishRoom(p, { false, true, false, false, true, false });
	p.HangHallLamps();
	p.Commit(*this);
}
