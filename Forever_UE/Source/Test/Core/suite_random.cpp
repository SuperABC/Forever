#include "suites.h"

#include "child_world.h"
#include "test_framework.h"

#include "common/config.h"
#include "common/mod.h"
#include "common/random.h"
#include "common/registry.h"
#include "map/building.h"
#include "map/room_factory.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>


using namespace std;

namespace {
	// 允许直接用C++随机库的文件(路径子串)及原因。其余文件出现即视为绕过了GetRandom。
	struct SourceAllow {
		const char* pathPart;
		const char* reason;
	};
	const SourceAllow kRandomSourceAllow[] = {
		{ "Dependence/common/random.", "种子流实现本身" },
		{ "Dependence/common/utility.cpp", "GetRandom无作用域时的random_device回退" },
		{ "Basic/player/puzzle_common.h", "PuzzleRng：缺省种子取自GetRandom，显式seed时不受控是设计" },
		{ "Wxdj/Cpp/Wxdj/battle/", "战斗内部随机，random.md声明不受约束" },
	};

	string Slashes(string path) {
		replace(path.begin(), path.end(), '\\', '/');
		return path;
	}

	string StripComment(const string& line) {
		const size_t pos = line.find("//");
		string code = pos == string::npos ? line : line.substr(0, pos);
		return code;
	}

	// 1. 同种子两个子进程指纹完全一致，不同种子必须不同，各阶段没有漏包的随机。
	void CheckDeterminism(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		const vector<unsigned long long> seeds = options.EffectiveSeeds();
		const int size = options.quick ? min(options.EffectiveMapSize(), 256) : options.EffectiveMapSize();
		const unsigned long long seedA = seeds[0];
		const unsigned long long seedB = seeds.size() > 1 ? seeds[1] : seeds[0] + 1;

		const ChildWorldResult first = RunWorldInChild(options, seedA, size, "random_a");
		const ChildWorldResult second = RunWorldInChild(options, seedA, size, "random_b");
		const ChildWorldResult other = RunWorldInChild(options, seedB, size, "random_c");
		const string repro = options.selfCommand + " --suite random --seed " + to_string(seedA) + " --size " + to_string(size);

		run.Check(first.exitCode == 0, "world generation child (seed A) succeeds", first.error);
		run.Check(second.exitCode == 0, "world generation child (seed A, again) succeeds", second.error);
		run.Check(other.exitCode == 0, "world generation child (seed B) succeeds", other.error);
		if (first.exitCode != 0 || second.exitCode != 0 || other.exitCode != 0) return;

		// 先逐阶段比签名，定位第一个分歧的阶段。
		string firstDivergent;
		for (size_t i = 0; i < first.stages.size() && i < second.stages.size(); i++) {
			if (first.stages[i].signature != second.stages[i].signature) { firstDivergent = first.stages[i].name; break; }
		}
		run.Check(firstDivergent.empty(), "same seed: every generation stage ends in an identical state", "first divergent stage: " + firstDivergent);
		const string diff = DiffFingerprint(first.fingerprint, second.fingerprint);
		run.Check(diff.empty(), "same seed gives an identical world across processes (all domains)", diff + "  repro: " + repro);
		const string otherDiff = DiffFingerprint(first.fingerprint, other.fingerprint);
		run.Check(!otherDiff.empty(), "different seeds give different worlds (the seed is effective)", "seed " + to_string(seedA) + " vs " + to_string(seedB));

		for (const WorldStage& stage : first.stages) {
			run.Check(stage.unscopedDelta == 0, "no unscoped GetRandom in stage " + stage.name,
				to_string(stage.unscopedDelta) + " draws outside any RandomScope  repro: " + repro);
			run.Metric("stage." + stage.name, stage.seconds, "s");
		}
	}

	// 2. 每个mod dll导出BindModHost：由ModTest查(run_tests.bat在CoreTest之前跑，同一批dll)。

	// 3. 源码里不允许出现绕过GetRandom的随机源。
	void CheckRandomSources(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		const regex pattern(R"(random_device|\bmt19937(_64)?\b|minstd_rand|default_random_engine|\bsrand\s*\(|\brand\s*\(\s*\)|random_shuffle|\bstd::shuffle\b|[^A-Za-z_:]shuffle\s*\()");
		vector<filesystem::path> roots = {
			filesystem::path(options.sourceRoot) / "Dependence", filesystem::path(options.sourceRoot) / "Core",
			filesystem::path(options.sourceRoot) / "Basic", filesystem::path(options.modRoot) };
		int filesScanned = 0, hits = 0;
		set<string> reported;
		for (const filesystem::path& root : roots) {
			error_code ec;
			if (!filesystem::exists(root, ec)) continue;
			for (filesystem::recursive_directory_iterator it(root, filesystem::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
				if (ec) break;
				if (!it->is_regular_file()) continue;
				const string path = Slashes(it->path().string());
				if (path.find("/x64/") != string::npos || path.find("/3rdParty/") != string::npos || path.find("/Intermediate/") != string::npos) continue;
				const string ext = it->path().extension().string();
				if (ext != ".cpp" && ext != ".h" && ext != ".hpp") continue;
				bool allowed = false;
				for (const SourceAllow& allow : kRandomSourceAllow) if (path.find(allow.pathPart) != string::npos) allowed = true;
				if (allowed) continue;
				filesScanned++;
				ifstream in(it->path());
				string line;
				int number = 0;
				while (getline(in, line)) {
					number++;
					const string code = StripComment(line);
					if (regex_search(code, pattern)) {
						hits++;
						const string where = path + ":" + to_string(number);
						run.Check(false, "random source bypasses GetRandom: " + where, line);
					}
				}
			}
		}
		run.Metric("source files scanned for random lint", filesScanned, "");
		run.Check(hits == 0, "no random source outside the seeded wrapper", to_string(hits) + " hits");
	}

	// 4. Snapshot/Restore：恢复后各流继续产生与"不存档直接继续"相同的序列。
	void CheckSnapshotRestore() {
		TestRun& run = TestRun::Get();
		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 777);
		RandomStream* map = RandomRegistry::GetDomainStream("core.map");
		RandomStream* mod = RandomRegistry::GetModStream("terrain_empty");
		for (int i = 0; i < 37; i++) { map->NextU64(); mod->NextU64(); }
		const vector<RandomRegistry::Entry> saved = RandomRegistry::Snapshot();

		vector<unsigned long long> direct;
		for (int i = 0; i < 64; i++) { direct.push_back(map->NextU64()); direct.push_back(mod->NextU64()); }

		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 999); // 故意换种子：恢复必须覆盖它
		RandomRegistry::Restore(saved);
		map = RandomRegistry::GetDomainStream("core.map");
		mod = RandomRegistry::GetModStream("terrain_empty");
		vector<unsigned long long> resumed;
		for (int i = 0; i < 64; i++) { resumed.push_back(map->NextU64()); resumed.push_back(mod->NextU64()); }
		run.Check(direct == resumed, "Restore resumes every stream exactly where the snapshot was taken");

		// 封顶的指数随机：平均是1、不超过MaxRandomExponential；cap<=1不波动也不抽随机。
		{
			CORE_RANDOM_SCOPE("coretest.exponential");
			constexpr int kDraws = 200000;
			double sum = 0.0, highest = 0.0, lowest = 1.0;
			for (int i = 0; i < kDraws; i++) {
				const double value = GetRandomExponential(3.f);
				sum += value;
				highest = max(highest, value);
				lowest = min(lowest, value);
			}
			run.Check(fabs(sum / kDraws - 1.0) < 0.02, "GetRandomExponential(3) averages 1", to_string(sum / kDraws));
			run.Check(lowest >= 0.0 && highest <= MaxRandomExponential(3.f) + 1e-4 && highest > 3.0, "GetRandomExponential(3) stays within its maximum", to_string(highest));
			run.Check(GetRandomExponential(1.f) == 1.f && GetRandomExponential(0.f) == 1.f && MaxRandomExponential(1.f) == 1.f, "GetRandomExponential(1) does not fluctuate");
		}

		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 777);
		const unsigned long long firstA = RandomRegistry::GetDomainStream("core.map")->NextU64();
		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 777);
		const unsigned long long firstB = RandomRegistry::GetDomainStream("core.map")->NextU64();
		run.Check(firstA == firstB, "Reset + same global seed reproduces the same stream");
		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 778);
		const unsigned long long firstC = RandomRegistry::GetDomainStream("core.map")->NextU64();
		run.Check(firstA != firstC, "different global seeds give different streams");
		RandomRegistry::Reset();
	}

	// 房间按tag加权随机(RoomFactory::GetTagCandidates + Building::PickTaggedRoom)：用测试里注册的假房间，不依赖任何具体mod。
	const unordered_map<string, float>& FakeTagsA() { static const unordered_map<string, float> t = { { "shop", 0.25f }, { "food", 0.5f } }; return t; }
	const unordered_map<string, float>& FakeTagsB() { static const unordered_map<string, float> t = { { "shop", 0.75f } }; return t; }
	const unordered_map<string, float>& FakeTagsZero() { static const unordered_map<string, float> t = { { "shop", 0.f } }; return t; }
	const char* FakeComponent() { return "component_fake"; }

	void CheckRoomTags() {
		TestRun& run = TestRun::Get();
		RoomFactory factory;
		auto create = [](const string&) -> RoomMod* { return nullptr; };
		auto destroy = [](RoomMod*) {};
		factory.RegisterRoom("room_fake_b", create, destroy, &FakeTagsB, &FakeComponent);
		factory.RegisterRoom("room_fake_a", create, destroy, &FakeTagsA, &FakeComponent);
		factory.RegisterRoom("room_fake_zero", create, destroy, &FakeTagsZero, &FakeComponent);
		factory.RegisterRoom("room_fake_disabled", create, destroy, &FakeTagsB, &FakeComponent);
		factory.RegisterRoom("room_fake_fallback", create, destroy);
		factory.SetModArgs({ { "room_fake_a", "" }, { "room_fake_b", "" }, { "room_fake_zero", "" }, { "room_fake_fallback", "" } });

		const vector<pair<string, float>> shop = factory.GetTagCandidates("shop");
		run.Check(shop.size() == 2 && shop[0].first == "room_fake_a" && shop[1].first == "room_fake_b" &&
			shop[0].second == 0.25f && shop[1].second == 0.75f,
			"room tags: candidates are enabled rooms with a positive weight, sorted by id");
		run.Check(factory.GetTagCandidates("none").empty(), "room tags: unknown tag has no candidates");
		run.Check(factory.GetComponent("room_fake_a") == "component_fake" && factory.GetComponent("room_fake_fallback").empty() &&
			factory.GetComponent("room_fake_disabled").empty(), "room tags: GetComponent only for enabled rooms that declare one");

		RandomRegistry::Reset();
		RandomRegistry::SetGlobalSeed(true, 4242);
		int countA = 0, countB = 0, other = 0;
		const int kDraws = 4000;
		{
			RandomScope scope(RandomRegistry::GetDomainStream("test.room_tags"));
			for (int i = 0; i < kDraws; i++) {
				const string id = Building::PickTaggedRoom("shop", "room_fake_fallback", factory);
				if (id == "room_fake_a") countA++;
				else if (id == "room_fake_b") countB++;
				else other++;
			}
		}
		const float shareB = static_cast<float>(countB) / kDraws;
		run.Check(other == 0 && fabs(shareB - 0.75f) < 0.04f, "room tags: weighted pick follows the weights (1:3)",
			"a=" + to_string(countA) + " b=" + to_string(countB) + " other=" + to_string(other));

		string picked;
		{
			RandomScope scope(RandomRegistry::GetDomainStream("test.room_tags"));
			picked = Building::PickTaggedRoom("none", "room_fake_fallback", factory);
		}
		run.Check(picked == "room_fake_fallback", "room tags: no candidate falls back to the given room", picked);

		// mod自定义权重上限(ClampModWeight，见Core/common/registry.md"权重上限")：[0,1]内原样返回，超出夹紧，负数和NaN按0。
		run.Check(ClampModWeight(0.5f, "test", "weight_fake") == 0.5f && ClampModWeight(1.f, "test", "weight_fake") == 1.f &&
			ClampModWeight(0.f, "test", "weight_fake") == 0.f, "mod weights: values within [0,1] are kept");
		run.Check(ClampModWeight(5.f, "test", "weight_fake") == 1.f && ClampModWeight(-2.f, "test", "weight_fake") == 0.f &&
			ClampModWeight(nanf(""), "test", "weight_fake") == 0.f, "mod weights: values outside [0,1] are clamped (NaN counts as 0)");

		bool threw = false;
		try {
			RandomScope scope(RandomRegistry::GetDomainStream("test.room_tags"));
			Building::PickTaggedRoom("none", "room_fake_disabled", factory);
		}
		catch (...) { threw = true; }
		run.Check(threw, "room tags: a disabled fallback room throws");
		RandomRegistry::Reset();
	}

	// 统一参数解析器(Dependence/common/mod.h)：语法、取值规则、--seed剥离。
	void CheckModArgs() {
		TestRun& run = TestRun::Get();
		ModArgs a("--merge 0.3 --bridge=0.5 --min 4 --flag --path C:/my maps/a.terrain --max -2");
		run.Check(fabs(a.GetFloat("merge", 0.f) - 0.3f) < 1e-6f, "ModArgs: --key value");
		run.Check(fabs(a.GetFloat("bridge", 0.f) - 0.5f) < 1e-6f, "ModArgs: --key=value");
		run.Check(a.GetInt("min", 0) == 4, "ModArgs: int");
		run.Check(a.GetInt("max", 0) == -2, "ModArgs: negative number is a value, not a key");
		run.Check(a.GetBool("flag", false) && a.Has("flag") && a.GetString("flag", "x").empty(), "ModArgs: valueless flag");
		run.Check(a.GetString("path") == "C:/my maps/a.terrain", "ModArgs: unquoted value with spaces");
		run.Check(a.GetInt("absent", 7) == 7 && !a.Has("absent"), "ModArgs: default when absent");
		run.Check(ModArgs("--n 12abc").GetInt("n", 5) == 5, "ModArgs: partial number falls back to default");
		run.Check(ModArgs("--p 5").GetFloat("p", 0.f, 0.f, 1.f) == 1.f, "ModArgs: clamp");
		run.Check(!ModArgs("--d=false").GetBool("d", true) && !ModArgs("--d 0").GetBool("d", true) && !ModArgs("--d OFF").GetBool("d", true), "ModArgs: false spellings");
		run.Check(ModArgs("--d=yes").GetBool("d", false) && ModArgs("").GetBool("d", true), "ModArgs: true / default");
		run.Check(ModArgs("--path=\"C:/a b/--x.t\" --n 1").GetString("path") == "C:/a b/--x.t", "ModArgs: quoted value hides --");
		run.Check(ModArgs("--k 1 --k 2").GetInt("k", 0) == 2, "ModArgs: last occurrence wins");
		run.Check(ModArgs("lead tokens --k 1").Positionals().size() == 2, "ModArgs: positionals");

		bool has = false; uint64_t seed = 0;
		string rest = RandomRegistry::ExtractSeed("--merge 0.3 --seed 42 --min 4", has, seed);
		run.Check(has && seed == 42 && rest == "--merge 0.3 --min 4", "ExtractSeed: strips --seed N", rest);
		rest = RandomRegistry::ExtractSeed("--seed=7", has, seed);
		run.Check(has && seed == 7 && rest.empty(), "ExtractSeed: --seed=N");
		rest = RandomRegistry::ExtractSeed("--path  C:/a b/x.t  --min 1", has, seed);
		run.Check(!has && rest == "--path  C:/a b/x.t  --min 1", "ExtractSeed: no seed leaves string untouched");
		rest = RandomRegistry::ExtractSeed("--seed abc --min 1", has, seed);
		run.Check(!has && rest == "--seed abc --min 1", "ExtractSeed: non-numeric seed is left for the mod");
		rest = RandomRegistry::ExtractSeed("--path=\"C:/a b/x.t\" --seed 3", has, seed);
		run.Check(has && seed == 3 && rest == "--path=\"C:/a b/x.t\"", "ExtractSeed: keeps quotes on remaining args", rest);
	}
}

void RunRandomSuite(const TestOptions& options) {
	TestRun::Get().Begin("random", 0, options.selfCommand + " --suite random");
	string error;
	if (!LoadTestConfig(options.configPath, 0, options.outDir, error)) {
		TestRun::Get().Check(false, "load config", error);
		return;
	}
	CheckModArgs();
	CheckRoomTags();
	CheckRandomSources(options);
	CheckSnapshotRestore();
	CheckDeterminism(options);
}

SuiteBody FindSuiteBody(const std::string& name) {
	if (name == "world") return WorldSuiteBody;
	if (name == "econ") return EconSuiteBody;
	if (name == "save") return SaveSuiteBody;
	if (name == "perform") return PerfSuiteBody;
	if (name == "route") return RouteSuiteBody;
	if (name == "green") return GreenSuiteBody;
	if (name == "presets") return PresetsSuiteBody;
	if (name == "plateau") return PlateauSuiteBody;
	if (name == "frontage") return FrontageSuiteBody;
	if (name == "green_ground") return GreenGroundSuiteBody;
	if (name == "polit") return PolitSuiteBody;
	if (name == "transit") return TransitSuiteBody;
	if (name == "transit_twice") return TransitTwiceSuiteBody;
	if (name == "transit_hub") return TransitHubSuiteBody;
	if (name == "transit_bus") return TransitBusSuiteBody;
	if (name == "unload") return UnloadSuiteBody;
	if (name == "fault") return FaultSuiteBody;
	if (name == "demography") return DemographySuiteBody;
	if (name == "scheduler") return SchedulerSuiteBody;
	if (name == "rail_world") return RailWorldSuiteBody;
	return nullptr;
}
