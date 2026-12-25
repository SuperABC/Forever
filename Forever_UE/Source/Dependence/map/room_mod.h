#pragma once

#include "common/mod.h"
#include "map/feature.h"
#include "map/geometry.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>


// RoomMod::SetSurfaceMaterial能指定的三种面。
enum ROOM_SURFACE : int {
	ROOM_SURFACE_WALL = 0,    // 四面墙朝屋里的那一面(连同跟着它走的门洞侧壁)
	ROOM_SURFACE_FLOOR = 1,
	ROOM_SURFACE_CEILING = 2,
	ROOM_SURFACE_COUNT = 3,
};

// Core问房间灯该多亮时给的情况，见RoomMod::GetLightBrightness。
struct RoomLightInfo {
	float hour = 0.f;    // 游戏钟点0~24，带小数。每个房间会晚0~20分钟，免得全城同一刻开关灯(玩家所在的房间不晚)
	bool night = false;  // 天黑了：日落前20分钟到日出后20分钟(随纬度和季节变)，或者白天但云很厚、下大雨大雪暗得要开灯
	int citizens = 0;    // 在房间里的市民数，不算玩家操控的那个
	bool player = false; // 玩家在不在这个房间里
};

// 设计见room_mod.md。
class RoomMod {
public:
	RoomMod() = default;
	virtual ~RoomMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填下面的字段(不在构造函数里);Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// 房间位置/朝向/门窗都定下来之后Core调一次(读档不调，家具随Room存档)，在这个房间mod自己的随机流里
	// (GetRandom可复现)。mod在这里用AddFurniture摆家具，info是房间局部矩形和门窗洞(米)，见feature.h。
	// 默认什么都不摆。
	virtual void Layout(const RoomLayoutInfo& info) { (void)info; }
	// 摆一件家具(非虚helper，同BuildingMod::AddDecoration)：assetPath为空忽略。Core只读furniture，不改它(跨DLL分配器)。
	void AddFurniture(const FurnitureSpec& spec) { if (!spec.assetPath.empty()) furniture.push_back(spec); }
	std::vector<FurnitureSpec> furniture;
	// 在Layout里往自己的房间里放物品(非虚helper，同AddFurniture；Core只读这两个vector)，见feature.h和room_mod.md：
	// PlaceAsset=由AssetMod生成的普通物品(带物理、能捡走)；PlaceFixture=没有AssetMod的固定物品(只有网格+选项+脚本)。
	void PlaceAsset(const RoomAssetSpec& spec) { if (!spec.assetType.empty() && spec.count > 0) placedAssets.push_back(spec); }
	void PlaceFixture(const RoomFixtureSpec& spec) { if (!spec.type.empty() && !spec.assetPath.empty()) placedFixtures.push_back(spec); }
	std::vector<RoomAssetSpec> placedAssets;
	std::vector<RoomFixtureSpec> placedFixtures;

	// 在Layout里给自己这间房的内墙面/地面/天花板指定材质实例软路径(非虚helper，同AddFurniture)，见room_mod.md。
	// 没指定的用建筑给的默认。surface取ROOM_SURFACE。
	void SetSurfaceMaterial(int surface, const std::string& materialPath) {
		if (surface >= 0 && surface < ROOM_SURFACE_COUNT) surfaceMaterials[surface] = materialPath;
	}
	std::string surfaceMaterials[ROOM_SURFACE_COUNT];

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

	// 房间门,tag->DoorSpec,在SetProperty()里填写,同一RoomMod类型的房间共用,见feature.h/door.h。
	std::unordered_map<std::string, DoorSpec> doorSpecs;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}

	// ---- 灯 ----
	// 这个房间里的灯(Layout里用AddFurniture摆的、蓝图继承ALampElement的)和窗户该多亮，0~1。
	// Core每帧调一次RoomLights::Update：玩家所在(和刚离开)的房间每次都问，其余房间每帧轮一批(每帧500间，第一次全部算完)。
	// 默认天黑且有人就亮；想常亮、按自己的时间亮就重写。不要在里面用随机数、不要改自己的状态。
	virtual float GetLightBrightness(const RoomLightInfo& info) const { return info.night && (info.citizens > 0 || info.player) ? 1.f : 0.f; }
};
