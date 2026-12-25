#include "suites.h"

#include "test_framework.h"
#include "world_build.h"

#include "common/config.h"
#include "common/path.h"
#include "common/random.h"
#include "common/registry.h"
#include "common/save.h"
#include "map/building.h"
#include "map/building_mod.h"
#include "story/script.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>


using namespace std;

// mods套件：只查"mod接进Core之后"的事——Core的Registry认不认得每个已发现的mod、id是否全局唯一、
// 命名计数器复位、Config对mod参数的读写。
// 对mod本身的测试(UnitTest、字段合法性、名字唯一、漏包随机、依赖声明)在ModTest里(Source/Test/Mod，只依赖Dependence，
// 给mod作者用)，run_tests.bat会在CoreTest之前先对config里的全部mod跑一遍ModTest。

void RunModsSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("mods", 0, options.selfCommand + " --suite mods");
	string error;
	if (!LoadTestConfig(options.configPath, 0, options.outDir, error)) {
		run.Check(false, "load config", error);
		return;
	}

	// Core的concept清单(Registry::ForEachConcept)和Dependence导出符号表对不上时，Registry构造就抛InternalException(CheckConceptList)，
	// 上面LoadTestConfig已经构造过了，不再单独查。mod id全局唯一由ModTest查(run_tests.bat在CoreTest之前跑，同一批dll)。
	const vector<Config::ModEntry> entries = Config::GetModEnables();
	run.Metric("mods discovered", static_cast<double>(entries.size()), "");

	map<string, int> perConcept;
	for (const Config::ModEntry& entry : entries) {
		// 启用它(单选concept会顶掉别的)并重载参数表，Core的Registry应当认得。
		Config::SetModEnabled(entry.conceptKey, entry.modId, true);
		Registry::Get().ReloadModArgs();
		run.Check(Registry::Get().CheckModRegistered(entry.modId), "mod is registered in its Factory: " + entry.modId);
		perConcept[entry.conceptKey]++;
	}
	for (const auto& [conceptKey, count] : perConcept) run.Metric("mods discovered: " + conceptKey, count, "");

	// 新开局复位命名计数器(SaveGame::ResetInstanceCounters)：同一进程连开两局，名字不能接着上一局往下编。
	// 取一个带计数器的building mod：复位后建的第一个实例，名字每次都应该一样。
	{
		BuildingFactory& factory = Registry::Get().GetBuildingFactory();
		vector<string> ids = factory.GetRegisteredIds();
		sort(ids.begin(), ids.end());
		string usedId, firstName, secondName;
		for (const string& id : ids) {
			SaveGame::ResetInstanceCounters();
			BuildingMod* first = factory.CreateBuilding(id);
			if (!first) continue;
			const bool hasCounter = first->GetInstanceCounter() >= 0;
			firstName = first->GetName();
			factory.DestroyBuilding(first);
			if (!hasCounter) continue; // 没有计数器的mod(占位模板)测不出来
			if (BuildingMod* extra = factory.CreateBuilding(id)) factory.DestroyBuilding(extra); // 让计数器再往前走一格
			SaveGame::ResetInstanceCounters();
			if (BuildingMod* second = factory.CreateBuilding(id)) {
				secondName = second->GetName();
				factory.DestroyBuilding(second);
			}
			usedId = id;
			break;
		}
		run.Check(!usedId.empty() && firstName == secondName, "ResetInstanceCounters restarts mod naming: " + usedId,
			"first '" + firstName + "' vs after reset '" + secondName + "'");
	}

	// Config::Get/SetModArgs：已启用读写conceptMods；禁用后参数暂存内存(不落盘)，再启用带回。
	for (const Config::ModEntry& entry : entries) {
		if (Config::IsUniqueConcept(entry.conceptKey)) continue;
		const string& ck = entry.conceptKey;
		const string& id = entry.modId;
		Config::SetModEnabled(ck, id, true);
		Config::SetModArgs(ck, id, "--a=1 --b");
		run.Check(Config::GetModArgs(ck, id) == "--a=1 --b", "mod args: set on enabled mod");
		Config::SetModEnabled(ck, id, false);
		run.Check(Config::GetModArgs(ck, id) == "--a=1 --b", "mod args: kept in memory after disable");
		Config::SetModArgs(ck, id, "--c");
		std::filesystem::create_directories(options.outDir); // 手动运行时--out目录可能还不存在，写不出文件会让下面的检查误判
		const string tmp = options.outDir + "/_modargs_test.json";
		Config::WriteConfig(tmp);
		{
			ifstream in(tmp);
			string text((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
			run.Check(text.find("--c") == string::npos, "mod args: stashed args are not written to disk");
		}
		Config::SetModEnabled(ck, id, true);
		run.Check(Config::GetModArgs(ck, id) == "--c", "mod args: restored on re-enable");
		Config::WriteConfig(tmp);
		{
			ifstream in(tmp);
			string text((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
			run.Check(text.find(id + " --c") != string::npos, "mod args: enabled args are written to disk", text.empty() ? "config file was not written (does the --out directory exist?)" : "");
		}
		remove(tmp.c_str());
		Config::SetModArgs(ck, id, "");
		break;
	}

	// 地图长宽：配置界面改了内存里的Config，WriteConfig要写回。
	{
		int oldW = 0, oldH = 0;
		const bool hadSize = Config::GetMapSize(oldW, oldH);
		std::filesystem::create_directories(options.outDir);
		Config::SetMapSize(512, 128);
		int w = 0, h = 0;
		run.Check(Config::GetMapSize(w, h) && w == 512 && h == 128, "config: SetMapSize is read back by GetMapSize");
		const string tmp = options.outDir + "/_paths_test.json";
		auto readText = [&]() { ifstream in(tmp); return string((istreambuf_iterator<char>(in)), istreambuf_iterator<char>()); };
		Config::WriteConfig(tmp);
		string text = readText();
		run.Check(text.find("512") != string::npos && text.find("128") != string::npos, "config: map_size from SetMapSize is written back");
		remove(tmp.c_str());
		if (hadSize) Config::SetMapSize(oldW, oldH);
	}

	// 路径规范化：同一个目录的不同写法(带".."、结尾带斜杠、反斜杠、盘符小写)只算一个根，不会多出一条。
	// 配置里已有的根本身也必须是规范写法(没有".."、没有反斜杠、结尾不带斜杠)。
	{
		auto altSpelling = [](const string& root) {
			const string leaf = std::filesystem::path(root).filename().string();
			string alt = root + "/../" + leaf + "/";
			for (char& c : alt) if (c == '/') c = '\\';
			if (alt.size() >= 2 && alt[1] == ':') alt[0] = static_cast<char>(tolower(static_cast<unsigned char>(alt[0])));
			return alt;
		};
		auto isNormal = [](const string& path) {
			return path.find("..") == string::npos && path.find('\\') == string::npos && !path.empty() && path.back() != '/';
		};
		const vector<string> resourceRoots = Config::GetResourceRootPaths();
		const vector<string> dllRoots = Config::GetDllPaths();
		bool allNormal = true;
		for (const string& root : resourceRoots) allNormal = allNormal && isNormal(root);
		for (const string& root : dllRoots) allNormal = allNormal && isNormal(root);
		run.Check(allNormal, "config paths are stored in normalized form");

		if (!resourceRoots.empty()) {
			Config::AddResourcePath(altSpelling(resourceRoots[0]));
			run.Check(Config::GetResourceRootPaths().size() == resourceRoots.size(),
				"adding another spelling of a resource path does not create a second root", altSpelling(resourceRoots[0]));
			Config::RemoveResourcePath(altSpelling(resourceRoots[0]));
			run.Check(Config::GetResourceRootPaths().size() + 1 == resourceRoots.size(), "removing by another spelling removes the root");
			Config::AddResourcePath(resourceRoots[0]); // 还原
			run.Check(Config::GetResourceRootPaths().size() == resourceRoots.size(), "resource root restored");
		}
		if (!dllRoots.empty()) {
			Config::AddDllPath(altSpelling(dllRoots[0]));
			run.Check(Config::GetDllPaths().size() == dllRoots.size(),
				"adding another spelling of a dll path does not create a second root", altSpelling(dllRoots[0]));
		}
	}

	// 对已在列表里的 mod 目录再添加一次会真重扫：仍提供的 id 保留启用状态和参数，
	// 已不存在的 id 的启用项和暂存参数一起删掉。
	{
		string sourceDll;
		for (const Config::ModEntry& entry : Config::GetModEnables()) {
			if (!entry.dllPath.empty()) { sourceDll = entry.dllPath; break; }
		}
		run.Check(!sourceDll.empty(), "mods suite has a discovered dll to copy for the rescan test");
		if (!sourceDll.empty()) {
			error_code ec;
			const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "mods_rescan");
			const filesystem::path copied = dir / filesystem::path(sourceDll).filename();
			filesystem::remove_all(dir, ec);
			filesystem::create_directories(dir, ec);
			filesystem::copy_file(filesystem::path(sourceDll), copied, filesystem::copy_options::overwrite_existing, ec);
			run.Check(!ec, "a built mod dll is copied into the rescan test directory", ec.message());

			const filesystem::path emptyConfig = filesystem::absolute(filesystem::path(options.outDir) / "mods_rescan_empty.json");
			ofstream(emptyConfig, ios::binary) << "{}";
			Config::ReadConfig(emptyConfig.string());
			Config::AddDllPath(dir.string());

			vector<Config::ModEntry> candidates;
			for (const Config::ModEntry& entry : Config::GetModEnables()) {
				if (!Config::IsUniqueConcept(entry.conceptKey)) candidates.push_back(entry);
			}
			run.Check(candidates.size() >= 2, "the copied mod dll provides at least two non-unique mods");
			if (candidates.size() >= 2) {
				const Config::ModEntry enabled = candidates[0];
				const Config::ModEntry stashed = candidates[1];
				Config::SetModEnabled(enabled.conceptKey, enabled.modId, true);
				Config::SetModArgs(enabled.conceptKey, enabled.modId, "--keep-enabled=1");
				Config::SetModArgs(stashed.conceptKey, stashed.modId, "--keep-disabled=2");

				Config::AddDllPath(dir.string());
				run.Check(Config::IsModEnabled(enabled.conceptKey, enabled.modId) &&
					Config::GetModArgs(enabled.conceptKey, enabled.modId) == "--keep-enabled=1",
					"re-adding the same mod directory keeps an enabled mod and its arguments");
				run.Check(!Config::IsModEnabled(stashed.conceptKey, stashed.modId) &&
					Config::GetModArgs(stashed.conceptKey, stashed.modId) == "--keep-disabled=2",
					"re-adding the same mod directory keeps a disabled mod and its stashed arguments");
				run.Check(Config::GetDllPaths().size() == 1, "re-adding the same mod directory does not create a second root");

				filesystem::remove(copied, ec);
				Config::AddDllPath(dir.string());
				run.Check(!ec && !Config::IsModEnabled(enabled.conceptKey, enabled.modId) &&
					Config::GetModArgs(enabled.conceptKey, enabled.modId).empty(),
					"a mod id no longer provided by the rescanned directory loses its enabled entry and arguments");
				run.Check(!Config::IsModEnabled(stashed.conceptKey, stashed.modId) &&
					Config::GetModArgs(stashed.conceptKey, stashed.modId).empty(),
					"a vanished disabled mod also loses its stashed arguments");
				run.Check(Config::GetModEnables().empty() && Config::GetDllPaths().empty(),
					"the empty rescanned directory leaves no discovered mods or roots");
			}

			Config::ReadConfig(options.configPath);
			filesystem::remove_all(dir, ec);
		}
	}

	// 路径接口约定全是 UTF-8：配置/dll/资源/脚本/模板都在中文目录和中文文件名下走一遍。
	{
		string sourceDll;
		uintmax_t smallest = static_cast<uintmax_t>(-1);
		for (const Config::ModEntry& entry : Config::GetModEnables()) {
			error_code sizeError;
			const uintmax_t size = filesystem::file_size(Utf8ToPath(entry.dllPath), sizeError);
			if (!sizeError && size < smallest) { smallest = size; sourceDll = entry.dllPath; }
		}
		const vector<string> sourceLayouts = Config::GetLayouts();
		run.Check(!sourceDll.empty() && !sourceLayouts.empty(), "the path test has a dll and a layout to copy");
		if (!sourceDll.empty() && !sourceLayouts.empty()) {
			error_code ec;
			const filesystem::path root = filesystem::absolute(Utf8ToPath(options.outDir)) / Utf8ToPath("路径编码测试");
			const filesystem::path dllDir = root / Utf8ToPath("模组目录/嵌套");
			const filesystem::path resourceDir = root / Utf8ToPath("资源目录");
			const filesystem::path configPath = root / Utf8ToPath("配置目录/中文配置.json");
			const filesystem::path copiedDll = dllDir / Utf8ToPath("模组.dll");
			const filesystem::path copiedLayout = resourceDir / Utf8ToPath(PathToUtf8(Utf8ToPath(sourceLayouts[0]).filename()));
			const filesystem::path scriptPath = resourceDir / Utf8ToPath("路径脚本.script");
			const filesystem::path textDir = resourceDir / Utf8ToPath("子目录");
			const filesystem::path textPath = textDir / Utf8ToPath("语音文件.txt");
			const filesystem::path writtenConfig = root / Utf8ToPath("配置目录/写回配置.json");
			filesystem::remove_all(root, ec);
			filesystem::create_directories(dllDir, ec);
			filesystem::create_directories(textDir, ec);
			filesystem::create_directories(configPath.parent_path(), ec);
			filesystem::copy_file(Utf8ToPath(sourceDll), copiedDll, filesystem::copy_options::overwrite_existing, ec);
			filesystem::copy_file(Utf8ToPath(sourceLayouts[0]), copiedLayout, filesystem::copy_options::overwrite_existing);
			ofstream(scriptPath, ios::binary) << "{ \"mod_dependences\": [\"mod_path_test\"] }";
			ofstream(textPath, ios::binary) << "text";
			const string configText =
				"{ \"dll_paths\": [\"" + JsonEscape(PathToUtf8(dllDir)) + "\"], "
				"\"resource_paths\": [\"" + JsonEscape(PathToUtf8(resourceDir)) + "\"] }";
			ofstream(configPath, ios::binary) << configText;

			Registry::Get().UnloadMods();
			Config::ReadConfig(PathToUtf8(configPath));
			const vector<Config::ModEntry> copiedMods = Config::GetModEnables();
			run.Check(!copiedMods.empty(), "ReadConfig discovers a mod dll below a UTF-8 directory");
			const string foundScript = Config::GetScriptPath("路径脚本");
			error_code sameError;
			run.Check(!foundScript.empty() && filesystem::equivalent(Utf8ToPath(foundScript), scriptPath, sameError) && !sameError,
				"resource scan finds a UTF-8 .script path in a Chinese directory", foundScript);
			run.Check(Config::FindMissingLayouts({ PathToUtf8(copiedLayout.stem()) }).empty(),
				"resource scan finds a .layout below a UTF-8 directory");
			vector<string> dependencies;
			string scriptError;
			run.Check(Script::TryReadModDependences(PathToUtf8(scriptPath), dependencies, scriptError) &&
				dependencies == vector<string>({ "mod_path_test" }),
				"script reading opens a UTF-8 path and reads its UTF-8 contents", scriptError);
			BuildingLayoutLibrary library;
			library.ReadTemplates({ PathToUtf8(copiedLayout) });
			run.Check(library.HasTemplate(PathToUtf8(copiedLayout.stem())),
				"layout reading opens a UTF-8 template path");
			const string foundText = Config::GetResourceFilePath("语音文件.txt");
			error_code textError;
			run.Check(!foundText.empty() && filesystem::equivalent(Utf8ToPath(foundText), textPath, textError) && !textError &&
				Config::ListResourceFiles("子目录", { ".txt" }) == vector<string>({ "语音文件.txt" }),
				"resource lookup and folder listing handle UTF-8 file and directory names", foundText);

			if (!copiedMods.empty()) {
				Config::ModEntry candidate = copiedMods[0];
				for (const Config::ModEntry& entry : copiedMods) {
					if (!Config::IsUniqueConcept(entry.conceptKey)) { candidate = entry; break; }
				}
				Config::SetModEnabled(candidate.conceptKey, candidate.modId, true);
				Config::SetModArgs(candidate.conceptKey, candidate.modId, "--path=中文参数");
				Config::WriteConfig(PathToUtf8(writtenConfig));
				run.Check(filesystem::exists(writtenConfig), "WriteConfig writes to a UTF-8 path");
				Config::ReadConfig(PathToUtf8(writtenConfig));
				run.Check(Config::IsModEnabled(candidate.conceptKey, candidate.modId) &&
					Config::GetModArgs(candidate.conceptKey, candidate.modId) == "--path=中文参数",
					"a UTF-8 config round-trips its path and mod arguments");
				Registry::Get().RefreshMods();
				run.Check(Registry::Get().CheckModRegistered(candidate.modId),
					"a mod dll below a UTF-8 directory loads through LoadLibraryW");
				Registry::Get().UnloadMods();
			}

			Config::ReadConfig(options.configPath);
			Registry::Get().RefreshMods();
			filesystem::remove_all(root, ec);
		}
	}
}
