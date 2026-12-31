#include "map/terrain_factory.h"
#include "map/roadnet_factory.h"
#include "common/mod.h"
#include "player/app_factory.h"
#include "terrain_small.h"
#include "roadnet_small.h"
#include "app_tutorial.h"
#include "populace/scheduler_factory.h"
#include "scheduler_tutorial_guide.h"
#include "scheduler_tutorial_sparring.h"

#pragma comment(lib, "Dependence.lib")

// 把宿主的随机host和debugf输出函数绑进本DLL自己那份Dependence，见Dependence/common/mod.md
FOREVER_MOD_BIND_HOST

// 新手教学专用的mod。terrain_small/roadnet_small由Tools/MapEmbed从Forever_UE/Resource/Mod/Basic/small.terrain/.roadnet生成，勿手改；
// app_tutorial是手机上的"新手教程"App；scheduler_tutorial_guide是向导林夏专用的Scheduler、
// scheduler_tutorial_sparring是练枪陪练专用的Scheduler(都是权重0，只给spawn_npc指定)。
extern "C" __declspec(dllexport) void* GetModDependencies() {
	static std::vector<std::pair<std::string, std::vector<std::string>>> dependencies = {
		{ SmallTerrain::GetId(), {} },
		{ SmallRoadnet::GetId(), {} },
		{ TutorialApp::GetId(), {} },
		{ TutorialGuideScheduler::GetId(), {} },
		{ TutorialSparringScheduler::GetId(), {} },
	};
	return (void*)&dependencies;
}

extern "C" __declspec(dllexport) void* GetModTerrains() {
	static std::vector<std::string> mods = { SmallTerrain::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModTerrains(TerrainFactory* factory) {
	factory->RegisterTerrain(SmallTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new SmallTerrain(args); },
		[](TerrainMod* m) { delete m; });
}

extern "C" __declspec(dllexport) void FinishModTerrains(TerrainFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModRoadnets() {
	static std::vector<std::string> mods = { SmallRoadnet::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModRoadnets(RoadnetFactory* factory) {
	factory->RegisterRoadnet(SmallRoadnet::GetId(),
		[](const std::string& args) -> RoadnetMod* { return new SmallRoadnet(args); },
		[](RoadnetMod* m) { delete m; });
}

extern "C" __declspec(dllexport) void FinishModRoadnets(RoadnetFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModApps() {
	static std::vector<std::string> mods = { TutorialApp::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModApps(AppFactory* factory) {
	factory->RegisterApp(TutorialApp::GetId(),
		[](const std::string&) -> AppMod* { return new TutorialApp(); },
		[](AppMod* m) { delete m; });
}

extern "C" __declspec(dllexport) void FinishModApps(AppFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModSchedulers() {
	static std::vector<std::string> mods = { TutorialGuideScheduler::GetId(), TutorialSparringScheduler::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModSchedulers(SchedulerFactory* factory) {
	factory->RegisterScheduler(TutorialGuideScheduler::GetId(),
		[](const std::string&) -> SchedulerMod* { return new TutorialGuideScheduler(); },
		[](SchedulerMod* m) { delete m; },
		&TutorialGuideScheduler::GetPower);
	factory->RegisterScheduler(TutorialSparringScheduler::GetId(),
		[](const std::string&) -> SchedulerMod* { return new TutorialSparringScheduler(); },
		[](SchedulerMod* m) { delete m; },
		&TutorialSparringScheduler::GetPower);
}

extern "C" __declspec(dllexport) void FinishModSchedulers(SchedulerFactory* factory) {
}
