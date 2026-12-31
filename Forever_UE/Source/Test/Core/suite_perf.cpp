#include "suites.h"

#include "test_framework.h"
#include "world_build.h"

#include "common/step.h"
#include "map/map.h"
#include "populace/populace.h"
#include "player/player.h"
#include "society/society.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

using namespace std;

// perf套件(子进程里)：每日tick耗时分布、按UE跳时间的步法跳15天的分域耗时。只记指标，不判失败。
// 生成各阶段耗时见所有世界子进程都记的stage.*；车位间车辆寻路的耗时和失败率在route套件(样本更多)。
// 2026-11-29删掉了预算文件budgets.json(阈值是实测的20~60倍、超了只写进不落json的Note，等于没有)和这里重复route套件的寻路抽样。

namespace {
	struct Stats { double p50 = 0, p95 = 0, max = 0; };

	Stats Summarize(vector<double>& samples) {
		Stats stats;
		if (samples.empty()) return stats;
		sort(samples.begin(), samples.end());
		stats.p50 = samples[samples.size() / 2];
		stats.p95 = samples[min(samples.size() - 1, samples.size() * 95 / 100)];
		stats.max = samples.back();
		return stats;
	}

	void Report(const string& name, const Stats& stats, const char* unit) {
		TestRun& run = TestRun::Get();
		run.Metric(name + " p50", stats.p50, unit);
		run.Metric(name + " p95", stats.p95, unit);
		run.Metric(name + " max", stats.max, unit);
	}

	void MeasureDailyTick(TestWorld& world, const TestOptions& options) {
		WorldDomains domains;
		domains.map = world.map;
		domains.populace = world.populace;
		domains.society = world.society;
		domains.industry = world.industry;
		domains.traffic = world.traffic;
		domains.story = world.story;
		domains.player = world.player;
		domains.polit = world.polit;
		vector<double> seconds;
		const int days = options.quick ? 10 : 30;
		for (int day = 0; day < days; day++) {
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			const bool crossed = world.player->CrossDay();
			const auto begin = chrono::steady_clock::now();
			WorldStep::Step(domains, crossed, WorldStepHooks());
			TickTestScripts(world, 86400.0);
			seconds.push_back(chrono::duration<double>(chrono::steady_clock::now() - begin).count());
		}
		Report("daily_tick", Summarize(seconds), "s");
		// 规模外推：按每千市民的单日耗时。
		const double citizens = static_cast<double>(world.populace->GetCitizens().size());
		if (citizens > 0) TestRun::Get().Metric("daily tick per 1000 citizens", Summarize(seconds).p50 / citizens * 1000.0, "s");
	}

	// 跳时间15天(死亡复活用的天数)的Core部分，步法和AForeverFrameworkActor::RunTimeSkipBudget共用WorldStep::NextTimeSkipStop：每步最多1小时、0点单独成站，
	// 每步Step之后同一时刻反复TickPopulace/TickSociety排空到期项。不含UE层(应用Change、Actor、渲染)。分域耗时见WorldStepProfile。
	void MeasureTimeSkip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		WorldDomains domains;
		domains.map = world.map;
		domains.populace = world.populace;
		domains.society = world.society;
		domains.industry = world.industry;
		domains.traffic = world.traffic;
		domains.story = world.story;
		domains.player = world.player;
		domains.polit = world.polit;
		WorldStepProfile profile;
		WorldStepHooks hooks;
		hooks.profile = &profile;
		Time target = *world.player->GetTime();
		target.AddDays(15);
		int drainRounds = 0;
		const auto begin = chrono::steady_clock::now();
		while (*world.player->GetTime() < target) {
			world.player->SetTime(WorldStep::NextTimeSkipStop(*world.player->GetTime(), target));
			WorldStep::Step(domains, world.player->CrossDay(), hooks);
			TickTestScripts(world, 86400.0);
			RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
			for (int round = 0; round < WorldStep::kTimeSkipMaxDrainRounds; round++) {
				const bool populaceDue = world.populace->HasDueTimers(*world.player->GetTime());
				const bool societyDue = world.society->HasDueTimers(*world.player->GetTime());
				if (!populaceDue && !societyDue) break;
				drainRounds++;
				if (populaceDue) WorldStep::TickPopulace(domains, false, request, hooks);
				if (societyDue) WorldStep::TickSociety(domains, false, request, hooks);
			}
		}
		const double total = chrono::duration<double>(chrono::steady_clock::now() - begin).count();
		run.Metric("skip15.total", total, "s");
		run.Metric("skip15.steps", profile.steps, "");
		run.Metric("skip15.drain rounds", drainRounds, "");
		run.Metric("skip15.populace ticks", profile.populaceTicks, "");
		run.Metric("skip15.society ticks", profile.societyTicks, "");
		run.Metric("skip15.map", profile.map, "s");
		run.Metric("skip15.populace", profile.populace, "s");
		run.Metric("skip15.society", profile.society, "s");
		run.Metric("skip15.industry", profile.industry, "s");
		run.Metric("skip15.economy", profile.economy, "s");
		run.Metric("skip15.demography", profile.demography, "s");
		run.Metric("skip15.immigration", profile.immigration, "s");
		run.Metric("skip15.polit", profile.polit, "s");
		run.Metric("skip15.traffic", profile.traffic, "s");
		run.Metric("skip15.story", profile.story, "s");
		run.Metric("skip15.citizens", static_cast<double>(world.populace->GetCitizens().size()), "");
	}
}

void PerfSuiteBody(TestWorld& world, const TestOptions& options) {
	RecordMemory("perform: before daily ticks");
	MeasureDailyTick(world, options);
	RecordMemory("perform: after daily ticks");
	MeasureTimeSkip(world);
}

void RunPerfSuite(const TestOptions& options) {
	TestRun::Get().Begin("perform", 0, options.selfCommand + " --suite perform");
	RunSuiteInChildren(options, "perform", options.EffectiveMapSize());
}
