#include "room_baggage.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int BaggageRoom::count = 0;

BaggageRoom::BaggageRoom() : id(count++) {
}

const char* BaggageRoom::GetName() {
	name = "BaggageRoom" + to_string(id);
	return name.data();
}

// 行李提取：一两座行李转盘，推车队列，航班屏，等候座椅。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BaggageRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float cw = p.Wide("BaggageCarousel"), cd = p.Deep("BaggageCarousel");
	if (p.W > 2.f * (cw + 3.f)) {
		// 转盘摆在左右两半，中间过人。
		for (float x : { p.W * 0.25f, p.W * 0.75f }) {
			p.Put("BaggageCarousel", x, p.D * 0.5f, 0);
			p.Put("Suitcases", x - cw * 0.3f, p.D * 0.5f - cd * 0.5f - 1.2f, 0);
		}
	}
	else p.Put("BaggageCarousel", Chance(50) ? cd * 0.5f + 1.6f : p.W - cd * 0.5f - 1.6f, p.D * 0.5f, 90);
	for (int i = 0; i < 3; i++) p.Any({ Wall::Left, Wall::Right, Wall::Near, Wall::Far }, "LuggageCartRow");
	p.Scatter({ 1.5f, p.W - 1.5f, 1.5f, p.D - 1.5f }, { "LuggageCart", "Suitcases" }, 4, { 0, 90, 180 }, 60);
	p.Line(Wall::Far, { "WaitSeat4" }, 2.f, p.W - 2.f, 2.f, 4);
	p.HangAny({ Wall::Left, Wall::Right, Wall::Far }, "WallBoardFlight", 2.1f);
	CeilingSign(p, "SignHang_Baggage", p.W * 0.5f, p.D * 0.5f, 0);
	FinishRoom(p, { true, true, false, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
