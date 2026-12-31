#include "suites.h"

#include "process_util.h"
#include "test_framework.h"
#include "world_build.h"

#include "common/config.h"
#include "common/registry.h"
#include "common/save.h"
#include "common/step.h"
#include "common/utility.h"
#include "player/player.h"
#include "populace/citizen.h"
#include "populace/populace.h"
#include "populace/scheduler.h"
#include "society/economy.h"
#include "society/society.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

// 日程(scheduler)的两个mod接口，用测试自己注册的假scheduler：
//   1) 保底人数：GetCount/AcceptCitizen和权重互不影响(恰好N个、至少N个)、人不够、以后新增的市民、存读档、全部权重为0时的兜底；
//      挑中的人写到 $CORETEST_SCHEDULER_DIR/scheduler_seed<S>_<run>.log，父进程同种子跑两遍比对；
//   2) 选档：SelectService收到的参数、改成最低/最高档后的销量、越界返回值。

namespace {
	const char* const kQuotaId = "scheduler_test_quota";
	const char* const kZeroId = "scheduler_test_zero";

	enum class Choice { Keep, Lowest, Highest, Negative, TooLarge };

	// 假scheduler的行为由静态变量控制，同一个注册项换着用。
	struct FakeState {
		float power = 0.f;
		int count = 0;
		Choice choice = Choice::Keep;
		const TestWorld* world = nullptr;   // 非空时核对收到的参数
		const Citizen* controlled = nullptr; // 他不应该被问
		string problem;                     // 第一个不对的地方
		int asked = 0, planned = 0;
	} fake;

	constexpr int kAcceptAge = 18;

	class FakeScheduler : public SchedulerMod {
	public:
		FOREVER_MOD_GENERIC_UNIT_TEST("scheduler")
		explicit FakeScheduler(const char* id) : id(id) {}
		const char* GetType() const override { return id; }
		const char* GetName() override { return id; }

		void DailyPlan(const Time&, RequestHandle*) override {
			fake.planned++;
			if (occupantName.empty()) Report("DailyPlan ran without occupantName");
		}

		int SelectService(const string& category, const vector<ServiceOption>& options, int64_t wealth, int assigned) override {
			fake.asked++;
			if (fake.world) CheckArguments(category, options, wealth, assigned);
			switch (fake.choice) {
			case Choice::Lowest: return 0;
			case Choice::Highest: return static_cast<int>(options.size()) - 1;
			case Choice::Negative: return -1;
			case Choice::TooLarge: return static_cast<int>(options.size());
			default: return assigned;
			}
		}

		static float QuotaPower() { return fake.power; }
		static int QuotaCount() { return fake.count; }
		static bool QuotaAccept(int age, bool female) { return age >= kAcceptAge && female; }
		static float ZeroPower() { return 0.f; }

	private:
		static void Report(const string& text) { if (fake.problem.empty()) fake.problem = text; }

		void CheckArguments(const string& category, const vector<ServiceOption>& options, int64_t wealth, int assigned) const {
			const Society& society = *fake.world->society;
			const Citizen* citizen = fake.world->populace->FindCitizenByName(occupantName);
			if (!citizen) return Report("unknown occupant \"" + occupantName + "\"");
			if (citizen == fake.controlled) Report("the controlled citizen was asked");
			if (society.FindServiceCategory(category) < 0) Report("unknown category " + category);
			if (wealth != society.WealthOf(citizen)) Report("wealth does not match " + citizen->GetName());
			if (options.empty() || assigned < 0 || assigned >= static_cast<int>(options.size())) Report("assigned is out of range in " + category);
			for (size_t i = 0; i < options.size(); i++) {
				if (options[i].price <= 0) Report("an option of " + category + " has no price");
				if (i > 0 && options[i].quality <= options[i - 1].quality) Report("options of " + category + " are not ascending by quality");
			}
		}

		const char* id;
	};

	// 启用config里原有的scheduler(可选)和两个假的。
	void EnableFakes(bool keepConfigured) {
		SchedulerFactory& factory = Registry::Get().GetSchedulerFactory();
		auto destroy = [](SchedulerMod* mod) { delete mod; };
		factory.RegisterScheduler(kQuotaId, [](const string&) -> SchedulerMod* { return new FakeScheduler(kQuotaId); }, destroy,
			&FakeScheduler::QuotaPower, &FakeScheduler::QuotaCount, &FakeScheduler::QuotaAccept);
		factory.RegisterScheduler(kZeroId, [](const string&) -> SchedulerMod* { return new FakeScheduler(kZeroId); }, destroy, &FakeScheduler::ZeroPower);
		unordered_map<string, string> args = { { kQuotaId, "" }, { kZeroId, "" } };
		if (keepConfigured) for (const auto& [id, arg] : Config::GetConceptMods("scheduler_mods")) args[id] = arg;
		factory.SetModArgs(args);
	}

	set<string> NamesOf(const Populace& populace, const string& type) {
		set<string> names;
		for (const Citizen* citizen : populace.GetCitizens()) {
			if (citizen->GetScheduler() && citizen->GetScheduler()->GetType() == type) names.insert(citizen->GetName());
		}
		return names;
	}

	void SpawnMany(Populace& populace, const string& prefix) {
		for (int i = 0; i < 200; i++) populace.SpawnCitizen(prefix + to_string(i), GENDER_FEMALE, populace.GetCurrentYear() - 30, 1, 1, "");
	}

	constexpr int kPeople = 400;
	constexpr int kQuota = 3;

	void CheckQuota(TestWorld& world, string& log) {
		TestRun& run = TestRun::Get();
		EnableFakes(true);

		// 权重0：恰好N个，都符合条件；以后新增的人抽不到；存读档后还是这几个。
		fake = FakeState();
		fake.count = kQuota;
		unique_ptr<Populace> exact = make_unique<Populace>();
		exact->Init(kPeople, kPeople);
		const set<string> chosen = NamesOf(*exact, kQuotaId);
		for (const string& name : chosen) log += name + "\n";
		bool accepted = true, everyone = true;
		for (const Citizen* citizen : exact->GetCitizens()) {
			if (!citizen->GetScheduler()) everyone = false;
			else if (chosen.count(citizen->GetName()) && !FakeScheduler::QuotaAccept(citizen->GetAge(exact->GetCurrentYear()), citizen->GetGender() == GENDER_FEMALE)) accepted = false;
		}
		run.Check(static_cast<int>(chosen.size()) == kQuota && accepted, "a count with weight 0 gives exactly that many accepted citizens", to_string(chosen.size()));
		run.Check(everyone, "everyone else still gets a scheduler");
		SpawnMany(*exact, "quota later ");
		run.Check(NamesOf(*exact, kQuotaId) == chosen, "later citizens never get a scheduler with weight 0");

		SaveArchive archive;
		PopulaceSaveCodec::Save(*exact, *world.map, nullptr, archive);
		vector<pair<JobExperience*, int>> pending;
		string error;
		unique_ptr<Populace> loaded(PopulaceSaveCodec::Load(archive, *world.map, pending, error));
		run.Check(loaded && NamesOf(*loaded, kQuotaId) == chosen, "the same citizens have it after loading a save", error);
		if (loaded) {
			SpawnMany(*loaded, "quota loaded ");
			run.Check(NamesOf(*loaded, kQuotaId) == chosen, "citizens added after loading do not get it either");
		}

		// 权重>0：至少N个，以后新增的人也能抽到。
		fake = FakeState();
		fake.count = kQuota;
		fake.power = 1.f;
		Populace atLeast;
		atLeast.Init(kPeople, kPeople);
		const size_t before = NamesOf(atLeast, kQuotaId).size();
		SpawnMany(atLeast, "weighted later ");
		const size_t after = NamesOf(atLeast, kQuotaId).size();
		run.Check(before > static_cast<size_t>(kQuota) && after > before, "a count with a weight gives at least that many, later citizens can get it too",
			to_string(before) + " then " + to_string(after));

		// 要的比符合条件的多：全给，其余的人照常。
		fake = FakeState();
		fake.count = 1000000;
		Populace all;
		all.Init(kPeople, kPeople);
		size_t eligible = 0;
		for (const Citizen* citizen : all.GetCitizens()) if (FakeScheduler::QuotaAccept(citizen->GetAge(all.GetCurrentYear()), citizen->GetGender() == GENDER_FEMALE)) eligible++;
		run.Check(eligible > 0 && NamesOf(all, kQuotaId).size() == eligible, "a count above the accepted citizens takes all of them and nobody else",
			to_string(NamesOf(all, kQuotaId).size()) + " of " + to_string(eligible));

		// 全部权重都是0：兜底均匀随机时不碰声明了保底人数的。
		EnableFakes(false);
		fake = FakeState();
		fake.count = kQuota;
		Populace fallback;
		fallback.Init(kPeople, kPeople);
		run.Check(static_cast<int>(NamesOf(fallback, kQuotaId).size()) == kQuota && NamesOf(fallback, kZeroId).size() == fallback.GetCitizens().size() - kQuota,
			"when every weight is 0 the fallback leaves out schedulers with a count", to_string(NamesOf(fallback, kQuotaId).size()));
		EnableFakes(true);
	}

	// 越界的返回值按assigned。
	void CheckSelectRange() {
		TestRun& run = TestRun::Get();
		Scheduler scheduler(&Registry::Get().GetSchedulerFactory(), &Registry::Get().GetScriptFactory(), kQuotaId, nullptr);
		const vector<ServiceOption> options = { { 100, 0.1f }, { 200, 0.2f }, { 300, 0.5f } };
		auto select = [&](Choice choice) { fake = FakeState(); fake.choice = choice; return scheduler.SelectService("food", options, 1000, 1); };
		run.Check(select(Choice::Keep) == 1 && select(Choice::Lowest) == 0 && select(Choice::Highest) == 2, "the index returned by the scheduler is used");
		run.Check(select(Choice::Negative) == 1 && select(Choice::TooLarge) == 1, "an index out of range falls back to the assigned one");
	}

	// 全城都换成假scheduler，跑几天，返回每个大类各档的销量。
	map<string, map<float, int>> RunDays(TestWorld& world, Choice choice, int days) {
		fake = FakeState();
		fake.choice = choice;
		fake.world = &world;
		for (const Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->GetRoom() && citizen->GetAge(*world.player->GetTime()) >= kAcceptAge) { fake.controlled = citizen; break; }
		}
		WorldDomains domains;
		domains.map = world.map;
		domains.populace = world.populace;
		domains.society = world.society;
		domains.industry = world.industry;
		domains.traffic = world.traffic;
		domains.story = world.story;
		domains.player = world.player;
		domains.polit = world.polit;
		WorldStepHooks hooks;
		hooks.controlledCitizen = hooks.protectedCitizen = fake.controlled;
		map<string, map<float, int>> sold;
		for (int day = 0; day < days; day++) {
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			const DailyReport report = WorldStep::Step(domains, world.player->CrossDay(), hooks);
			TickTestScripts(world, 86400.0);
			for (const auto& [category, stat] : report.services) {
				for (const auto& [quality, count] : stat.soldByQuality) sold[category][quality] += count;
			}
		}
		return sold;
	}

	void CheckSelection(TestWorld& world) {
		TestRun& run = TestRun::Get();
		for (Citizen* citizen : world.populace->GetCitizens()) {
			delete citizen->GetScheduler();
			citizen->SetScheduler(new Scheduler(&Registry::Get().GetSchedulerFactory(), &Registry::Get().GetScriptFactory(), kQuotaId, citizen));
		}
		constexpr int kDays = 10;
		const auto lowest = RunDays(world, Choice::Lowest, kDays);
		run.Check(fake.asked > 0 && fake.planned > 0, "the scheduler is asked where to buy", to_string(fake.asked));
		run.Check(fake.problem.empty(), "the arguments of SelectService match the world", fake.problem);
		const auto highest = RunDays(world, Choice::Highest, kDays);
		run.Check(fake.problem.empty(), "the arguments of SelectService match the world (second run)", fake.problem);

		int compared = 0;
		for (const auto& [category, tiers] : lowest) {
			auto other = highest.find(category);
			if (tiers.size() < 2 && (other == highest.end() || other->second.size() < 2)) continue;
			if (other == highest.end() || tiers.empty() || other->second.empty()) continue;
			const float cheapest = min(tiers.begin()->first, other->second.begin()->first);
			auto share = [&](const map<float, int>& sales) {
				double total = 0.0, cheap = 0.0;
				for (const auto& [quality, count] : sales) { total += count; if (quality == cheapest) cheap += count; }
				return total > 0.0 ? cheap / total : 0.0;
			};
			compared++;
			run.Check(share(tiers) > share(other->second), "choosing the lowest tier sells more of it than choosing the highest [" + category + "]",
				to_string(share(tiers)) + " vs " + to_string(share(other->second)));
		}
		run.Check(compared > 0, "at least one service category has more than one tier to choose from");
		run.Check(world.society->GetLedger().Total() == 0, "ledger total is zero after the schedulers chose");
	}

	string EnvValue(const char* name) {
		char* value = nullptr;
		size_t size = 0;
		if (_dupenv_s(&value, &size, name) != 0 || !value) return string();
		string result(value);
		free(value);
		return result;
	}
}

void SchedulerSuiteBody(TestWorld& world, const TestOptions& options) {
	string log;
	CheckQuota(world, log);
	CheckSelectRange();
	CheckSelection(world);
	const string dir = EnvValue("CORETEST_SCHEDULER_DIR");
	if (!dir.empty()) {
		ofstream out(dir + "/scheduler_seed" + to_string(options.childSeed) + "_" + EnvValue("CORETEST_SCHEDULER_RUN") + ".log", ios::binary);
		out << log;
	}
}

void RunSchedulerSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("scheduler", 0, options.selfCommand + " --suite scheduler");
	const string dir = options.outDir + "/scheduler_logs";
	error_code ec;
	filesystem::remove_all(dir, ec);
	filesystem::create_directories(dir, ec);
	_putenv_s("CORETEST_SCHEDULER_DIR", dir.c_str());
	_putenv_s("CORETEST_SCHEDULER_RUN", "a");
	RunSuiteInChildren(options, "scheduler", options.EffectiveMapSize());
	_putenv_s("CORETEST_SCHEDULER_RUN", "b");
	// 第二遍只为了比对挑中的人。
	RunSuiteInChildren(options, "scheduler", options.EffectiveMapSize(), {}, false, "_b");
	for (unsigned long long seed : options.EffectiveSeeds()) {
		const string a = ReadWholeFile(dir + "/scheduler_seed" + to_string(seed) + "_a.log");
		const string b = ReadWholeFile(dir + "/scheduler_seed" + to_string(seed) + "_b.log");
		run.Check(!a.empty() && a == b, "same seed picks the same citizens for a count [seed " + to_string(seed) + "]");
	}
}
