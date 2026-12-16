#include "room_clothing_cheap.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int CheapClothingRoom::count = 0;

CheapClothingRoom::CheapClothingRoom() : id(count++) {
}

const char* CheapClothingRoom::GetName() {
	name = "CheapClothingRoom" + to_string(id);
	return name.data();
}

void CheapClothingRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2;
	rent = 2000;
	isStorage = true;
	storageType = "storage_clothing_cheap"; // 廉价服装的库存，全靠进口补货

	// 门同room_shop：有名字、挂door_shop_entrance脚本，可以交互("敲门")。
	doorSpecs["room"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["room"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
	doorSpecs["room"].name = "廉价服装店大门";
	doorSpecs["room"].milestoneNames = { "door_shop_entrance" };
}

// 平价服装：成排挂衣架、圆架、叠衣台，里面试衣间，门口模特。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void CheapClothingRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 平价服装：白漆、橡木地板。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("WallWhite"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorOak"));
	Planner p(info);
	const bool left = Chance(50);
	p.Against(Wall::Near, "CashierCounter", left ? 1.7f : p.W - 1.7f, 1.2f);
	p.Line(Wall::Far, { "FittingRoom" }, left ? 0.4f : p.W * 0.45f, left ? p.W * 0.55f : p.W, 0.05f, 4);
	p.Any({ Wall::Far, Wall::Left, Wall::Right }, "FloorMirror");
	p.Line(Wall::Left, { "RackStraight_A", "RackStraight_B" }, 3.2f, p.D - 2.6f, 0.15f);
	p.Line(Wall::Right, { "RackStraight_B", "RackStraight_A" }, 3.2f, p.D - 2.6f, 0.15f);
	p.Grid({ 2.6f, p.W - 2.6f, 5.6f, p.D - 3.4f }, { "RackStraight_A", "RackStraight_B", "FoldTable" }, 0, 1.0f, 1.5f);
	p.Scatter({ 2.f, p.W - 2.f, 2.6f, 5.6f }, { "RackRound", "FoldTable" }, 3, { 0 });
	for (int i = 0; i < 2; i++) p.Any({ Wall::Near, Wall::Left, Wall::Right }, i ? "Mannequin_B" : "Mannequin_A");
	FinishRoom(p, { true, true, false, false, false, false });
	p.Commit(*this);
}
