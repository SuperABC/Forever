#include "room_storage_solid.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int SolidStorageRoom::count = 0;

SolidStorageRoom::SolidStorageRoom() : id(count++) {
}

const char* SolidStorageRoom::GetName() {
	name = "SolidStorageRoom" + to_string(id);
	return name.data();
}

void SolidStorageRoom::SetProperty() {
	isStorage = true;
	storageType = "storage_solid"; // 收所有带solid标签的货，可取可放(独立仓库)
	// 每个库房1名仓管员(仓储组织按这个容纳量定员，见organization_storage.cpp)。
	isWorkspace = true;
	workspaceCapacity = 1;
	rent = 1000; // 每日房租10元(仓库，2026-12-11从20元改)
}

// 固体仓库：两侧成列高货架，中间对着大门留叉车通道，托盘、叉车、打包台。摆法用共用布局库(room_furnish.md)，坐标是"门朝向坐标系"：主门在y=0，y往里。
void SolidStorageRoom::Layout(const RoomLayoutInfo& info) {
	using namespace furnish;
	Planner p(info);
	const string rack = p.H >= 7.5f ? "PalletRackTall" : "PalletRack_A";
	const float deep = p.Deep(rack), lane = 3.6f;
	const float clear = max(3.f, p.W * 0.5f - (0.12f + deep * 2.f + lane)); // 中央通道半宽
	p.KeepPath(p.W * 0.5f, 0.f, p.W * 0.5f, p.D, 3.f);
	p.Line(Wall::Left, { rack }, 1.2f, p.D - 0.6f, 0.02f);
	p.Line(Wall::Right, { rack }, 1.2f, p.D - 0.6f, 0.02f);
	if (clear > 3.f || p.W > 18.5f) {
		const float x = 0.12f + deep + lane + deep * 0.5f;
		for (float y = 6.f + p.Wide(rack) * 0.5f; y + p.Wide(rack) * 0.5f < p.D - 4.f; y += p.Wide(rack) + 0.02f) {
			p.Put(rack, x, y, 90);
			p.Put(rack, p.W - x, y, -90);
		}
	}
	p.Any({ Wall::Near }, "PackingTable");
	p.Put("Forklift", p.W * 0.5f + 4.2f, min(p.D - 4.f, 5.f), 180);
	p.Scatter({ 2.5f, p.W - 2.5f, 3.f, p.D - 1.f }, { "PalletBoxes_A", "PalletBoxes_B", "PalletBoxes_C" }, static_cast<int>(p.D / 7.f) + 1, { 0, 90 }, 80);
	p.Scatter({ 2.5f, p.W - 2.5f, 3.f, p.D - 1.f }, { "HandPallet", "StepLadder", "CageTrolley" }, 3, { 0, 90, 180 }, 60);
	FinishRoom(p, { false, true, false, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
