#include "room_warehouse.h"

#include "room_furnish.h"

#include <algorithm>
#include <cmath>

using namespace std;

int WarehouseRoom::count = 0;

WarehouseRoom::WarehouseRoom() : id(count++) {
}

const char* WarehouseRoom::GetName() {
	name = "WarehouseRoom" + to_string(id);
	return name.data();
}

void WarehouseRoom::SetProperty() {
	isStorage = true;
	storageType = "storage_shop";
	// 仓库也有管理员：容纳量1，Organization按容纳量满编定员。
	isWorkspace = true;
	workspaceCapacity = 1;
	rent = 1000; // 每日房租10元(仓库，2026-12-11从20元改)
}

void WarehouseRoom::Layout(const RoomLayoutInfo& info) {
	// 测试用：房间中央摆10个各自独立的汉堡(2排x5个，间距0.5米，贴地放)。不用随机数，所以不消耗这个mod的随机流。
	// asset_burger没启用时Core跳过并打一条警告，房间照常生成。
	const int columns = 5, rows = 2;
	const float spacing = 0.5f, margin = 0.3f;
	auto clampInside = [margin](float value, float extent) {
		if (extent <= margin * 2.f) return extent * 0.5f;
		return value < margin ? margin : (value > extent - margin ? extent - margin : value);
	};
	for (int i = 0; i < columns * rows; i++) {
		RoomAssetSpec burger;
		burger.assetType = "asset_burger";
		burger.count = 1;
		burger.u = clampInside(info.width * 0.5f + (static_cast<float>(i % columns) - (columns - 1) * 0.5f) * spacing, info.width);
		burger.v = clampInside(info.depth * 0.5f + (static_cast<float>(i / columns) - (rows - 1) * 0.5f) * spacing, info.depth);
		PlaceAsset(burger);
	}

	// ---- 家具 ----
	// 后仓：靠墙重型货架和托盘，打包台、液压车、笼车。中间留给仓管员和原来的测试汉堡。
	using namespace furnish;
	Planner p(info);
	p.Keep({ p.W * 0.5f - 2.6f, p.W * 0.5f + 2.6f, p.D * 0.5f - 1.6f, p.D * 0.5f + 1.6f });
	p.Line(Wall::Far, { "PalletRack_A", "PalletRack_B" }, 0.4f, p.W - 0.4f, 0.04f);
	p.Line(Wall::Left, { "PalletRack_B", "PalletRack_A" }, 2.6f, p.D - 2.2f, 0.04f);
	p.Line(Wall::Right, { "PalletRack_A", "PalletRack_B" }, 2.6f, p.D - 2.2f, 0.04f);
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "PackingTable");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "CageTrolley");
	p.Any({ Wall::Near, Wall::Left, Wall::Right }, "CageTrolley");
	p.Scatter({ 1.f, p.W - 1.f, 2.5f, p.D - 1.f }, { "PalletBoxes_A", "PalletBoxes_B", "PalletBoxes_C" }, p.W * p.D > 200.f ? 4 : 2, { 0, 90 });
	p.Scatter({ 1.f, p.W - 1.f, 2.5f, p.D - 1.f }, { "HandPallet", "StepLadder" }, 2, { 0, 90, 180 });
	FinishRoom(p, { false, true, false, false, true, true });
	p.HangHallLamps();
	p.Commit(*this);
}
