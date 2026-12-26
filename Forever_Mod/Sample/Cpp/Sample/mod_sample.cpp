#include "map/building_factory.h"
#include "map/component_factory.h"
#include "map/green_factory.h"
#include "map/room_factory.h"
#include "story/script_factory.h"
#include "traffic/vehicle_factory.h"
#include "player/asset_factory.h"
#include "player/weapon_factory.h"
#include "populace/scheduler_factory.h"
#include "common/mod.h"
#include "script_sample.h"
#include "building_church.h"
#include "building_ferris.h"
#include "component_church.h"
#include "room_church_hall.h"
#include "room_church_office.h"
#include "vehicle_tank.h"
#include "weapon_rpg.h"
#include "asset_rpg.h"
#include "asset_ammo_rpg.h"
#include "scheduler_sample.h"
#include "green_mountain.h"

#pragma comment(lib, "Dependence.lib")

// 把宿主的随机host和debugf输出函数绑进本DLL自己那份Dependence，见Dependence/common/mod.md
FOREVER_MOD_BIND_HOST

extern "C" __declspec(dllexport) void* GetModDependencies() {
	static std::vector<std::pair<std::string, std::vector<std::string>>> dependencies = {
		{ SampleScript::GetId(), {} },
		// 教堂系列：建筑用同一个dll里的组合和两种房间。
		{ ChurchBuilding::GetId(), { ChurchComponent::GetId(), ChurchHallRoom::GetId(), ChurchOfficeRoom::GetId() } },
		{ ChurchComponent::GetId(), {} },
		{ ChurchHallRoom::GetId(), {} },
		{ ChurchOfficeRoom::GetId(), {} },
		// 摩天轮：没有房间，整座是插件里的一个Actor蓝图。
		{ FerrisBuilding::GetId(), {} },
		{ TankVehicle::GetId(), {} },
		// 火箭筒(2026-12-11从Basic搬来，验证外部武器mod)：武器换弹要用弹药资产；肩上的武器资产激活时装备这把武器。
		{ RpgWeapon::GetId(), { RpgAmmoAsset::GetId() } },
		{ RpgWeaponAsset::GetId(), { RpgWeapon::GetId() } },
		{ RpgAmmoAsset::GetId(), {} },
		{ SampleScheduler::GetId(), {} },
		{ MountainGreen::GetId(), {} },
	};
	return (void*)&dependencies;
}

extern "C" __declspec(dllexport) void* GetModBuildings() {
	static std::vector<std::string> mods = { ChurchBuilding::GetId(), FerrisBuilding::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModBuildings(BuildingFactory* factory) {
	factory->RegisterBuilding(ChurchBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new ChurchBuilding(); },
		[](BuildingMod* building) { delete building; },
		&ChurchBuilding::RandomAcreage, &ChurchBuilding::GetAcreageMin,
		&ChurchBuilding::GetAcreageMax, &ChurchBuilding::GetPower, &ChurchBuilding::Assign);
	factory->RegisterBuilding(FerrisBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new FerrisBuilding(); },
		[](BuildingMod* building) { delete building; },
		&FerrisBuilding::RandomAcreage, &FerrisBuilding::GetAcreageMin,
		&FerrisBuilding::GetAcreageMax, &FerrisBuilding::GetPower, &FerrisBuilding::Assign);
}

extern "C" __declspec(dllexport) void FinishModBuildings(BuildingFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModComponents() {
	static std::vector<std::string> mods = { ChurchComponent::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModComponents(ComponentFactory* factory) {
	factory->RegisterComponent(ChurchComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new ChurchComponent(); },
		[](ComponentMod* component) { delete component; });
}

extern "C" __declspec(dllexport) void FinishModComponents(ComponentFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModRooms() {
	static std::vector<std::string> mods = { ChurchHallRoom::GetId(), ChurchOfficeRoom::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModRooms(RoomFactory* factory) {
	factory->RegisterRoom(ChurchHallRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new ChurchHallRoom(); },
		[](RoomMod* room) { delete room; });
	factory->RegisterRoom(ChurchOfficeRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new ChurchOfficeRoom(); },
		[](RoomMod* room) { delete room; });
}

extern "C" __declspec(dllexport) void FinishModRooms(RoomFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModScripts() {
	static std::vector<std::string> mods = { SampleScript::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModScripts(ScriptFactory* factory) {
	factory->RegisterScript(SampleScript::GetId(),
		[](const std::string&) -> ScriptMod* { return new SampleScript(); },
		[](ScriptMod* script) { delete script; });
}

extern "C" __declspec(dllexport) void FinishModScripts(ScriptFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModVehicles() {
	static std::vector<std::string> mods = { TankVehicle::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModVehicles(VehicleFactory* factory) {
	factory->RegisterVehicle(TankVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TankVehicle(); },
		[](VehicleMod* vehicle) { delete vehicle; }, &TankVehicle::GetCategory);
}

extern "C" __declspec(dllexport) void FinishModVehicles(VehicleFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModAssets() {
	static std::vector<std::string> mods = { RpgAmmoAsset::GetId(), RpgWeaponAsset::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModAssets(AssetFactory* factory) {
	factory->RegisterAsset(RpgAmmoAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new RpgAmmoAsset(); },
		[](AssetMod* asset) { delete asset; });
	factory->RegisterAsset(RpgWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new RpgWeaponAsset(); },
		[](AssetMod* asset) { delete asset; });
}

extern "C" __declspec(dllexport) void FinishModAssets(AssetFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModWeapons() {
	static std::vector<std::string> mods = { RpgWeapon::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModWeapons(WeaponFactory* factory) {
	factory->RegisterWeapon(RpgWeapon::GetId(),
		[](const std::string&) -> WeaponMod* { return new RpgWeapon(); },
		[](WeaponMod* weapon) { delete weapon; });
}

extern "C" __declspec(dllexport) void FinishModWeapons(WeaponFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModSchedulers() {
	static std::vector<std::string> mods = { SampleScheduler::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModSchedulers(SchedulerFactory* factory) {
	factory->RegisterScheduler(SampleScheduler::GetId(),
		[](const std::string&) -> SchedulerMod* { return new SampleScheduler(); },
		[](SchedulerMod* scheduler) { delete scheduler; },
		&SampleScheduler::GetPower);
}

extern "C" __declspec(dllexport) void FinishModSchedulers(SchedulerFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModGreens() {
	static std::vector<std::string> mods = { MountainGreen::GetId() };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModGreens(GreenFactory* factory) {
	factory->RegisterGreen(MountainGreen::GetId(),
		[](const std::string&) -> GreenMod* { return new MountainGreen(); },
		[](GreenMod* green) { delete green; },
		&MountainGreen::GetPowerFree, &MountainGreen::GetPowerLinked);
}

extern "C" __declspec(dllexport) void FinishModGreens(GreenFactory* factory) {
}
