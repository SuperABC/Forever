#include "suites.h"

#include "econ_report.h"

#include "process_util.h"
#include "test_framework.h"
#include "world_build.h"

#include "common/step.h"
#include "common/utility.h"
#include "common/random.h"
#include "common/registry.h"
#include "society/job.h"
#include "map/map.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "society/society.h"
#include "society/organization.h"
#include "society/economy.h"
#include "industry/industry.h"
#include "industry/manufacture.h"
#include "industry/product.h"
#include "industry/storage.h"
#include "player/player.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <unordered_set>
#include <string>

using namespace std;

// 每日经济长跑：用WorldStep(和线上StepWorld同一份)逐日推进，逐日校验账本守恒，并给出逐日摘要哈希。
// 摘要哈希写到 $CORETEST_ECON_DIR/econ_digest_seed<S>_<run>.txt，父进程用同种子跑两次比对(严格一致)。

namespace {
	struct Digest {
		unsigned long long hash = 1469598103934665603ULL;
		void Mix(long long value) { hash = Fnv1a(&value, sizeof(value), hash); }
	};

	string EnvOr(const char* name, const string& fallback) {
		char* value = nullptr;
		size_t size = 0;
		if (_dupenv_s(&value, &size, name) != 0 || !value) return fallback;
		string result(value);
		free(value);
		return result;
	}

	long long CountEmployed(const Populace& populace) {
		long long employed = 0;
		for (Citizen* citizen : populace.GetCitizens()) if (citizen->GetJob()) employed++;
		return employed;
	}
}

namespace {
	// 跳到下个月1号再跑一天(月度结算只在月初)。
	DailyReport RunMonthStartDay(TestWorld& world, const WorldDomains& domains) {
		// 逐日推进到下个月1号(CrossDay只认单日跨越)，返回月初那天的日报。
		DailyReport report;
		for (int guard = 0; guard < 40; guard++) {
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			const bool crossed = world.player->CrossDay();
			report = WorldStep::Step(domains, crossed, WorldStepHooks());
			TickTestScripts(world, 86400.0);
			if (next.GetDay() == 1) break;
		}
		return report;
	}

	// 经济场景：分红路径、倒闭->股东集资重启。每个场景后账本总和仍必须为0。
	void RunEconScenarios(TestWorld& world, const WorldDomains& domains) {
		TestRun& run = TestRun::Get();
		Ledger& ledger = world.society->GetLedger();

		// 分红：给第一个有股东的组织注入1万元利润，月初应先缴企业税(25%)再分红，股东再缴所得税。
		for (Organization* organization : world.society->GetOrganizations()) {
			if (organization->GetShareholders().empty()) continue;
			const int64_t gap = organization->GetMod()->initialFunds - ledger.Balance(Holder::Of(organization));
			const int64_t profit = 1000000;
			ledger.Transfer(Holder::Outside(), Holder::Of(organization), max<int64_t>(0, gap) + profit, Flow::INJECTION);
			const DailyReport report = RunMonthStartDay(world, domains);
			run.Check(report.month.settled, "dividend scenario: month settlement ran on the first day of the month");
			run.Check(report.month.corporateTax >= profit * 25 / 100, "dividend scenario: corporate tax is at least 25% of the injected profit",
				to_string(static_cast<long long>(report.month.corporateTax)));
			run.Check(report.month.dividends > 0, "dividend scenario: dividends were paid");
			run.Check(report.month.dividendIncomeTax > 0, "dividend scenario: shareholders paid income tax on dividends");
			run.Check(ledger.Total() == 0, "dividend scenario: ledger total stays zero");
			break;
		}

		// 倒闭->重启：先让12个成年人富起来(重启要每个股东位都出得起初始资金)，再把一个组织打成负资产。
		{
			Organization* victim = world.society->GetOrganizations().front();
			int enriched = 0;
			for (Citizen* citizen : world.populace->GetCitizens()) {
				if (enriched >= 12) break;
				if (citizen->GetAge(world.populace->GetCurrentYear()) >= 18 && !citizen->IsDead()) {
					ledger.Transfer(Holder::Outside(), Holder::Of(citizen), 3000000, Flow::INJECTION);
					enriched++;
				}
			}
			ledger.Transfer(Holder::Of(victim), Holder::Outside(), ledger.Balance(Holder::Of(victim)) + 5000000, Flow::INJECTION);
			run.Check(ledger.Balance(Holder::Of(victim)) < 0, "bankruptcy scenario: organization was driven into negative equity");
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			const bool crossed = world.player->CrossDay();
			const DailyReport report = WorldStep::Step(domains, crossed, WorldStepHooks());
			TickTestScripts(world, 86400.0);
			run.Check(report.newBankruptcies >= 1, "bankruptcy scenario: the next day detects the bankruptcy",
				to_string(report.newBankruptcies));
			run.Check(report.restarts >= 1 || victim->IsBankrupt(), "bankruptcy scenario: organization restarts or stays flagged bankrupt");
			run.Check(ledger.Total() == 0, "bankruptcy scenario: ledger total stays zero");
		}
	}
}

void EconSuiteBody(TestWorld& world, const TestOptions& options) {
	TestRun& run = TestRun::Get();
	const int months = options.EffectiveMonths();
	const int days = months * 30;

	// 生成后账本为0由world套件查(同一个生成)；这里查模拟期间每天为0。
	WorldDomains domains;
	domains.map = world.map;
	domains.populace = world.populace;
	domains.society = world.society;
	domains.industry = world.industry;
	domains.traffic = world.traffic;
	domains.story = world.story;
	domains.player = world.player;
	domains.polit = world.polit;
	WorldStepHooks hooks; // 不注入：测试里脚本Change被忽略
	// 本次模拟中迁入的市民(月报表里统计"迁入后又离城"用)。
	unordered_set<const Citizen*> immigrantSet;
	Reporter::FinanceTotals finance;
	Reporter::ServiceTotals totals;
	hooks.onImmigrated = [&](Citizen* arrived) { immigrantSet.insert(arrived); finance.immigrated++; };
	long long bornTotal = 0, diedTotal = 0, marriedTotal = 0, movedTotal = 0;
	hooks.onDemography = [&](const DemographyReport& demography) {
		finance.born += static_cast<int>(demography.births.size());
		finance.died += static_cast<int>(demography.deaths.size());
		finance.married += static_cast<int>(demography.marriages.size());
		finance.moved += static_cast<int>(demography.moves.size());
		bornTotal += static_cast<long long>(demography.births.size());
		diedTotal += static_cast<long long>(demography.deaths.size());
		marriedTotal += static_cast<long long>(demography.marriages.size());
		movedTotal += static_cast<long long>(demography.moves.size());
	};

	// 月度经济报表(econ_report.h的Reporter)：只在父进程第一遍("a")写，同一份摘要比对不受影响。
	unique_ptr<Reporter> reporter;
	const string reportDir = EnvOr("CORETEST_ECON_DIR", "");
	if (!reportDir.empty() && EnvOr("CORETEST_ECON_RUN", "a") == "a") {
		filesystem::create_directories(reportDir);
		reporter = make_unique<Reporter>(*world.map, *world.populace, *world.society, *world.industry,
			reportDir + "/econ_report_seed" + to_string(options.childSeed) + ".txt");
		reporter->PrintCity();
		reporter->PrintInitial();
	}
	const int startYear = world.player->GetTime()->GetYear();

	Digest digest;
	int badLedgerDays = 0, ranDays = 0, debtWithDeposit = 0;
	long long departedTotal = 0, immigrantTotal = 0;
	size_t startPopulation = world.populace->GetCitizens().size();
	double slowestDay = 0;
	long long unscopedBefore = static_cast<long long>(RandomRegistry::UnscopedDraws());

	// 物流规则(industry.md"物流")：工坊出口某种货=营业的独立仓库都放不下它了(满了或到了这种货的上限)；独立仓库只在跨月那天出口；有货进口=当天没有工厂把同种货存进独立仓库。
	int exportWithSpace = 0, importWithSurplus = 0, overLimit = 0;
	int logisticsMonth = -1;
	unordered_set<const Storage*> clearedDepots; // 这个月初营业、参与了清货的独立仓库；停业的不清，重新营业后要等下次跨月才清到上限以内
	string firstLogisticsProblem;
	auto openDepots = [&]() { // 当天物流能用的独立仓库：停业名单是上一步同步的，所以要在推进之前取
		vector<const Storage*> depots;
		for (const auto& [name, storage] : world.industry->GetStorages()) {
			if (!storage->IsDepot()) continue;
			const Holder owner = world.society->OwnerOf(world.industry->GetStorageRoom(storage));
			if (owner.kind == Holder::ORGANIZATION && static_cast<const Organization*>(owner.ref)->IsBankrupt()) continue;
			depots.push_back(storage);
		}
		return depots;
	};
	auto checkLogistics = [&](const vector<const Storage*>& depots, int day) {
		const int month = world.player->GetTime()->GetYear() * 12 + world.player->GetTime()->GetMonth();
		const bool newMonth = month != logisticsMonth;
		logisticsMonth = month;
		if (newMonth) clearedDepots = unordered_set<const Storage*>(depots.begin(), depots.end());
		for (const Storage* depot : depots) for (const auto& [type, amount] : depot->GetStock()) {
			if (clearedDepots.count(depot) && amount > world.industry->GetDepotLimit(*depot, type) + 1.f && overLimit++ == 0 && firstLogisticsProblem.empty()) {
				firstLogisticsProblem = "day " + to_string(day) + " " + depot->GetName() + " holds " + to_string(amount) + " " + type;
			}
		}
		unordered_set<string> stored;
		for (const GoodsFlow& flow : world.industry->GetFlows()) if (flow.from && flow.to && flow.to->IsDepot()) stored.insert(flow.product);
		for (const GoodsFlow& flow : world.industry->GetFlows()) {
			if (flow.IsImport() && stored.count(flow.product)) {
				if (importWithSurplus++ == 0 && firstLogisticsProblem.empty()) firstLogisticsProblem = "day " + to_string(day) + " imported " + flow.product + " while a workshop stored it";
			}
			if (!flow.IsExport()) continue;
			if (flow.from->IsDepot()) {
				if (!newMonth && exportWithSpace++ == 0 && firstLogisticsProblem.empty()) firstLogisticsProblem = "day " + to_string(day) + " a depot exported " + flow.product + " within the month";
				continue;
			}
			for (const Storage* depot : depots) {
				if (depot->GetSpace() < 1.f || depot->GetAmount(flow.product) + 1.f > world.industry->GetDepotLimit(*depot, flow.product)) continue;
				if (exportWithSpace++ == 0 && firstLogisticsProblem.empty()) firstLogisticsProblem = "day " + to_string(day) + " exported " + flow.product + " while " + depot->GetName() + " had space";
				break;
			}
		}
	};

	for (int day = 1; day <= days; day++) {
		if (reporter && (day - 1) % 30 == 0) { reporter->BeginPeriod(); totals = Reporter::ServiceTotals(); finance = Reporter::FinanceTotals(); }
		// 前3天按跳时间的步法走24小时(和UE共用WorldStep::NextTimeSkipStop，覆盖跨小时计时器)，之后每天一步到次日0点。
		const bool skipLike = day <= 3;
		Time dayTarget = *world.player->GetTime();
		if (skipLike) dayTarget.AddHours(24);
		else { dayTarget.SetTime(0, 0, 0, 0); dayTarget.AddDays(1); }
		const auto begin = chrono::steady_clock::now();
		while (*world.player->GetTime() < dayTarget) {
			const Time next = skipLike ? WorldStep::NextTimeSkipStop(*world.player->GetTime(), dayTarget) : dayTarget;
			world.player->SetTime(next);
			const bool crossed = world.player->CrossDay();
			bool economyRan = false;
			const vector<const Storage*> depots = openDepots();
			const DailyReport report = WorldStep::Step(domains, crossed, hooks, &economyRan);
			TickTestScripts(world, 86400.0);
			if (economyRan) {
				ranDays++;
				checkLogistics(depots, day);
				departedTotal += static_cast<long long>(report.departed.size());
				if (reporter) {
					reporter->AccumulateIndustryDay();
					for (const auto& [category, stat] : report.services) {
						Reporter::ServiceTotals::Service& total = totals.services[category];
						total.demand += stat.demand; total.sold += stat.sold; total.unmet += stat.unmet; total.revenue += stat.revenue;
						for (const auto& [quality, sold] : stat.soldByQuality) total.soldByQuality[quality] += sold;
						total.exported += stat.exported; total.exportRevenue += stat.exportRevenue;
					}
					finance.turnover += report.stock.turnover; finance.volume += report.stock.volume;
					finance.bondIssued += report.bondIssued; finance.bondRepaid += report.bondRepaid; finance.printed += report.moneyPrinted;
					finance.deposited += report.invest.deposited; finance.withdrawn += report.invest.withdrawn;
					finance.depositInterest += report.month.interest.deposit; finance.bondInterest += report.month.interest.bond; finance.interestTax += report.month.interest.tax;
					finance.departed += static_cast<int>(report.departed.size());
					finance.departedHouseholds += report.month.departedHouseholds;
					finance.sharesIssued += report.month.sharesIssued; finance.sharesSubscribed += report.month.sharesSubscribed; finance.issueProceeds += report.month.issueProceeds;
					for (Citizen* gone : report.departed) if (immigrantSet.count(gone)) finance.departedImmigrants++;
					totals.newBankruptcies += report.newBankruptcies; totals.restarts += report.restarts; totals.hired += report.hired;
					totals.dismissedByBankruptcy += report.dismissedByBankruptcy; totals.positionsReopened += report.positionsReopened;
					totals.positionsOpened += report.month.positionsOpened; totals.positionsClosed += report.month.positionsClosed; totals.dismissed += report.month.dismissed;
				}
			}
		}
		slowestDay = max(slowestDay, chrono::duration<double>(chrono::steady_clock::now() - begin).count());

		const Ledger& ledger = world.society->GetLedger();
		if (ledger.Total() != 0) badLedgerDays++;
		// 存款是活期：市民的钱都是先花现金再花存款，不会出现欠着钱却还有存款的人。
		for (const auto& [citizen, balance] : ledger.GetCitizenBalances()) {
			if (balance < 0 && world.society->GetTreasury().DepositOf(citizen) > 0) debtWithDeposit++;
		}
		digest.Mix(static_cast<long long>(ledger.CitizensTotal()));
		digest.Mix(static_cast<long long>(ledger.OrganizationsTotal()));
		digest.Mix(static_cast<long long>(world.populace->GetCitizens().size()));
		digest.Mix(CountEmployed(*world.populace));
		digest.Mix(static_cast<long long>(world.society->GetOrganizations().size()));

		if (reporter && day % 30 == 0) {
			const int month = day / 30;
			const string title = to_string(startYear + (month - 1) / 12) + "年 第" + to_string(month) + "个月";
			reporter->PrintPeriod(title);
			reporter->PrintRunSummary(title, totals);
			int immigrantsActive = 0;
			for (const Citizen* c : immigrantSet) if (c->IsActive()) immigrantsActive++;
			reporter->PrintFinance(title, "月末" + to_string(month), finance, immigrantsActive);
			reporter->RecordSummaryRow("月末" + to_string(month));
		}
		if (day % 30 == 0) {
			const string prefix = "month " + to_string(day / 30) + " ";
			run.Metric(prefix + "citizens", static_cast<double>(world.populace->GetCitizens().size()), "");
			run.Metric(prefix + "employed", static_cast<double>(CountEmployed(*world.populace)), "");
			run.Metric(prefix + "citizens funds", static_cast<double>(ledger.CitizensTotal()), "");
			run.Metric(prefix + "organizations funds", static_cast<double>(ledger.OrganizationsTotal()), "");
			RecordMemory(prefix + "end"); // 每月内存：持续单调增长=泄漏/无上限的缓存，要查
		}
	}

	if (reporter) { reporter->PrintSummaryTable(); reporter->PrintFinanceTable(); }

	const size_t endPopulation = world.populace->GetCitizens().size();
	// 市民表只增不减：增加的人 = 迁入 + 出生。
	immigrantTotal = static_cast<long long>(endPopulation) - static_cast<long long>(startPopulation) - bornTotal;
	run.Metric("simulated days", days, "");
	run.Metric("economy days", ranDays, "");
	run.Metric("slowest day", slowestDay, "s");
	run.Metric("citizens departed", static_cast<double>(departedTotal), "");
	run.Metric("citizens immigrated (derived)", static_cast<double>(immigrantTotal), "");
	run.Metric("citizens born", static_cast<double>(bornTotal), "");
	run.Metric("citizens died naturally", static_cast<double>(diedTotal), "");
	run.Metric("marriages", static_cast<double>(marriedTotal), "");
	run.Metric("moves", static_cast<double>(movedTotal), "");
	run.Check(debtWithDeposit == 0, "no citizen is in debt while still holding a deposit", to_string(debtWithDeposit) + " citizen-days");
	run.Check(badLedgerDays == 0, "ledger total stays zero every day", to_string(badLedgerDays) + " bad days");
	run.Check(exportWithSpace == 0, "goods are exported only when no open depot can hold more of them, depots export only on a new month", to_string(exportWithSpace) + " flows, " + firstLogisticsProblem);
	run.Check(overLimit == 0, "open depots never hold more of a product than its limit", to_string(overLimit) + " cases, " + firstLogisticsProblem);
	run.Check(importWithSurplus == 0, "goods are imported only when no workshop had any left over", to_string(importWithSurplus) + " flows, " + firstLogisticsProblem);
	run.Check(ranDays >= days, "economy ran on every day", to_string(ranDays) + "/" + to_string(days));

	// 逐人检查：岗位互指。(余额是int64，不会有NaN，原来那条检查删了。)
	int jobMismatch = 0;
	for (Citizen* citizen : world.populace->GetCitizens()) {
		if (citizen->GetJob() && citizen->GetJob()->GetOccupant() != citizen) jobMismatch++;
	}
	run.Check(jobMismatch == 0, "jobs still point at their holders after the run", to_string(jobMismatch));

	const long long unscopedAfter = static_cast<long long>(RandomRegistry::UnscopedDraws());
	run.Check(unscopedAfter == unscopedBefore, "no unscoped random draw during the daily simulation",
		to_string(unscopedAfter - unscopedBefore) + " draws");

	// 摘要先算完再跑会改资金的场景，场景不进摘要。
	const unsigned long long digestHash = digest.hash;
	{
		// 向下的取整必须同时作用到预扣原料：配到实际0批时不能再按连续比例扣掉一点。
		ManufactureFactory& factory = Registry::Get().GetManufactureFactory();
		Manufacture* manufacture = new Manufacture(&factory, "manufacture_burger", "test_integer_deduct", world.industry);
		const auto& needs = manufacture->GetIngredientNeeds();
		const auto& targets = manufacture->GetTargets();
		int maxTarget = 0;
		float totalNeed = 0.f;
		for (const auto& [type, need] : needs) totalNeed += need;
		for (const auto& [type, count] : targets) maxTarget = max(maxTarget, count);
		bool noLoss = false;
		if (manufacture->IsValid() && totalNeed > 0.f && maxTarget > 0) {
			Storage* input = manufacture->GetInputCache();
			const float capacity = input->GetCapacity();
			for (const auto& [type, need] : needs) input->Input(type, need * capacity / totalNeed);
			const auto before = input->GetStock();
			manufacture->StartProduce(0.9f / static_cast<float>(maxTarget));
			float biggestChange = 0.f;
			for (const auto& [type, amount] : before) {
				biggestChange = max(biggestChange, std::abs(input->GetAmount(type) - amount));
			}
			manufacture->WorkAccount();
			noLoss = biggestChange < 1e-4f && manufacture->GetLastProduced().empty();
		}
		run.Check(noLoss, "manufacture with zero whole batches deducts no input material and produces nothing");
		delete manufacture;
	}
	RunEconScenarios(world, domains);

	// 摘要写盘供父进程比对同种子两次运行。
	const string dir = EnvOr("CORETEST_ECON_DIR", "");
	if (!dir.empty()) {
		filesystem::create_directories(dir);
		ofstream out(dir + "/econ_digest_seed" + to_string(options.childSeed) + "_" + EnvOr("CORETEST_ECON_RUN", "a") + ".txt");
		out << HexString(digestHash) << "\n";
	}
	run.Note("daily digest " + HexString(digestHash));
}

void RunEconSuite(const TestOptions& options) {
	TestRun::Get().Begin("econ", 0, options.selfCommand + " --suite econ");
	const TestOptions runOptions = options.OneSeedInQuick();
	const string dir = options.outDir + "/econ_digests";
	filesystem::remove_all(dir);
	_putenv_s("CORETEST_ECON_DIR", dir.c_str());
	const vector<string> months = { "--months", to_string(options.EffectiveMonths()) };
	_putenv_s("CORETEST_ECON_RUN", "a");
	RunSuiteInChildren(runOptions, "econ", runOptions.EffectiveMapSize(), months);
	TestRun& run = TestRun::Get();
	if (!options.quick) {
		_putenv_s("CORETEST_ECON_RUN", "b");
		// full档的第二遍只为了拿摘要：同种子必须逐日一致。检查和指标第一遍已经记过，不再导入。
		RunSuiteInChildren(runOptions, "econ", runOptions.EffectiveMapSize(), months, false, "_b");
		for (unsigned long long seed : runOptions.EffectiveSeeds()) {
			const string a = ReadWholeFile(dir + "/econ_digest_seed" + to_string(seed) + "_a.txt");
			const string b = ReadWholeFile(dir + "/econ_digest_seed" + to_string(seed) + "_b.txt");
			run.Check(!a.empty() && a == b, "same seed gives identical daily economy digest [seed " + to_string(seed) + "]",
				a + " vs " + b);
		}
	}
	_putenv_s("CORETEST_ECON_DIR", "");
	_putenv_s("CORETEST_ECON_RUN", "");
}
