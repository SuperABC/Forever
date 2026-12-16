#include "room_parking.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int ParkingRoom::count = 0;

ParkingRoom::ParkingRoom() : id(count++) {
}

const char* ParkingRoom::GetName() {
	name = "ParkingRoom" + to_string(id);
	return name.data();
}

void ParkingRoom::SetProperty() {
	// 停车场只是语义类型；车位由BuildingMod::AssignParking按layout的停车位矩形生成，见building_mod.md。
}

// 停车房：只沿墙放消火栓、灭火器、垃圾桶。家具不挡车，绝不摆进车道和车位。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void ParkingRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const float perimeter = 2.f * (p.W + p.D);
	const int sets = max(1, min(8, static_cast<int>(perimeter / 45.f)));
	const vector<Wall> walls = { Wall::Left, Wall::Right, Wall::Far, Wall::Near };
	for (int i = 0; i < sets; i++) {
		p.Any({ walls[i % 4] }, "HydrantCabinet");
		p.Any({ walls[(i + 1) % 4] }, "ExtinguisherBox");
	}
	for (int i = 0; i < max(1, sets / 3); i++) p.Any(walls, "TrashBin_B");
	// 吸顶灯盘：常亮(灯罩自发光，不放真光源)，贴天花板底面(kCeilingGap见room_furnish.h)。整间按约6米×8米分格，
	// 每格挂一盏，挂在离格子中心最近、又不在任何障碍区上方的地方：障碍区有本层通上去的坡道/楼梯(天花板上的洞)、
	// 下一层通上来的坡道/楼梯(地板上的洞)、电梯、车位，所以灯都落在车道上方，不会悬在洞口里。格子里找不到就不挂。
	const int nx = max(1, static_cast<int>(p.W / 6.f)), ny = max(1, static_cast<int>(p.D / 8.f));
	const float lampZ = p.H - kCeilingGap - p.Tall("GarageLight");
	const float halfW = p.Wide("GarageLight") * 0.5f, halfD = p.Deep("GarageLight") * 0.5f; // yaw=0：宽沿x、深沿y
	auto clear = [&](float x, float y) {
		const Rect r = Rect{ x - halfW, x + halfW, y - halfD, y + halfD }.Grown(0.3f);
		for (const Rect& area : p.Blocked()) if (r.Overlaps(area)) return false;
		return true;
	};
	for (int i = 0; i < nx; i++) {
		for (int j = 0; j < ny; j++) {
			const float cx = p.W * (i + 0.5f) / nx, cy = p.D * (j + 0.5f) / ny, hw = p.W / nx * 0.5f, hd = p.D / ny * 0.5f;
			vector<pair<float, float>> spots;
			for (float dx = -hw; dx <= hw; dx += 0.5f) {
				for (float dy = -hd; dy <= hd; dy += 0.5f) spots.push_back({ dx, dy });
			}
			sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second; });
			for (const auto& [dx, dy] : spots) {
				if (clear(cx + dx, cy + dy) && p.HangAt("GarageLight", cx + dx, cy + dy, 0, lampZ)) break;
			}
		}
	}
	p.Commit(*this);
}
