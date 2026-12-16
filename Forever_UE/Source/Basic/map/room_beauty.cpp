#include "room_beauty.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int BeautyRoom::count = 0;

BeautyRoom::BeautyRoom() : id(count++) {
}

const char* BeautyRoom::GetName() {
	name = "BeautyRoom" + to_string(id);
	return name.data();
}

void BeautyRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "美容院大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 美容院：里面几张美容床用屏风隔开，一侧梳妆镜台，门口接待。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void BeautyRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 美容院：粉灰漆、浅木地板。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallRose"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorOak"));
	Planner p(info);
	const bool left = Chance(50);
	const Wall mirror = left ? Wall::Left : Wall::Right, lounge = left ? Wall::Right : Wall::Left;
	p.Against(Wall::Near, "ReceptionDesk", left ? p.W - 2.6f : 2.6f, 1.2f);
	const float bedLong = p.Wide("BeautyBed"), bedWide = p.Deep("BeautyBed"), pitch = bedWide + 2.4f;
	const float back = p.HasWindow(Wall::Far) ? 1.3f : 0.4f; // 里面那面墙有窗就往前挪，别挡窗
	for (float y = p.D - bedLong * 0.5f - back; y > p.D * 0.45f + bedLong * 0.5f; y -= bedLong + 1.6f) {
		for (float x = 1.4f; x < p.W - 1.f; x += pitch) {
			if (!p.Put("BeautyBed", x, y, 90)) continue;
			p.Put("BeautyTrolley", x + bedWide * 0.5f + 0.5f, y + bedLong * 0.25f, 90);
			p.Put("FoldScreen", x + pitch * 0.5f + 0.35f, y, 90);
		}
	}
	for (float along = 3.6f; along < p.D * 0.5f; along += p.Wide("BarberStation") + 0.4f) p.Pair(mirror, "BarberStation", "Stool_A", along, 0.1f);
	p.Any({ lounge, Wall::Near }, "Sofa2_A");
	p.Line(lounge, { "WallShelf_B", "DisplayCase" }, 3.2f, p.D * 0.6f, 0.2f, 3);
	FinishRoom(p, { true, true, true, true, false, false });
	p.Commit(*this);
}
