#include "room_meeting.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int MeetingRoom::count = 0;

MeetingRoom::MeetingRoom() : id(count++) {
}

const char* MeetingRoom::GetName() {
	name = "MeetingRoom" + to_string(id);
	return name.data();
}

void MeetingRoom::SetProperty() {
	// 占的是residence twin 1/2楼的single房间(门洞标签是"home")，门和住宅一样用读卡器门。
	doorSpecs["home"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["home"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
}

// 礼堂式会议室：讲台和投影幕在最里面，成排座椅朝讲台，侧边长桌放茶水。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void MeetingRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 会议室：木饰面、酒红地毯。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallWood"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("CarpetWine"));
	Planner p(info);
	p.Hang(Wall::Far, "ProjectorScreen", p.W * 0.5f, 1.0f);
	p.Put("Podium", p.W * 0.5f + min(4.5f, p.W * 0.25f), p.D - 2.4f, 180);
	p.Put("LongTable", p.W * 0.5f - min(3.5f, p.W * 0.22f), p.D - 2.0f, 180);
	p.Against(Wall::Far, "PlantBig_A", 1.0f);
	p.Against(Wall::Far, "PlantBig_B", p.W - 1.0f);
	const Wall side = Chance(50) ? Wall::Left : Wall::Right;
	p.Line(side, { "LongTable" }, 2.5f, p.D - 4.f, 0.05f, 2);
	p.Any({ side }, "WaterDispenser");
	const float chairDeep = p.Deep("ConfChair"), rowGap = 0.75f;
	p.Grid({ 2.2f, p.W - 2.2f, 3.2f, p.D - 5.f }, { "ConfChair" }, 0, 0.10f, rowGap + chairDeep * 0.1f);
	FinishRoom(p, { true, true, true, true, true, true });
	p.Commit(*this);
}
