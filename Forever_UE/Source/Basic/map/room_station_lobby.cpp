#include "room_station_lobby.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int StationLobbyRoom::count = 0;

StationLobbyRoom::StationLobbyRoom() : id(count++) {
}

const char* StationLobbyRoom::GetName() {
	name = "StationLobbyRoom" + to_string(id);
	return name.data();
}

// 火车站大堂：四面都能进出，十字通道留空；问询台、时刻屏、少量座椅、绿植。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void StationLobbyRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float lane = min(3.2f, min(p.W, p.D) * 0.14f);
	p.KeepPath(p.W * 0.5f, 0.f, p.W * 0.5f, p.D, lane);
	p.KeepPath(0.f, p.D * 0.5f, p.W, p.D * 0.5f, lane);
	const float qx = p.W * 0.25f, qy = p.D * 0.25f;
	p.Put("InfoDesk", qx, p.D - qy, 180);
	p.Put("BoardTrain", p.W - qx, p.D - qy + 2.4f, 180);
	p.Put("BoardTrain", qx, qy - 2.4f, 0);
	p.Put("BoardTrain", p.W - qx, qy - 2.4f, 0);
	p.Grid({ p.W - qx - 4.6f, p.W - qx + 4.6f, p.D - qy - 2.6f, p.D - qy + 1.6f }, { "WaitSeatDouble" }, 0, 0.8f, 1.8f, 3);
	p.Grid({ qx - 4.6f, qx + 4.6f, qy - 1.6f, qy + 2.6f }, { "WaitSeatDouble" }, 0, 0.8f, 1.8f, 3);
	p.Put("Suitcases", p.W - qx + 3.2f, qy + 2.2f, 0);
	p.Scatter({ 1.f, p.W - 1.f, 1.f, p.D - 1.f }, { "PlantBig_A", "PlantBig_B" }, 4, { 0 });
	p.Scatter({ 1.f, p.W - 1.f, 1.f, p.D - 1.f }, { "TrashBin_B" }, 2, { 0, 180 });
	p.Scatter({ 1.f, p.W - 1.f, 1.f, p.D - 1.f }, { "ChargeStation" }, 1, { 0, 180 });
	p.HangHallLamps();
	p.Commit(*this);
}
