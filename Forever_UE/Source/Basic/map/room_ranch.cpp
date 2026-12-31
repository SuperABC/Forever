#include "room_ranch.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int RanchRoom::count = 0;

RanchRoom::RanchRoom() : id(count++) {
}

const char* RanchRoom::GetName() {
	name = "RanchRoom" + to_string(id);
	return name.data();
}

void RanchRoom::SetProperty() {
	isManufacture = true;
	manufactureTypes = { "manufacture_ranch" };
	isWorkspace = true;
	workspaceCapacity = 10;
	rent = 1000; // 每日房租10元(2026-12-11从20元改)
}

// 牧场小屋(用户要求从简)：桌椅、垃圾桶、空调，角落奶罐和衣帽架。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void RanchRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.TableAny("FarmTable", { "FarmChair" }, 2);
	p.HangAny({ Wall::Near, Wall::Left, Wall::Right, Wall::Far }, "AcWall", min(2.75f, p.H - 0.75f));
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "TrashBin_A");
	p.Any({ Wall::Near, Wall::Left, Wall::Right, Wall::Far }, "CoatBoots");
	p.Corner("MilkCans");
	p.HangLamps("Lamp_Home");
	p.Commit(*this);
}
