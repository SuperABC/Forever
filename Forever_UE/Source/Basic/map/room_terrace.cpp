#include "room_terrace.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int TerraceRoom::count = 0;

TerraceRoom::TerraceRoom() : id(count++) {
}

const char* TerraceRoom::GetName() {
	name = "TerraceRoom" + to_string(id);
	return name.data();
}

// 露台：遮阳伞桌椅、躺椅、茶桌藤椅、花箱和盆栽，喝茶晒太阳。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void TerraceRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	for (const Rect& hut : p.Blocked()) p.KeepPath((hut.x0 + hut.x1) * 0.5f, (hut.y0 + hut.y1) * 0.5f, p.W * 0.5f, p.D * 0.5f, 0.9f);
	const float area = p.W * p.D;
	// 花箱沿边一圈。
	for (Wall wall : { Wall::Left, Wall::Right, Wall::Far, Wall::Near }) p.Line(wall, { "FlowerBox" }, 1.2f, 1000.f, Uniform(2.2f, 3.6f), 10);
	// 一格一组：伞桌+4把椅子 / 两张躺椅+小桌 / 茶桌+藤椅，随机换着来。
	const float cell = 5.6f;
	const int nx = max(1, static_cast<int>((p.W - 2.4f) / cell)), ny = max(1, static_cast<int>((p.D - 2.4f) / cell));
	const float stepX = (p.W - 2.4f) / nx, stepY = (p.D - 2.4f) / ny;
	// 大露台放不满：按比例跳过一些格子，均匀铺开，不要全挤在一头。
	const int limit = min(nx * ny, static_cast<int>(min(56.f, 2.f + area / 45.f)));
	int cellIndex = GetRandom(nx * ny);
	for (int j = 0; j < ny; j++) {
		for (int i = 0; i < nx; i++) {
			cellIndex += limit;
			if (cellIndex < nx * ny) continue;
			cellIndex -= nx * ny;
			const float x = 1.2f + (i + 0.5f) * stepX, y = 1.2f + (j + 0.5f) * stepY;
			const int kind = GetRandom(10);
			if (kind < 5) p.Table("ParasolTable", { "PatioChair" }, x, y, 0, 1, true);
			else if (kind < 8) {
				const int yaw = Chance(50) ? 0 : 180;
				if (!p.Put("Sunlounger", x - 1.1f, y, yaw)) continue;
				p.Put("Sunlounger", x + 1.1f, y, yaw);
				p.Put("WickerTable", x, y + (yaw == 0 ? -0.9f : 0.9f), 0);
			}
			else p.Table("TeaTable", { "WickerChair" }, x, y, 0, 1, true);
		}
	}
	p.Scatter({ 0.8f, p.W - 0.8f, 0.8f, p.D - 0.8f }, { "TerracePlanter" }, static_cast<int>(min(8.f, 2.f + area / 120.f)), { 0 });
	p.Corner("TrashBin_A");
	p.Commit(*this);
}
