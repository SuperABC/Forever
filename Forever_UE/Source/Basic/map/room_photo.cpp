#include "room_photo.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int PhotoRoom::count = 0;

PhotoRoom::PhotoRoom() : id(count++) {
}

const char* PhotoRoom::GetName() {
	name = "PhotoRoom" + to_string(id);
	return name.data();
}

void PhotoRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "照相馆大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 照相馆：里面拍摄区(背景纸、柔光灯、相机)，旁边化妆和服装，门口接待选片。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void PhotoRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 照相馆：深灰漆、固化混凝土。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallCharcoal"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorConcrete"));
	Planner p(info);
	const bool left = Chance(50);
	const float deep = p.Deep("PhotoBackdrop");
	// 一套布景：背景布、两盏柔光灯、相机、凳子。靠最里面那面墙；那面墙有窗就往前挪，别挡窗。
	auto set = [&](float from, float step) {
		for (float off : { 0.f, 1.2f }) {
			for (float shift = 0.f; shift < p.W * 0.45f; shift += 0.4f) {
				const float stage = from + step * shift;
				if (!p.Against(Wall::Far, "PhotoBackdrop", stage, off)) continue;
				const float front = p.D - off - deep;
				p.Put("Softbox", stage - 2.2f, front - 2.2f, 0);
				p.Put("Softbox", stage + 2.2f, front - 2.2f, 0);
				p.Put("CameraTripod", stage, front - 2.8f, 0);
				p.Put("Stool_A", stage + 1.1f, front - 0.8f, 180);
				return;
			}
		}
		};
	set(left ? p.W * 0.27f : p.W * 0.73f, left ? 1.f : -1.f);
	if (p.W > 12.f) set(left ? p.W * 0.73f : p.W * 0.27f, left ? -1.f : 1.f);
	p.Against(Wall::Near, "CashierCounter", left ? p.W - 1.7f : 1.7f, 1.2f);
	const Wall side = left ? Wall::Right : Wall::Left, other = left ? Wall::Left : Wall::Right;
	p.Pair(side, "BarberStation", "Stool_A", p.D * 0.45f, 0.1f);
	p.Pair(side, "BarberStation", "Stool_A", p.D * 0.45f + 2.4f, 0.1f);
	p.Line(side, { "RackStraight_B", "FittingRoom" }, p.D * 0.45f + 4.f, p.D - 0.4f, 0.4f, 2);
	p.Pair(other, "Desk_B", "OfficeChair_A", 4.6f, 0.05f);
	p.Any({ other, Wall::Near }, "ShopBench");
	for (int i = 0; i < 5; i++) p.HangAny({ Wall::Left, Wall::Right }, Pick({ "WallArt_A", "WallArt_B", "WallArt_C", "WallArt_D" }), 1.35f);
	FinishRoom(p, { true, true, true, false, false, false });
	p.Commit(*this);
}
