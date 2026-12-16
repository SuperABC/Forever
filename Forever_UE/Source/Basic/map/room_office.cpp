#include "room_office.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int OfficeRoom::count = 0;

OfficeRoom::OfficeRoom() : id(count++) {
}

const char* OfficeRoom::GetName() {
	name = "OfficeRoom" + to_string(id);
	return name.data();
}

void OfficeRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 1000; // 每日房租10元(2026-12-11从20元改)

	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
}

// 开放办公：成排工位，靠墙文件柜、复印机、饮水机，大间加会议桌和白板。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void OfficeRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float inset = p.W > 9.f && p.D > 9.f ? 1.7f : 0.2f;
	// 大间在最里面留一块会议区。
	const bool meeting = p.D > 16.f || (p.D > 12.f && p.W * p.D > 260.f);
	// 又宽又浅的大间(一整条办公层)：会议区放在一头，其余全排工位。
	float desk0 = inset, desk1 = p.W - inset;
	if (!meeting && p.W > 14.f && p.W * p.D > 120.f) {
		const bool left = Chance(50);
		const float x = left ? 3.6f : p.W - 3.6f;
		for (float y : { p.D * 0.5f, p.D * 0.6f, p.D * 0.68f }) {
			if (!p.Table("MeetingTable", { "ConfChair" }, x, y, 90, 3) && !p.Table("MeetingTable", { "ConfChair" }, x, y, 0, 3)) continue;
			p.Against(left ? Wall::Left : Wall::Right, "Whiteboard", y);
			(left ? desk0 : desk1) = left ? 7.2f : p.W - 7.2f;
			break;
		}
	}
	if (meeting) {
		const float along = Chance(50) ? 5.f : p.W - 5.f;
		if (p.Table("MeetingTable", { "ConfChair" }, along, p.D - 4.2f, 0, 4, false)) p.Against(Wall::Far, "Whiteboard", along);
	}
	p.Any({ Wall::Left, Wall::Right, Wall::Near }, "Copier");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "WaterDispenser");
	p.Line(Wall::Near, { "FileCabinet_A", "FileCabinet_B" }, 0.2f, p.W, 0.06f, p.W > 12.f ? 4 : 2);
	if (inset > 1.f) {
		p.Line(Wall::Left, { "FileCabinet_A", "FileCabinet_A", "FileCabinet_B" }, 3.f, p.D * 0.5f, 0.06f, 3);
		p.Line(Wall::Right, { "FileCabinet_A", "FileCabinet_B", "FileCabinet_B" }, 3.f, p.D * 0.5f, 0.06f, 3);
	}
	Desks(p, { desk0, desk1, p.D > 7.5f ? 2.8f : 1.6f, p.D - (meeting ? 7.2f : 0.5f) });
	FinishRoom(p, { true, true, true, true, true, false });
	p.Commit(*this);
}
