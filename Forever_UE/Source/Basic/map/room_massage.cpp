#include "room_massage.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int MassageRoom::count = 0;

MassageRoom::MassageRoom() : id(count++) {
}

const char* MassageRoom::GetName() {
	name = "MassageRoom" + to_string(id);
	return name.data();
}

void MassageRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "按摩店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 按摩店：两侧按摩床用屏风隔开，里面一排足浴椅，门口接待。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void MassageRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 按摩店：木饰面、胡桃木地板。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallWood"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorWalnut"));
	Planner p(info);
	p.Against(Wall::Near, "ReceptionDesk", Chance(50) ? 2.6f : p.W - 2.6f, 1.2f);
	// 足浴椅沿里面那面墙排；那面墙有窗就往前挪，别挡窗。
	const float chair = p.Wide("FootSpaChair") + 0.45f, back = p.HasWindow(Wall::Far) ? 1.1f : 0.f;
	int chairs = 0;
	for (float along = 0.6f + chair * 0.5f; along < p.W - 0.6f && chairs < 8; along += chair) if (p.Against(Wall::Far, "FootSpaChair", along, back)) chairs++;
	const float bed = p.Wide("MassageBed"), screen = p.Deep("FoldScreen");
	for (Wall wall : { Wall::Left, Wall::Right }) {
		const bool isLeft = wall == Wall::Left;
		for (float along = 3.4f + bed * 0.5f; along < p.D - 3.8f; along += bed + screen + 0.5f) {
			if (!p.Against(wall, "MassageBed", along, 0.25f)) continue;
			const float x = p.Wide("FoldScreen") * 0.5f + 0.2f;
			p.Put("FoldScreen", isLeft ? x : p.W - x, along + bed * 0.5f + screen * 0.5f + 0.15f, 0);
		}
	}
	// 宽敞的店中间再来几张按摩床，每张旁边一扇屏风。
	if (p.W > 16.f) {
		const float deep = p.Deep("MassageBed"), pitch = deep + p.Deep("FoldScreen") + 1.6f;
		const float y = p.D - back - p.Deep("FootSpaChair") - 1.4f - bed * 0.5f;
		for (float x = 5.5f; x < p.W - 5.f; x += pitch) if (p.Put("MassageBed", x, y, 90)) p.Put("FoldScreen", x + pitch * 0.5f, y, 90);
	}
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "OfficeSofa");
	p.Any({ Wall::Left, Wall::Right }, "Locker");
	FinishRoom(p, { true, true, true, true, true, false });
	p.Commit(*this);
}
