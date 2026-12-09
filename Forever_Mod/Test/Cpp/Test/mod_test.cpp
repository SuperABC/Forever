#include "map/building_factory.h"
#include "story/script_factory.h"
#include "common/mod.h"
#include "script_test.h"
#include "building_mohar.h"

#pragma comment(lib, "Dependence.lib")

// 把宿主的随机host和debugf输出函数绑进本DLL自己那份Dependence，见Dependence/common/mod.md
FOREVER_MOD_BIND_HOST

extern "C" __declspec(dllexport) void* GetModDependencies() {
	static std::vector<std::pair<std::string, std::vector<std::string>>> dependencies = {
		{ TestScript::GetId(), {} },
		// Mohar的房间全是Basic的空房，挂在Basic的住宅component下(外部mod按id声明对Basic的依赖)。
		{ MoharBuilding::GetId(), { "component_residence", "room_empty" } },
	};
	return (void*)&dependencies;
}

extern "C" __declspec(dllexport) void* GetModBuildings() {
	static std::vector<std::string> mods = { MoharBuilding::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModBuildings(BuildingFactory* factory) {
	factory->RegisterBuilding(MoharBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new MoharBuilding(); },
		[](BuildingMod* building) { delete building; },
		&MoharBuilding::RandomAcreage, &MoharBuilding::GetAcreageMin,
		&MoharBuilding::GetAcreageMax, &MoharBuilding::GetPower, &MoharBuilding::Assign);
}

extern "C" __declspec(dllexport) void FinishModBuildings(BuildingFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModScripts() {
	static std::vector<std::string> mods = { TestScript::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModScripts(ScriptFactory* factory) {
	factory->RegisterScript(TestScript::GetId(),
		[](const std::string&) -> ScriptMod* { return new TestScript(); },
		[](ScriptMod* script) { delete script; });
}

extern "C" __declspec(dllexport) void FinishModScripts(ScriptFactory* factory) {
}
