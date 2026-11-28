#pragma once

#include "common/mod_test.h"
#include "common/mod_state.h"
#include "map/feature_spec.h"
#include "map/general_geometry.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>


// 设计见room_mod.md。
class RoomMod {
public:
	RoomMod() = default;
	virtual ~RoomMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前只有党派用到(Party::GetDisplayName)，其余concept还没用上，见TODO.md。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod_test.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填下面的字段(不在构造函数里);Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// 房间位置/朝向/门窗都定下来之后Core调一次(读档不调，家具随Room存档)，在这个房间mod自己的随机流里
	// (GetRandom可复现)。mod在这里用AddFurniture摆家具，info是房间局部矩形和门窗洞(米)，见feature_spec.h。
	// 默认什么都不摆。
	virtual void Layout(const RoomLayoutInfo& info) { (void)info; }
	// 摆一件家具(非虚helper，同BuildingMod::AddDecoration)：meshPath为空忽略。Core只读furniture，不改它(跨DLL分配器)。
	void AddFurniture(const FurnitureSpec& spec) { if (!spec.meshPath.empty()) furniture.push_back(spec); }
	std::vector<FurnitureSpec> furniture;
	// 在Layout里往自己的房间里放物品(非虚helper，同AddFurniture；Core只读这两个vector)，见feature_spec.h和room_mod.md：
	// PlaceAsset=由AssetMod生成的普通物品(带物理、能捡走)；PlaceFixture=没有AssetMod的固定物品(只有网格+选项+脚本)。
	void PlaceAsset(const RoomAssetSpec& spec) { if (!spec.assetType.empty() && spec.count > 0) placedAssets.push_back(spec); }
	void PlaceFixture(const RoomFixtureSpec& spec) { if (!spec.type.empty() && !spec.meshPath.empty()) placedFixtures.push_back(spec); }
	std::vector<RoomAssetSpec> placedAssets;
	std::vector<RoomFixtureSpec> placedFixtures;

	// 能力声明,各域按这些字段消费,见room_mod.md。
	bool isResidence = false;
	int residenceCapacity = 0;      // 床位数

	bool isWorkspace = false;
	int workspaceCapacity = 0;        // 工位数

	bool isStorage = false;
	std::string storageType;          // 对应StorageMod的id，Industry初始化时据此为房间生成Storage

	int64_t rent = 0;                 // 每日房租(分)，所有房间都要交，谁交见Society

	bool isManufacture = false;
	std::vector<std::string> manufactureTypes;             // 产线描述(类型列表)

	// 房间的Script,milestoneNames非空才创建,见Core/map/map.md"实体脚本"一节。在SetProperty()里设置。
	std::string scriptModName; // 空=脚本没有ScriptMod(逻辑全在里程碑文件里)
	std::vector<std::string> milestoneNames;

	// 房间门,tag->DoorSpec,在SetProperty()里填写,同一RoomMod类型的房间共用,见feature_spec.h/door.h。
	std::unordered_map<std::string, DoorSpec> doorSpecs;

	// ---- 存档(见common/mod_state.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
