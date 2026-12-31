#include "suites.h"

#include "test_framework.h"
#include "world_build.h"

#include "common/config.h"
#include "common/json.h"
#include "story/change.h"
#include "story/event.h"
#include "story/script.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>

using namespace std;
namespace fs = std::filesystem;

// lint套件：不生成世界，只查"构建产物和源码是否一致"这类历史上最贵的坑——
// mod DLL用的Dependence和游戏的不一致 = 虚表/结构体布局可能已不一致(跨DLL读越界、崩溃)，见cross_dll_allocator_crash。
// 一致性看dll里编进去的FOREVER_DEPENDENCE_VERSION(Config发现阶段比对，不一致的dll不加载)，不看文件时间戳。

void RunLintSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("lint", 0, options.selfCommand + " --suite lint");
	string error;
	if (!LoadTestConfig(options.configPath, 0, options.outDir, error)) {
		run.Check(false, "load config", error);
		return;
	}

	// 版本不一致的dll在LoadTestConfig读config时已被Config跳过，这里把它们报出来。
	const vector<string> incompatible = Config::GetIncompatibleMods();
	for (const string& reason : incompatible) run.Check(false, "mod dll matches the Dependence version", reason);
	if (incompatible.empty()) run.Check(true, "every mod dll under dll_paths matches the Dependence version");

	int dlls = 0;
	for (const string& path : Config::GetMods()) {
		error_code ec;
		if (!fs::exists(path, ec)) {
			run.Check(false, "configured mod dll exists: " + path);
			continue;
		}
		dlls++;
	}
	run.Metric("mod dlls checked", dlls, ""); // "至少有一个mod dll"由ModTest查

	// 封闭词表覆盖：枚举、名字、反查、JSON解析逐一走一遍，新增词条漏任何一处都会在这里报出来。
	vector<pair<ChangeKind, string>> changes;
#define X(kind, name) changes.push_back({ ChangeKind::kind, #name });
	FOREVER_CHANGE_LIST(X)
#undef X
	unordered_set<string> changeNames;
	string badChange;
	for (const auto& [kind, name] : changes) {
		ChangeKind found = ChangeKind::ForRange;
		if (name.empty() || ChangeKindName(kind) != name || !FindChangeKind(name, found) || found != kind || !changeNames.insert(name).second) {
			badChange = name;
		}
	}
	run.Check(changes.size() == 60 && badChange.empty(), "change vocabulary: 60 unique names round-trip through ChangeKind", badChange);

	vector<pair<EventKind, string>> events;
#define X(kind, name) events.push_back({ EventKind::kind, #name });
	FOREVER_EVENT_LIST(X)
#undef X
	unordered_set<string> eventNames;
	string badEvent;
	for (const auto& [kind, name] : events) {
		EventKind found = EventKind::GameStart;
		if (name.empty() || EventKindName(kind) != name || !FindEventKind(name, found) || found != kind || !eventNames.insert(name).second) {
			badEvent = name;
		}
	}
	run.Check(events.size() == 39 && badEvent.empty(), "event vocabulary: 39 unique names round-trip through EventKind", badEvent);

	auto parse = [](const string& text, JsonValue& value) {
		JsonReader reader;
		return reader.Parse(text, value);
	};
	for (const auto& [kind, name] : events) {
		JsonValue json;
		unique_ptr<Event> event;
		bool ok = parse("{\"type\": \"" + name + "\"}", json);
		try {
			if (ok) event.reset(Event::ParseJson(kind, json));
		}
		catch (...) {
			ok = false;
		}
		run.Check(ok && event && event->GetKind() == kind && event->GetType() == name,
			"event vocabulary parses: " + name);
	}

	const pair<ChangeKind, const char*> changeJson[] = {
		{ ChangeKind::ForRange, R"({"type":"for_range","var":"i","from":"0","to":"1","do":[]})" },
		{ ChangeKind::PlaceHolder, R"({"type":"place_holder"})" },
		{ ChangeKind::GlobalMessage, R"({"type":"global_message","message":"'hello'"})" },
		{ ChangeKind::DebugPrint, R"({"type":"debug_print"})" },
		{ ChangeKind::SetValue, R"({"type":"set_value","variable":"self.user.x","value":"1"})" },
		{ ChangeKind::GlobalSetting, R"({"type":"global_setting","setting":"time_flow_ratio","value":"1"})" },
		{ ChangeKind::RemoveValue, R"({"type":"remove_value","variable":"self.user.x"})" },
		{ ChangeKind::DeactivateMilestone, R"({"type":"deactivate_milestone","milestone":"m"})" },
		{ ChangeKind::AddOption, R"({"type":"add_option","name":"'n'","option":"'o'"})" },
		{ ChangeKind::RemoveOption, R"({"type":"remove_option","name":"'n'","option":"'o'"})" },
		{ ChangeKind::SpawnNpc, R"({"type":"spawn_npc","name":"'N'"})" },
		{ ChangeKind::RemoveNpc, R"({"type":"remove_npc","name":"'N'"})" },
		{ ChangeKind::NPCRevive, R"({"type":"npc_revive","name":"'N'"})" },
		{ ChangeKind::NPCTeleport, R"({"type":"npc_teleport","name":"'N'","destination":"'R'"})" },
		{ ChangeKind::NPCNavigate, R"({"type":"npc_navigate","name":"'N'","destination":"'R'"})" },
		{ ChangeKind::AssignTask, R"({"type":"assign_task","destination":"'R'"})" },
		{ ChangeKind::TeleportPlayer, R"({"type":"teleport_player","destination":"'R'"})" },
		{ ChangeKind::OpenShop, R"({"type":"open_shop"})" },
		{ ChangeKind::StartPuzzle, R"({"type":"start_puzzle","puzzle":"'p'"})" },
		{ ChangeKind::PayWage, R"({"type":"pay_wage","amount":"1"})" },
		{ ChangeKind::EnterVehicle, R"({"type":"enter_vehicle","vehicle":"'v'"})" },
		{ ChangeKind::ShowRoute, R"({"type":"show_route","name":"'r'"})" },
		{ ChangeKind::VisualizeNavigation, R"({"type":"visualize_navigation","address":"'a'"})" },
		{ ChangeKind::VehicleCommand, R"({"type":"vehicle_command","vehicle":"'v'","command":"'stop'"})" },
		{ ChangeKind::VehicleNavigate, R"({"type":"vehicle_navigate","vehicle":"'v'","destination":"'R'"})" },
		{ ChangeKind::LeaveVehicle, R"({"type":"leave_vehicle","vehicle":"'v'"})" },
		{ ChangeKind::BoardVehicle, R"({"type":"board_vehicle","vehicle":"'v'"})" },
		{ ChangeKind::ForceLeave, R"({"type":"force_leave"})" },
		{ ChangeKind::SetDoor, R"({"type":"set_door","name":"'d'","access":true})" },
		{ ChangeKind::RecordObject, R"({"type":"record_object","object":"'room'","variable":"self.user.r"})" },
		{ ChangeKind::RegisterDoor, R"({"type":"register_door","name":"'d'","citizen":"'N'"})" },
		{ ChangeKind::JumpTime, R"({"type":"jump_time","time":"1"})" },
		{ ChangeKind::CreateTimer, R"({"type":"create_timer","name":"'t'","time":"1"})" },
		{ ChangeKind::RemoveTimer, R"({"type":"remove_timer","name":"'t'"})" },
		{ ChangeKind::LaunchElevator, R"({"type":"launch_elevator","building":"'b'","elevator":"'e'","floor":"1"})" },
		{ ChangeKind::Music, R"({"type":"music"})" },
		{ ChangeKind::PlayerSleep, R"({"type":"player_sleep"})" },
		{ ChangeKind::ChangeWeather, R"({"type":"change_weather","weather":"'cloudy'"})" },
		{ ChangeKind::ChangeWind, R"({"type":"change_wind","intensity":"0.5"})" },
		{ ChangeKind::ChangeControl, R"({"type":"change_control","name":"'N'"})" },
		{ ChangeKind::PickAsset, R"({"type":"pick_asset"})" },
		{ ChangeKind::GrantAsset, R"({"type":"grant_asset","asset_type":"'item'"})" },
		{ ChangeKind::DeductAsset, R"({"type":"deduct_asset","asset_type":"'item'"})" },
		{ ChangeKind::DropAsset, R"({"type":"drop_asset","asset_type":"'item'"})" },
		{ ChangeKind::SpawnEffect, R"({"type":"spawn_effect"})" },
		{ ChangeKind::SoundEffect, R"({"type":"sound_effect"})" },
		{ ChangeKind::SpawnActor, R"({"type":"spawn_actor"})" },
		{ ChangeKind::DestroyAsset, R"({"type":"destroy_asset"})" },
		{ ChangeKind::SingleDamage, R"({"type":"single_damage"})" },
		{ ChangeKind::SatisfyService, R"({"type":"satisfy_service"})" },
		{ ChangeKind::AreaDamage, R"({"type":"area_damage"})" },
		{ ChangeKind::CitizenFlee, R"({"type":"citizen_flee","name":"'N'","from":"'R'"})" },
		{ ChangeKind::SendSms, R"({"type":"send_sms","from":"'A'","to":"'B'"})" },
		{ ChangeKind::RequestGet, R"({"type":"request_get","request":"game time"})" },
		{ ChangeKind::RequestPost, R"({"type":"request_post","request":"global setting"})" },
		{ ChangeKind::OpenWidget, R"({"type":"open_widget","widget":"'/Game/W'"})" },
		{ ChangeKind::CloseWidget, R"({"type":"close_widget","widget":"'/Game/W'"})" },
		{ ChangeKind::GrantVehicle, R"({"type":"grant_vehicle","category":"'car'"})" },
		{ ChangeKind::TransferMoney, R"({"type":"transfer_money","from":"outside","to":"citizen","amount":"1"})" },
		{ ChangeKind::HireNpc, R"({"type":"hire_npc","name":"'N'","workplace":"'W'"})" },
	};
	run.Check(sizeof(changeJson) / sizeof(changeJson[0]) == changes.size(), "change vocabulary fixtures cover every ChangeKind");
	for (const auto& [kind, text] : changeJson) {
		JsonValue json;
		vector<Change*> parsed;
		string error;
		bool ok = parse(string("[") + text + "]", json);
		try {
			if (ok) parsed = Script::ParseChanges(json);
		}
		catch (const exception& e) {
			ok = false;
			error = e.what();
		}
		ok = ok && parsed.size() == 1 && parsed[0] && parsed[0]->GetKind() == kind && parsed[0]->GetType() == ChangeKindName(kind);
		for (Change* change : parsed) delete change;
		run.Check(ok, "change vocabulary parses: " + ChangeKindName(kind), error);
	}
}
