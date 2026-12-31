#include "room_checkin.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int CheckinRoom::count = 0;

CheckinRoom::CheckinRoom() : id(count++) {
}

const char* CheckinRoom::GetName() {
	name = "CheckinRoom" + to_string(id);
	return name.data();
}

// 自助值机厅：值机柜台靠里，中间几组背靠背自助机，行李推车和航班屏。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void CheckinRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float w = p.Wide("CheckinCounter");
	const int count = min(6, static_cast<int>((p.W - 4.f) / (w + 0.15f)));
	for (int i = 0; i < count; i++) {
		const float x = p.W * 0.5f + (i - (count - 1) * 0.5f) * (w + 0.15f);
		if (p.Against(Wall::Far, "CheckinCounter", x, 1.7f)) p.Put("OfficeChair_A", x, p.D - 1.2f, 180, true);
	}
	const float kiosk = p.Wide("CheckinKiosk"), back = p.Deep("CheckinKiosk");
	for (float x = 3.4f; x < p.W - 3.f; x += 4 * (kiosk + 0.35f) + 2.4f) {
		for (int i = 0; i < 4; i++) {
			const float kx = x + i * (kiosk + 0.35f);
			p.Put("CheckinKiosk", kx, p.D * 0.42f - back * 0.5f - 0.02f, 180);
			p.Put("CheckinKiosk", kx, p.D * 0.42f + back * 0.5f + 0.02f, 0);
		}
	}
	for (float x : { p.W * 0.2f, p.W * 0.8f }) p.Put("StanchionLine", x, p.D * 0.64f, 90);
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "LuggageCartRow");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "LuggageCartRow");
	p.Scatter({ 2.f, p.W - 2.f, 3.f, p.D - 5.f }, { "Suitcases", "LuggageCart" }, 3, { 0, 90, 180 });
	p.HangAny({ Wall::Near, Wall::Left, Wall::Right }, "WallBoardFlight", 2.0f);
	CeilingSign(p, "SignHang_Checkin", p.W * 0.5f, p.D * 0.3f, 180);
	FinishRoom(p, { true, true, true, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
