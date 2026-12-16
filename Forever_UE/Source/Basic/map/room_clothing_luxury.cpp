#include "room_clothing_luxury.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int LuxuryClothingRoom::count = 0;

LuxuryClothingRoom::LuxuryClothingRoom() : id(count++) {
}

const char* LuxuryClothingRoom::GetName() {
	name = "LuxuryClothingRoom" + to_string(id);
	return name.data();
}

void LuxuryClothingRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	isStorage = true;
	storageType = "storage_clothing_luxury"; // 高档服装的库存，全靠进口补货

	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "高档服装店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 高档服装：墙面壁龛包架，大理石中岛，少量挂架和模特，中间沙发地毯。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void LuxuryClothingRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 高档服装：米色大理石墙、白大理石地、平顶。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("MarbleBeige"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("MarbleWhite"));
	SetSurfaceMaterial(ROOM_SURFACE_CEILING, building_style::Material("CeilingWhite"));
	Planner p(info, kScale);
	const bool left = Chance(50);
	p.Line(Wall::Left, { "BagShelf" }, 3.4f, p.D - 2.4f, 0.9f, 4);
	p.Line(Wall::Right, { "BagShelf" }, 3.4f, p.D - 2.4f, 0.9f, 4);
	p.Line(Wall::Far, { "FittingRoom", "FloorMirror" }, left ? 0.5f : p.W * 0.55f, left ? p.W * 0.45f : p.W, 0.4f, 3);
	p.Against(Wall::Far, "ReceptionDesk", left ? p.W * 0.72f : p.W * 0.28f, 1.3f);
	for (float x : { p.W * 0.27f, p.W * 0.73f }) {
		p.Put("LuxIsland", x, p.D * 0.38f, 90);
		p.Put("RackStraight_B", x, p.D * 0.62f, 90);
		p.Put("Mannequin_A", x - 1.8f, p.D * 0.62f, 0);
		p.Put("Mannequin_B", x + 1.8f, p.D * 0.62f, 0);
	}
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "Sofa2_A");
	p.Scatter({ 2.5f, p.W - 2.5f, 3.f, p.D - 3.f }, { "ShopBench" }, 2, { 0, 90 });
	FinishRoom(p, { true, false, true, true, false, false });
	p.Commit(*this);
}
