#include "room_roof.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int RoofRoom::count = 0;

RoofRoom::RoofRoom() : id(count++) {
}

const char* RoofRoom::GetName() {
	name = "RoofRoom" + to_string(id);
	return name.data();
}

// 屋顶设备：成排空调外机、冷却塔或机组、主风管、排风机、水箱、太阳能、天线。小屋顶偏热水器和晾晒，大屋顶偏空调机组。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void RoofRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float area = p.W * p.D;
	const bool big = area > 700.f;
	// 楼梯间出来到屋顶中间要能走。
	for (const Rect& hut : p.Blocked()) p.KeepPath((hut.x0 + hut.x1) * 0.5f, (hut.y0 + hut.y1) * 0.5f, p.W * 0.5f, p.D * 0.5f, 0.9f);
	const bool alongX = p.W >= p.D;
	const float L = alongX ? p.W : p.D, N = alongX ? p.D : p.W; // 长边、短边
	auto at = [&](const string& name, float along, float across, bool flip = false) {
		return alongX ? p.Put(name, along, across, flip ? 180 : 0) : p.Put(name, across, along, flip ? 90 : -90);
		};
	// 一组机房设备：一条主风管沿长边走(直管首尾相接)，空调外机贴着它里侧成排。mirror=靠另一条长边。
	const float duct = p.Wide("DuctStraight"), outlet = p.Wide("DuctOutlet");
	const float vrf = p.Wide("VrfUnit_A") + 0.25f;
	auto bank = [&](bool mirror, int maxRun, int units) {
		const float edge = N * (N > 40.f ? 0.14f : N > 12.f ? 0.22f : 0.18f) + 0.6f;
		const float inward = mirror ? -1.f : 1.f, ductAcross = mirror ? N - edge : edge;
		const float first = mirror ? L * 0.3f : 2.f;
		int run = 0;
		float ductStart = 0.f, ductEnd = 0.f;
		for (float a = first + outlet + duct * 0.5f; a + duct * 0.5f < L - 2.f - outlet && run < maxRun; a += duct) {
			if (at("DuctStraight", a, ductAcross)) {
				if (run == 0) ductStart = a - duct * 0.5f;
				ductEnd = a + duct * 0.5f;
				run++;
				continue;
			}
			if (run > 0) break;
		}
		// 两头各接一个朝上的出风口，接口那一面对着风管。
		if (run > 0) {
			at("DuctOutlet", ductEnd + outlet * 0.5f + 0.005f, ductAcross, !alongX);
			at("DuctOutlet", ductStart - outlet * 0.5f - 0.005f, ductAcross, alongX);
		}
		int placed = 0;
		for (int row = 0; row < 3 && placed < units; row++) {
			const float across = ductAcross + inward * (2.4f + row * 3.2f);
			if (across > N - 1.8f || across < 1.8f) break;
			for (float a = first - 0.2f + vrf * 0.5f; a + vrf * 0.5f < (mirror ? L - 1.8f : L * 0.62f) && placed < units; a += vrf) if (at(Chance(70) ? "VrfUnit_A" : "VrfUnit_B", a, across, (row % 2 == 1) != mirror)) placed++;
		}
		};
	bank(false, big ? 14 : 6, big ? static_cast<int>(min(24.f, area / 55.f)) : static_cast<int>(max(2.f, area / 60.f)));
	if (N > 40.f) bank(true, 12, 18); // 特别宽的屋顶(商场)另一边再来一组，不然空一大半
	const Rect inner = { 1.4f, p.W - 1.4f, 1.4f, p.D - 1.4f };
	if (big) {
		p.Scatter(inner, { "CoolingTower" }, area > 5000.f ? 5 : area > 2000.f ? 3 : 1, { 0, 90 }, 60);
		p.Scatter(inner, { "ChillerBig" }, area > 5000.f ? 4 : area > 1500.f ? 2 : 1, { 0, 90 }, 60);
		p.Scatter(inner, { "WaterTank_B" }, 1, { 0 }, 40);
	}
	// 太阳能：靠长边另一头，板阵或热水器成排，一律朝同一个方向。
	const vector<string> sun = big && Chance(60) ? vector<string>{ "SolarPanel" } : vector<string>{ "SolarHeater" };
	const Rect field = alongX ? Rect{ L * 0.64f, L - 1.6f, 1.8f, N - 1.8f } : Rect{ 1.8f, N - 1.8f, L * 0.64f, L - 1.6f };
	p.Grid(field, sun, 180, 0.5f, 1.6f, big ? 30 : 10);
	p.Scatter(inner, { "WaterTank_A" }, big ? 2 : 1, { 0 });
	p.Scatter(inner, { "ExhaustFan", "TurbineVent" }, static_cast<int>(min(10.f, 3.f + area / 180.f)), { 0 }, 60);
	p.Scatter(inner, { "PipeRack" }, big ? 4 : 2, { 0, 90 });
	p.Scatter(inner, { "SatDish" }, big ? 2 : 1, { 0, 90, 180 });
	p.Scatter(inner, { "Antenna" }, 1, { 0 });
	if (!big) p.Scatter(inner, { "ClothesRack", "PlantStand", "WickerChair" }, 4, { 0, 90, 180 });
	p.Commit(*this);
}
