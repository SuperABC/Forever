#include "room_farm.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int FarmRoom::count = 0;

FarmRoom::FarmRoom() : id(count++) {
}

const char* FarmRoom::GetName() {
	name = "FarmRoom" + to_string(id);
	return name.data();
}

void FarmRoom::SetProperty() {
	isManufacture = true;
	manufactureTypes = { "manufacture_farm" };
	isWorkspace = true;
	workspaceCapacity = 10;
	rent = 1000; // 每日房租10元(2026-12-11从20元改)
}

// 农场小屋(用户要求从简)：桌椅、垃圾桶、空调，墙边一排农具。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void FarmRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	p.TableAny("FarmTable", { "FarmChair" }, 2);
	p.HangAny({ Wall::Near, Wall::Left, Wall::Right, Wall::Far }, "AcWall", min(2.75f, p.H - 0.75f));
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "TrashBin_A");
	p.Any({ Wall::Near, Wall::Left, Wall::Right, Wall::Far }, "ToolRack");
	p.Corner("FeedStack");
	p.HangLamps("Lamp_Home");
	p.Commit(*this);
}
