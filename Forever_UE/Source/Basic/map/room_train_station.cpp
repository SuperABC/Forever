#include "room_train_station.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int TrainStationRoom::count = 0;

TrainStationRoom::TrainStationRoom() : id(count++) {
}

const char* TrainStationRoom::GetName() {
	name = "TrainStationRoom" + to_string(id);
	return name.data();
}

// 候车厅：临轨道一侧全敞开，留出上下车通道；里面成排连排椅，两端墙放售货机、时刻屏、饮水机。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void TrainStationRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float platform = 4.2f; // 轨道边到第一排座椅
	p.Keep({ 0.f, p.W, 0.f, 3.2f });
	// 楼梯口、电梯口到房间中心都要能走。
	for (const Rect& area : p.Blocked()) {
		const float x = (area.x0 + area.x1) * 0.5f, y = (area.y0 + area.y1) * 0.5f;
		p.KeepPath(x, y, p.W * 0.5f, p.D * 0.5f, 1.1f);
		p.Keep({ area.x0 - 2.6f, area.x1 + 2.6f, area.y0, area.y1 });
	}
	for (Wall wall : { Wall::Left, Wall::Right }) {
		p.Line(wall, { "VendingDrink", "VendingSnack" }, platform, p.D - 3.f, 0.06f, 4);
		p.Any({ wall }, "WaterDispenser");
		p.Any({ wall }, "TrashBin_B");
	}
	p.HangAny({ Wall::Far }, "WallBoardTrain", 2.2f);
	p.HangAny({ Wall::Far }, "WallBoardTrain", 2.2f);
	for (float f : { 0.5f, 0.12f, 0.88f }) p.Put("BoardTrain", p.W * f, platform + 0.6f, 180);
	p.Grid({ 3.2f, p.W - 3.2f, platform + 1.6f, p.D - 1.4f }, { "WaitSeatDouble" }, 0, 1.6f, 2.0f);
	p.Line(Wall::Far, { "ChargeStation", "TrashBin_B" }, p.W * 0.3f, p.W * 0.7f, 5.f, 4);
	p.Line(Wall::Far, { "PlantBig_A", "PlantBig_B" }, 1.f, p.W - 1.f, 12.f, 6);
	FinishRoom(p, { false, false, false, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
