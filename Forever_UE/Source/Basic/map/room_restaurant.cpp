#include "room_restaurant.h"

#include "building_style.h"
#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int RestaurantRoom::count = 0;

RestaurantRoom::RestaurantRoom() : id(count++) {
}

const char* RestaurantRoom::GetName() {
	name = "RestaurantRoom" + to_string(id);
	return name.data();
}

void RestaurantRoom::SetProperty() {
	isWorkspace = true;
	workspaceCapacity = 2; // 每间餐厅满编2个服务员(2026-12-07用户改，原来5)
	rent = 2000;
	isStorage = true;
	storageType = "storage_restaurant"; // 一点food库存，向汉堡厂拉货
	// 门：twin布局一楼联排的门洞标签是"home"，和住宅一样用读卡器门(doorSpecs里没有对应标签的门洞不生成门)。
	doorSpecs["home"].mesh = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/SKM_door_with_cardreader.SKM_door_with_cardreader";
	doorSpecs["home"].animClass = "/Game/3rdParty/Door_with_cardreader/StaticMeshes/ABP_Door.ABP_Door_C";
}

// 餐厅：里面一排后厨，吧台隔开，前厅桌椅和靠墙卡座。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void RestaurantRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	// 餐厅：刷白砖墙、米色地砖。
	SetSurfaceMaterial(ROOM_SURFACE_WALL, building_style::Material("BrickWhite"));
	SetSurfaceMaterial(ROOM_SURFACE_FLOOR, building_style::Material("FloorTileBeige"));
	Planner p(info);
	const float kitchen = p.D > 11.f ? 3.9f : 3.1f; // 后厨进深
	vector<string> line = { "FridgeDouble", "DishSink", "PrepTable", "StoveRange", "StoveRange", "PrepTable", "FridgeDouble" };
	float pos = 0.4f;
	for (const string& name : line) {
		const float w = p.Wide(name);
		if (pos + w > p.W - 0.3f) continue;
		if (p.Against(Wall::Far, name, pos + w * 0.5f) && name == "StoveRange") p.Hang(Wall::Far, "HoodWall", pos + w * 0.5f, 2.1f);
		pos += w + 0.06f;
	}
	const float barY = p.D - kitchen;
	for (float x = p.Wide("BarCounter") * 0.5f + 0.4f; x < p.W - 2.f; x += p.Wide("BarCounter") + 0.02f) {
		if (fabsf(x - p.W * 0.5f) > p.W * 0.42f) continue;
		if (!p.Put("BarCounter", x, barY, 180)) continue;
		for (float dx : { -1.1f, 0.f, 1.1f }) p.Put("BarStool", x + dx, barY - p.Deep("BarCounter") * 0.5f - 0.45f, 0);
	}
	if (p.H < 6.f) p.HangAt("MenuBoard", p.W * 0.5f, barY, 180, p.H - furnish::kCeilingGap - 0.06f - p.Tall("MenuBoard")); // 离天花板6厘米吊着
	const float dine0 = 2.7f, dine1 = barY - 1.6f;
	// 两侧卡座：座-桌-座一组，顺着墙排。
	const float seat = p.Deep("BoothSofa"), table = p.Wide("TableSquare"), booth = p.Wide("BoothSofa");
	for (float y = dine0; y + seat * 2.f + table + 0.1f <= dine1; y += seat * 2.f + table + 0.12f) {
		for (float x : { booth * 0.5f + 0.15f, p.W - booth * 0.5f - 0.15f }) {
			if (!p.Free({ x - booth * 0.5f, x + booth * 0.5f, y, y + seat * 2.f + table + 0.08f })) continue;
			p.Put("BoothSofa", x, y + seat * 0.5f, 0);
			p.Put("TableSquare", x, y + seat + table * 0.5f + 0.03f, 0);
			p.Put("BoothSofa", x, y + seat * 1.5f + table + 0.06f, 180);
		}
	}
	const vector<string> chairs = Chance(50) ? vector<string>{ "DiningChair_A" } : vector<string>{ "DiningChair_B" };
	const float cell = p.Wide("TableRound") + 2.f * p.Deep("DiningChair_A") + 0.9f;
	for (float y = dine0 + cell * 0.5f; y + cell * 0.5f <= dine1 + 0.4f; y += cell) {
		for (float x = booth + 0.9f + cell * 0.5f; x + cell * 0.5f <= p.W - booth - 0.8f; x += cell) {
			if (Chance(60)) p.Table("TableSquare", chairs, x, y, 0, 1, true); else p.Table("TableRound", chairs, x, y, 0, 1, true);
		}
	}
	FinishRoom(p, { true, true, true, true, true, true });
	p.Commit(*this);
}
