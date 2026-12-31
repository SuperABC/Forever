#include "room_security.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int SecurityRoom::count = 0;

SecurityRoom::SecurityRoom() : id(count++) {
}

const char* SecurityRoom::GetName() {
	name = "SecurityRoom" + to_string(id);
	return name.data();
}

// 安检：中间留通道，两边一组组安检机+安检门顺着人流摆，前面排队隔离带。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void SecurityRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.KeepPath(p.W * 0.5f, 0.f, p.W * 0.5f, p.D, 1.3f);
	const float scan = p.Wide("SecurityScanner"), gate = p.Wide("MetalGate"), unit = scan + gate + 1.1f;
	const float y = p.D * 0.5f + 0.4f;
	int lanes = 0;
	for (int i = 0; i < 4; i++) {
		for (float side : { -1.f, 1.f }) {
			const float x = p.W * 0.5f + side * (1.6f + i * unit);
			if (x - side * 0.1f < 1.f || x + side * unit < 0.6f || x + side * unit > p.W - 0.6f || lanes >= 6) continue;
			if (!p.Put("SecurityScanner", x + side * (gate + 0.5f + scan * 0.5f), y, 0)) continue;
			lanes++;
			p.Put("MetalGate", x + side * gate * 0.5f, y, 0);
			p.Put("StanchionLine", x + side * (gate + 0.25f), y - p.Deep("SecurityScanner") * 0.5f - p.Wide("StanchionLine") * 0.5f - 0.2f, 90);
		}
	}
	p.Any({ Wall::Left, Wall::Right, Wall::Far }, "SteelTable");
	p.Any({ Wall::Left, Wall::Right, Wall::Far }, "CashierCounter");
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "Suitcases");
	p.HangAny({ Wall::Left, Wall::Right }, "NoticeBoard", 1.5f);
	CeilingSign(p, "SignHang_Security", p.W * 0.5f, p.D * 0.3f, 180);
	FinishRoom(p, { true, true, false, false, false, true });
	p.HangLamps("Lamp_Office");
	p.Commit(*this);
}
