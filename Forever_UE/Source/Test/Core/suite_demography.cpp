#include "suites.h"

#include "process_util.h"
#include "test_framework.h"
#include "world_build.h"

#include "common/random.h"
#include "common/utility.h"
#include "common/step.h"
#include "map/building.h"
#include "map/map.h"
#include "map/room.h"
#include "player/player.h"
#include "populace/citizen.h"
#include "populace/demography.h"
#include "populace/experience.h"
#include "populace/household.h"
#include "populace/kinship.h"
#include "populace/populace.h"
#include "society/emigration.h"
#include "traffic/traffic.h"
#include "society/job.h"
#include "society/ledger.h"
#include "society/organization.h"
#include "society/society.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace std;

// 运行时人口推进(Core/populace/demography)：
//   1) 用DemographyConfig把各项概率拉到1/0，逐个分支确定性地检查：自然死亡和遗产、怀孕、出生(住处/亲属/钱包)、
//      配对结婚同居(异性/成年/单身/非近亲、搬家后旧房空出)、成年搬出、被操控的市民跳过；
//   2) 用默认参数按WorldStep逐日跑400天：账本每天为0、住户和家互相一致、没有作用域外的随机数；
//   3) 事件日志写到 $CORETEST_DEMOGRAPHY_DIR/demography_seed<S>_<run>.log，父进程同种子跑两遍逐字节比对。

namespace {
	string EnvOr(const char* name, const string& fallback) {
		char* value = nullptr;
		size_t size = 0;
		if (_dupenv_s(&value, &size, name) != 0 || !value) return fallback;
		string result(value);
		free(value);
		return result;
	}

	// 只开某一项的配置(其余概率0)，各场景互不干扰。
	DemographyConfig Quiet() {
		DemographyConfig config;
		config.deathStartAge = 100000;
		config.pregnancyChancePerDay = 0.0;
		config.datingScale = 0.0;
		return config;
	}

	vector<Citizen*> Residents(const Room* room) {
		vector<Citizen*> out;
		if (!room) return out;
		for (const Household* household : room->GetHouseholds()) {
			for (Citizen* member : household->GetMembers()) if (member && member->IsActive()) out.push_back(member);
		}
		return out;
	}

	bool HasKinType(const Citizen* a, const Citizen* b, RELATIVE_TYPE type) {
		for (Experience* experience : a->GetExperiences()) {
			if (experience->GetCategory() != RELATIONSHIP_KINSHIP) continue;
			const KinshipExperience* kin = static_cast<KinshipExperience*>(experience);
			if (kin->GetOther() == b && kin->GetRelativeType() == type) return true;
		}
		return false;
	}

	// 住户和家互相一致：活人的家里有他所在的户，户里的成员都把这里当家；没有活人住的住宅没有户。
	string CheckResidency(TestWorld& world) {
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen->IsActive() || !citizen->GetRoom()) continue;
			Household* household = citizen->GetHousehold();
			if (!household || household->GetRoom() != citizen->GetRoom() || !household->Contains(citizen)) {
				return citizen->GetName() + " is not in a household of his home";
			}
		}
		for (const auto& [name, building] : world.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				if (!room) continue;
				for (const Household* household : room->GetHouseholds()) {
					if (household->GetMembers().empty()) return room->GetAddress() + " keeps an empty household";
					for (const Citizen* member : household->GetMembers()) {
						if (member->IsActive() && member->GetRoom() != room) return member->GetName() + " lives elsewhere but is still a member at " + room->GetAddress();
					}
				}
			}
		}
		return "";
	}

	// 遗产原样过户：现金、存款、国债、股票各按顺位继承，公司不掏钱；没有继承人时归政府/公司；欠款由城市外核销。
	void CheckEstate(TestWorld& world, const Time& now) {
		TestRun& run = TestRun::Get();
		Society& society = *world.society;
		Ledger& ledger = society.GetLedger();
		Treasury& treasury = society.GetTreasury();
		Organization* company = society.GetOrganizations().front();
		const Holder companyHolder = Holder::Of(company);

		// 四样资产都给一点(都不能被2整除)，股票从库存股里拿，不够就增加总股本。
		auto endow = [&](Citizen* citizen) {
			ledger.Transfer(Holder::Outside(), Holder::Of(citizen), 5000000, Flow::INJECTION);
			treasury.Deposit(ledger, citizen, 1000001);
			treasury.Subscribe(ledger, citizen, 500001, 600, 90);
			company->SetTotalShares(company->GetTotalShares() + 7);
			company->AdjustShares(citizen, 7);
		};
		struct Holdings { int64_t cash, deposit, bond, shares; };
		auto holdings = [&](const Citizen* citizen) {
			return Holdings{ ledger.Balance(Holder::Of(citizen)), treasury.DepositOf(citizen), treasury.BondsOf(citizen), company->SharesOf(citizen) };
		};
		auto livingChildren = [](const Citizen* citizen) {
			vector<Citizen*> out;
			for (Citizen* child : citizen->GetChildren()) if (child && child->IsActive()) out.push_back(child);
			return out;
		};

		// 有配偶又有子女：全给配偶，子女一分没有；公司账户不动。随后配偶去世：在世子女平分。
		Citizen* first = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen->IsActive() || !citizen->HasLivingSpouse()) continue;
			const vector<Citizen*> own = livingChildren(citizen), spouses = livingChildren(citizen->GetSpouse());
			if (own.size() >= 2 && own == spouses) { first = citizen; break; }
		}
		if (first) {
			Citizen* spouse = first->GetSpouse();
			const vector<Citizen*> children = livingChildren(first);
			endow(first);
			const int64_t companyBefore = ledger.Balance(companyHolder);
			const Holdings estate = holdings(first), before = holdings(spouse);
			const Holdings childBefore = holdings(children[0]);
			Demography::Kill(*world.map, society, first);
			const Holdings after = holdings(spouse), left = holdings(first), childAfter = holdings(children[0]);
			run.Check(after.cash == before.cash + estate.cash && after.deposit == before.deposit + estate.deposit &&
				after.bond == before.bond + estate.bond && after.shares == before.shares + estate.shares,
				"the spouse inherits cash, deposit, bonds and stocks as they are");
			run.Check(left.cash == 0 && left.deposit == 0 && left.bond == 0 && left.shares == 0, "nothing is left in the dead citizen's name");
			run.Check(childAfter.cash == childBefore.cash && childAfter.shares == childBefore.shares, "children inherit nothing while the spouse is alive");
			run.Check(ledger.Balance(companyHolder) == companyBefore, "an inherited stock costs the company nothing");

			vector<Holdings> childrenBefore;
			for (Citizen* child : children) childrenBefore.push_back(holdings(child));
			const Holdings whole = holdings(spouse);
			const vector<Citizen*> heirs = Demography::Kill(*world.map, society, spouse);
			const int64_t n = static_cast<int64_t>(children.size());
			Holdings gained{ 0, 0, 0, 0 };
			bool even = true;
			for (size_t i = 0; i < children.size(); i++) {
				const Holdings now2 = holdings(children[i]);
				const int64_t cash = now2.cash - childrenBefore[i].cash, deposit = now2.deposit - childrenBefore[i].deposit;
				const int64_t bond = now2.bond - childrenBefore[i].bond, shares = now2.shares - childrenBefore[i].shares;
				gained.cash += cash; gained.deposit += deposit; gained.bond += bond; gained.shares += shares;
				if (i > 0) even &= cash == max<int64_t>(0, whole.cash) / n && deposit == whole.deposit / n && shares == whole.shares / n;
			}
			run.Check(heirs == children && even && gained.cash == max<int64_t>(0, whole.cash) && gained.deposit == whole.deposit &&
				gained.bond == whole.bond && gained.shares == whole.shares, "without a spouse the living children share everything equally");
		}
		else run.Note("no couple with two shared children, spouse and children inheritance not exercised");

		// 没有配偶也没有子女：现金归政府，存款和国债政府不用再还，股票回到公司的库存股，公司不付钱。
		vector<Citizen*> heirless;
		for (Citizen* citizen : world.populace->GetCitizens()) {
		if (citizen->IsActive() && !citizen->HasLivingSpouse() && livingChildren(citizen).empty() && citizen->GetAge(now) >= kAdultAge && heirless.size() < 2) heirless.push_back(citizen);
		}
		if (heirless.size() == 2) {
			endow(heirless[0]);
			const Holdings estate = holdings(heirless[0]);
			const int64_t government = ledger.Balance(Holder::Government()), companyBefore = ledger.Balance(companyHolder);
			const int64_t deposits = treasury.TotalDeposits(), bonds = treasury.TotalBonds(), stock = company->TreasuryShares();
			Demography::Kill(*world.map, society, heirless[0]);
			run.Check(ledger.Balance(Holder::Government()) == government + estate.cash && treasury.TotalDeposits() == deposits - estate.deposit &&
				treasury.TotalBonds() == bonds - estate.bond, "without heirs the government takes the cash and no longer owes the deposit and bonds");
			run.Check(company->TreasuryShares() == stock + estate.shares && ledger.Balance(companyHolder) == companyBefore,
				"without heirs the stocks go back to the company for free");

			// 欠着钱去世：城市外核销，政府不替他还。
			const Holder debtor = Holder::Of(heirless[1]);
			society.Pay(debtor, Holder::Outside(), max<int64_t>(0, society.SpendableOf(heirless[1])) + 12345, Flow::INJECTION);
			const int64_t debt = -ledger.Balance(debtor), outside = ledger.Balance(Holder::Outside()), governmentNow = ledger.Balance(Holder::Government());
			Demography::Kill(*world.map, society, heirless[1]);
			run.Check(debt > 0 && ledger.Balance(debtor) == 0 && ledger.Balance(Holder::Outside()) == outside - debt &&
				ledger.Balance(Holder::Government()) == governmentNow, "a dead citizen's debt is written off by the outside");
		}
		else run.Note("fewer than two heirless citizens, estate without heirs not exercised");
		// remove_npc的inherit：财产按同一套规则继承，再移除；移除时没有东西可结算，钱不出城、公司不掏钱。
		Citizen* removed = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->HasLivingSpouse()) { removed = citizen; break; }
		}
		if (removed) {
			Citizen* spouse = removed->GetSpouse();
			endow(removed);
			const Holdings estate = holdings(removed), before = holdings(spouse);
			const int64_t outside = ledger.Balance(Holder::Outside()), companyBefore = ledger.Balance(companyHolder);
			Demography::Bequeath(*world.map, society, removed);
			Emigration::Remove(society, {}, removed, world.map, world.traffic);
			if (world.traffic) world.traffic->FlushPendingVehicleRemovals();
			const Holdings after = holdings(spouse), left = holdings(removed);
			run.Check(removed->IsRemoved() && after.cash == before.cash + estate.cash && after.deposit == before.deposit + estate.deposit &&
				after.bond == before.bond + estate.bond && after.shares == before.shares + estate.shares &&
				left.cash == 0 && left.deposit == 0 && left.bond == 0 && left.shares == 0,
				"remove_npc with inherit: the spouse inherits everything before the removal");
			run.Check(ledger.Balance(Holder::Outside()) == outside && ledger.Balance(companyHolder) == companyBefore,
				"remove_npc with inherit: no money leaves the city and the company pays nothing");
		}
		else run.Note("no married citizen left, remove_npc with inherit not exercised");
		run.Check(ledger.Total() == 0, "ledger total stays zero after every kind of estate");
	}

	void CheckDeath(TestWorld& world, const Time& now) {
		TestRun& run = TestRun::Get();
		Society& society = *world.society;
		Ledger& ledger = society.GetLedger();

		// 有在世配偶的人：遗产给配偶、工作空出来。
		Citizen* married = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->HasLivingSpouse() && citizen->GetJob()) { married = citizen; break; }
		}
		if (married) {
			Citizen* spouse = married->GetSpouse();
			Job* job = married->GetJob();
			const int64_t before = ledger.Balance(Holder::Of(spouse));
			const int64_t own = ledger.Balance(Holder::Of(married));
			vector<Citizen*> heirs = Demography::Kill(*world.map, society, married);
			run.Check(!married->IsActive() && married->IsDead(), "a natural death marks the citizen dead");
			run.Check(job->GetOccupant() == nullptr && married->GetJob() == nullptr, "the dead citizen's job is released");
			run.Check(heirs.size() == 1 && heirs[0] == spouse, "the living spouse is the only heir");
			run.Check(ledger.Balance(Holder::Of(married)) == 0, "the dead citizen's account ends at zero");
			if (own > 0) run.Check(ledger.Balance(Holder::Of(spouse)) >= before + own, "the spouse receives the estate",
				to_string(before) + " + " + to_string(own) + " -> " + to_string(ledger.Balance(Holder::Of(spouse))));
			run.Check(ledger.Total() == 0, "ledger total stays zero after an inheritance");
			run.Check(married->GetHousehold() == nullptr, "the dead citizen leaves his household");
		}
		else run.Note("no married citizen with a job, inheritance not exercised");
		CheckEstate(world, now);

		// 独居的人死了，房子变成空房。
		Citizen* alone = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->GetRoom() && Residents(citizen->GetRoom()).size() == 1) { alone = citizen; break; }
		}
		if (alone) {
			Room* home = alone->GetRoom();
			Demography::Kill(*world.map, society, alone);
			run.Check(home->GetHouseholds().empty(), "the home of a citizen who lived alone becomes vacant after his death");
		}
		else run.Note("nobody lives alone, vacancy after death not exercised");

		// Daily：只让最老的人达到"必死"的概率；他被操控时跳过，不操控时死亡。
		Citizen* oldest = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && (!oldest || citizen->GetAge(now) > oldest->GetAge(now))) oldest = citizen;
		}
		if (oldest) {
			DemographyConfig config = Quiet();
			config.deathStartAge = oldest->GetAge(now) - 1;
			config.deathRatePerYear = 1.0;
			DemographyReport skipped = Demography::Daily(*world.populace, *world.map, society, now, oldest, config);
			run.Check(oldest->IsActive(), "the controlled citizen never dies naturally");
			oldest->SetInSimulation(false);
			Demography::Daily(*world.populace, *world.map, society, now, nullptr, config);
			run.Check(oldest->IsActive(), "a citizen outside the simulation never dies of old age");
			oldest->SetInSimulation(true);
			DemographyReport died = Demography::Daily(*world.populace, *world.map, society, now, nullptr, config);
			bool reported = false;
			for (const DemographyReport::Death& death : died.deaths) reported |= death.citizen == oldest;
			run.Check(!oldest->IsActive() && reported, "Daily kills a citizen whose death chance is 1 and reports it");
			(void)skipped;
		}
	}

	// 被打死(Citizen::TakeDamage已经把人标成死亡)之后的结算和复活，见demography.md"被打死"。这里只测通用规则：
	// 和自然死亡同一套善后；剧情角色不结算；复活的人名下什么都没有；复活后的回家规则；配偶再婚；尸体标记。
	void CheckKilled(TestWorld& world, const Time& now) {
		TestRun& run = TestRun::Get();
		Map& map = *world.map;
		Society& society = *world.society;
		Ledger& ledger = society.GetLedger();
		Treasury& treasury = society.GetTreasury();
		auto kill = [](Citizen* citizen) { citizen->TakeDamage(citizen->GetMaxHealth() + 1.f); };
		auto livesAt = [](const Citizen* citizen, const Room* room) {
			const Household* household = citizen->GetHousehold();
			return citizen->GetRoom() == room && household && household->GetRoom() == room && household->Contains(citizen);
		};

		// 有在世配偶、有工作、和配偶同住的人：结算和自然死亡一样；再结算一次什么都不变；复活后一无所有，回到家人那里。
		Citizen* married = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen->IsActive() || !citizen->IsInSimulation() || !citizen->HasLivingSpouse() || !citizen->GetJob()) continue;
			if (citizen->GetRoom() && citizen->GetRoom() == citizen->GetSpouse()->GetRoom()) { married = citizen; break; }
		}
		if (married) {
			Citizen* spouse = married->GetSpouse();
			Job* job = married->GetJob();
			Room* home = married->GetRoom();
			ledger.Transfer(Holder::Outside(), Holder::Of(married), 3000001, Flow::INJECTION);
			treasury.Deposit(ledger, married, 1000001);
			const int64_t own = ledger.Balance(Holder::Of(married)), ownDeposit = treasury.DepositOf(married);
			const int64_t before = ledger.Balance(Holder::Of(spouse)), beforeDeposit = treasury.DepositOf(spouse);
			kill(married);
			run.Check(married->IsDead() && job->GetOccupant() == married && married->GetHousehold() != nullptr,
				"lethal damage alone only marks the citizen dead (job and household untouched until the settlement)");
			const vector<Citizen*> heirs = Demography::SettleKilled(map, society, married);
			run.Check(heirs.size() == 1 && heirs[0] == spouse && ledger.Balance(Holder::Of(married)) == 0 && treasury.DepositOf(married) == 0 &&
				ledger.Balance(Holder::Of(spouse)) == before + max<int64_t>(0, own) && treasury.DepositOf(spouse) == beforeDeposit + ownDeposit,
				"a killed citizen's estate goes to his heirs like a natural death");
			run.Check(job->GetOccupant() == nullptr && married->GetJob() == nullptr, "a killed citizen's job is released");
			run.Check(married->GetHousehold() == nullptr && married->GetRoom() == home, "a killed citizen leaves his household and keeps his home as a record");
			const int64_t settled = ledger.Balance(Holder::Of(spouse));
			run.Check(Demography::SettleKilled(map, society, married).size() == 1 && ledger.Balance(Holder::Of(spouse)) == settled,
				"settling the same death again moves nothing");

			married->LeaveCorpse(1.5f, 2.5f, 0.25f, 45.f);
			float x = 0.f, y = 0.f, z = 0.f;
			married->GetPosition(x, y, z);
			run.Check(married->HasCorpse() && married->HasPosition() && x == 1.5f && y == 2.5f && z == 0.25f && married->GetCorpseYaw() == 45.f,
				"a dead citizen can leave a corpse with a position and a facing");
			spouse->LeaveCorpse(1.f, 1.f, 1.f, 0.f);
			run.Check(!spouse->HasCorpse(), "a living citizen cannot leave a corpse");

			Demography::Revive(map, married);
			run.Check(married->IsActive() && !married->HasCorpse() && !married->HasPosition() && married->GetCurrentRoom() == nullptr,
				"a revived citizen has no corpse and is not placed anywhere until he is teleported");
			run.Check(ledger.Balance(Holder::Of(married)) == 0 && treasury.DepositOf(married) == 0 && married->GetJob() == nullptr,
				"a revived citizen has no money and no job");
			run.Check(livesAt(married, home) && married->GetHousehold() == spouse->GetHousehold() && married->GetSpouse() == spouse,
				"a revived citizen moves back in with his family");
		}
		else run.Note("no married working citizen living with the spouse, killing and reviving not exercised");

		// 剧情角色(不参与模拟)被打死不结算：钱、工作、户都不动；复活后原样。
		Citizen* story = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->IsInSimulation() && citizen->GetJob() && citizen->GetHousehold()) { story = citizen; break; }
		}
		if (story) {
			story->SetInSimulation(false);
			Job* job = story->GetJob();
			Household* household = story->GetHousehold();
			ledger.Transfer(Holder::Outside(), Holder::Of(story), 12345, Flow::INJECTION);
			const int64_t balance = ledger.Balance(Holder::Of(story));
			kill(story);
			const vector<Citizen*> heirs = Demography::SettleKilled(map, society, story);
			run.Check(heirs.empty() && ledger.Balance(Holder::Of(story)) == balance && job->GetOccupant() == story && story->GetHousehold() == household,
				"a killed citizen outside the simulation is not settled");
			Demography::Revive(map, story);
			run.Check(story->IsActive() && story->GetJob() == job && story->GetHousehold() == household, "reviving him brings him back as he was");
			story->SetInSimulation(true);
		}

		// 独居的人被打死：房子空出来；复活时房子还空着就住回去。
		auto pickAlone = [&]() -> Citizen* {
			for (Citizen* citizen : world.populace->GetCitizens()) {
				if (citizen->IsActive() && citizen->IsInSimulation() && citizen->GetRoom() && Residents(citizen->GetRoom()).size() == 1 &&
					citizen->GetRoom()->GetHouseholds().size() == 1) return citizen;
			}
			return nullptr;
		};
		if (Citizen* alone = pickAlone()) {
			Room* home = alone->GetRoom();
			kill(alone);
			Demography::SettleKilled(map, society, alone);
			run.Check(home->GetHouseholds().empty(), "the home of a killed citizen who lived alone becomes vacant");
			Demography::Revive(map, alone);
			run.Check(livesAt(alone, home) && home->GetHouseholds().size() == 1, "a revived citizen gets his still vacant home back");
		}
		else run.Note("nobody lives alone, vacancy after a killing not exercised");

		// 复活时原来的家已经被不相干的人住了：有空房就换一间空房，没有就回去合住(另算一户)。
		if (Citizen* alone = pickAlone()) {
			Room* home = alone->GetRoom();
			Citizen* stranger = nullptr;
			for (Citizen* citizen : world.populace->GetCitizens()) {
		if (!citizen->IsActive() || citizen == alone || !citizen->GetRoom() || citizen->GetRoom() == home || citizen->GetAge(now) < kAdultAge) continue;
				if (citizen->GetSpouse() == alone || alone->GetSpouse() == citizen || IsCloseRelative(alone, citizen)) continue;
				stranger = citizen;
				break;
			}
			if (stranger) {
				kill(alone);
				Demography::SettleKilled(map, society, alone);
				map.MoveCitizen(stranger, home);
				bool related = false;
				for (const Household* household : home->GetHouseholds()) related |= household->IsRelatedTo(alone);
				const bool vacancy = map.PickVacantResidence() != nullptr;
				Demography::Revive(map, alone);
				if (related) run.Note("the picked stranger counts as family, the occupied home case is not exercised");
				else if (vacancy) {
					Room* moved = alone->GetRoom();
					run.Check(moved && moved != home && livesAt(alone, moved) && moved->GetHouseholds().size() == 1,
						"a revived citizen whose home is taken by strangers moves into a vacant home");
				}
				else {
					run.Check(livesAt(alone, home) && alone->GetHousehold() != stranger->GetHousehold(),
						"with no vacant home a revived citizen shares his old home as a separate household");
				}
			}
		}

		// 死的这段时间配偶再婚了：复活后自己是单身。
		Citizen* widowed = nullptr;
		Citizen* suitor = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->IsInSimulation() && citizen->HasLivingSpouse() && citizen->GetSpouse()->GetSpouse() == citizen) { widowed = citizen; break; }
		}
		for (Citizen* citizen : world.populace->GetCitizens()) {
		if (widowed && citizen->IsActive() && citizen != widowed && citizen != widowed->GetSpouse() && !citizen->GetSpouse() && citizen->GetAge(now) >= kAdultAge) { suitor = citizen; break; }
		}
		if (widowed && suitor) {
			Citizen* spouse = widowed->GetSpouse();
			kill(widowed);
			Demography::SettleKilled(map, society, widowed);
			run.Check(!spouse->HasLivingSpouse(), "the spouse of a killed citizen counts as single");
			spouse->SetSpouse(suitor);
			suitor->SetSpouse(spouse);
			Demography::Revive(map, widowed);
			run.Check(widowed->IsActive() && widowed->GetSpouse() == nullptr && spouse->GetSpouse() == suitor,
				"a revived citizen whose spouse remarried is single again");
		}
		else run.Note("no couple and single adult available, remarriage before a revival not exercised");

		run.Check(ledger.Total() == 0, "ledger total stays zero after killings and revivals");
	}

	void CheckBirth(TestWorld& world, const Time& now) {
		TestRun& run = TestRun::Get();
		const Time today(now.GetYear(), now.GetMonth(), now.GetDay());

		// 怀孕：概率拉到1，所有符合条件的女性都怀上，预产期280天后。
		{
			DemographyConfig config = Quiet();
			config.pregnancyChancePerDay = 1.0;
			Demography::Daily(*world.populace, *world.map, *world.society, now, nullptr, config);
			size_t pregnant = 0, bad = 0;
			Time due = today;
			due.AddDays(config.pregnancyDays);
			for (Citizen* citizen : world.populace->GetCitizens()) {
				if (!citizen->IsPregnant()) continue;
				pregnant++;
				const int age = citizen->GetAge(now);
				if (citizen->GetGender() != GENDER_FEMALE || !citizen->HasLivingSpouse() || age < config.fertileMinAge ||
					age > config.fertileMaxAge || !(citizen->GetPregnancyDue() == due)) bad++;
			}
			run.Metric("pregnant after one forced day", static_cast<double>(pregnant), "");
			run.Check(pregnant > 0, "forced pregnancy chance makes some women pregnant");
			run.Check(bad == 0, "only fertile married women get pregnant, due in 280 days", to_string(bad));
			for (Citizen* citizen : world.populace->GetCitizens()) citizen->ClearPregnancy();
		}

		// 出生：预产期到了的母亲生孩子。
		Citizen* mother = nullptr;
		Citizen* apart = nullptr; // 和丈夫不住一起的母亲
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen->IsActive() || citizen->GetGender() != GENDER_FEMALE || !citizen->HasLivingSpouse() || !citizen->GetRoom()) continue;
			if (citizen->GetSpouse()->GetRoom() == citizen->GetRoom()) { if (!mother && !citizen->GetChildren().empty()) mother = citizen; }
			else if (!apart) apart = citizen;
		}
		if (!mother) {
			run.Note("no married mother living with her husband, birth not exercised");
			return;
		}
		vector<Citizen*> siblings = mother->GetChildren();
		Citizen* father = mother->GetSpouse();
		mother->SetPregnancyDue(today);
		if (apart) apart->SetPregnancyDue(today);
		const size_t before = world.populace->GetCitizens().size();
		DemographyReport report = Demography::Daily(*world.populace, *world.map, *world.society, now, nullptr, Quiet());
		Citizen* child = nullptr;
		Citizen* apartChild = nullptr;
		for (const DemographyReport::Birth& birth : report.births) {
			if (birth.mother == mother) child = birth.child;
			if (birth.mother == apart) apartChild = birth.child;
		}
		run.Check(child != nullptr && world.populace->GetCitizens().size() > before, "a mother due today gives birth");
		if (!child) return;
		run.Check(child->GetAge(now) == 0 && child->IsActive(), "the newborn is age 0 and active");
		run.Check(child->GetRoom() == mother->GetRoom() && Residents(mother->GetRoom()).size() >= 3,
			"the newborn lives in the parents' shared home");
		run.Check(child->GetHousehold() != nullptr && child->GetHousehold() == mother->GetHousehold(),
			"the newborn joins the parents' household");
		run.Check(find(mother->GetChildren().begin(), mother->GetChildren().end(), child) != mother->GetChildren().end() &&
			find(father->GetChildren().begin(), father->GetChildren().end(), child) != father->GetChildren().end(),
			"both parents list the newborn as a child");
		run.Check(HasKinType(mother, child, RELATIVE_CHILD) && HasKinType(child, mother, RELATIVE_PARENT) &&
			HasKinType(child, father, RELATIVE_PARENT), "kinship between the newborn and the parents is written");
		bool siblingsLinked = true;
		for (Citizen* sibling : siblings) siblingsLinked &= HasKinType(child, sibling, RELATIVE_SIBLING) && HasKinType(sibling, child, RELATIVE_SIBLING);
		run.Check(siblingsLinked, "the newborn and the existing children are siblings");
		run.Check(world.society->GetLedger().Balance(Holder::Of(child)) == 0, "the newborn's wallet starts at zero");
		run.Check(!mother->IsPregnant() && mother->GetLastBirth() == today, "the mother is no longer pregnant and remembers the birth day");
		if (apart) run.Check(apartChild && apartChild->GetRoom() == apart->GetRoom(), "parents living apart: the newborn lives with the mother");
		else run.Note("no married couple living apart, mother's-home rule not exercised");
	}

	void CheckPairing(TestWorld& world, const Time& now) {
		TestRun& run = TestRun::Get();
		Citizen* protectedSingle = nullptr;
		size_t singlesBefore = 0;
		vector<Citizen*> outsiders; // 临时设成不参与模拟的单身市民(剧情角色)，不该被配对
		for (Citizen* citizen : world.populace->GetCitizens()) {
		if (citizen->IsActive() && !citizen->HasLivingSpouse() && citizen->GetAge(now) >= kAdultAge) {
				singlesBefore++;
				if (!protectedSingle) protectedSingle = citizen;
				else if (singlesBefore % 4 == 0 && outsiders.size() < 20) outsiders.push_back(citizen);
			}
		}
		for (Citizen* citizen : outsiders) citizen->SetInSimulation(false);
		DemographyConfig config = Quiet();
		config.datingScale = 100.0; // 每个单身的人都去找对象
		// 搬家前各自的家里有几个活人，用来检查"原来独居的搬走后房子空出来"。
		DemographyReport report = Demography::Daily(*world.populace, *world.map, *world.society, now, protectedSingle, config);
		run.Metric("marriages on one forced day", static_cast<double>(report.marriages.size()), "");
		run.Check(!report.marriages.empty() || singlesBefore < 2, "forced dating chance marries some singles");
		size_t outsidersMarried = 0;
		for (Citizen* citizen : outsiders) {
			if (citizen->HasLivingSpouse()) outsidersMarried++;
			citizen->SetInSimulation(true);
		}
		run.Check(outsidersMarried == 0, "citizens outside the simulation are never paired",
			to_string(outsidersMarried) + " of " + to_string(outsiders.size()));
		size_t bad = 0, apart = 0;
		string firstBad;
		for (const auto& [a, b] : report.marriages) {
		const bool ok = a->GetGender() != b->GetGender() && a->GetAge(now) >= kAdultAge && b->GetAge(now) >= kAdultAge &&
				a->GetSpouse() == b && b->GetSpouse() == a && !HasKinType(a, b, RELATIVE_PARENT) && !HasKinType(a, b, RELATIVE_CHILD) &&
				!HasKinType(a, b, RELATIVE_SIBLING) && a != protectedSingle && b != protectedSingle;
			if (!ok) { bad++; if (firstBad.empty()) firstBad = a->GetName() + " & " + b->GetName(); }
			if ((a->GetRoom() || b->GetRoom()) && a->GetRoom() != b->GetRoom()) apart++;
		}
		run.Check(bad == 0, "new couples are adult, opposite-sex, unrelated, mutual spouses and never the controlled citizen", firstBad);
		run.Check(apart == 0, "a new couple lives in one home", to_string(apart));
		run.Check(!protectedSingle || !protectedSingle->HasLivingSpouse(), "the controlled citizen is never paired");
		size_t movesBad = 0;
		for (const DemographyReport::Move& move : report.moves) {
			if (move.citizen->GetRoom() != move.to) movesBad++;
			if (move.from && Residents(move.from).empty() && !move.from->GetHouseholds().empty()) movesBad++;
		}
		run.Check(movesBad == 0, "a mover ends up in the new home and an emptied old home becomes vacant", to_string(movesBad));
	}

	void CheckMoveOut(TestWorld& world) {
		TestRun& run = TestRun::Get();
		// 和别人同住的17岁孩子：把日期设成他18岁生日那天。
		Citizen* teen = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (!citizen->IsActive() || citizen->HasLivingSpouse() || !citizen->GetRoom()) continue;
			if (Residents(citizen->GetRoom()).size() < 2) continue;
			const Time birthday18(citizen->GetBirthYear() + kAdultAge, citizen->GetBirthMonth(), citizen->GetBirthDay(), 0, 1);
			if (citizen->GetAge(birthday18) == kAdultAge && citizen->GetAge(*world.player->GetTime()) < kAdultAge) { teen = citizen; break; }
		}
		if (!teen) {
			run.Note("no minor living with family, move-out not exercised");
			return;
		}
		const Time birthday18(teen->GetBirthYear() + kAdultAge, teen->GetBirthMonth(), teen->GetBirthDay(), 0, 1);
		Room* home = teen->GetRoom();
		vector<Citizen*> family = Residents(home);
		const bool vacancy = world.map->PickVacantResidence() != nullptr;
		// 先当他被操控：跳过。
		Demography::Daily(*world.populace, *world.map, *world.society, birthday18, teen, Quiet());
		run.Check(teen->GetRoom() == home, "the controlled citizen does not move out");
		DemographyReport report = Demography::Daily(*world.populace, *world.map, *world.society, birthday18, nullptr, Quiet());
		if (vacancy) {
			bool reported = false;
			for (const DemographyReport::Move& move : report.moves) reported |= move.citizen == teen && move.reason == DemographyReport::MoveReason::MoveOut;
			run.Check(teen->GetRoom() != home && teen->GetRoom() && teen->GetRoom()->IsResidence() && reported,
				"a citizen living with family moves to a vacant home on his 18th birthday");
			run.Check(Residents(teen->GetRoom()).size() == 1, "the new home was vacant");
			bool familyStays = true;
			for (Citizen* member : family) if (member != teen && member->IsActive()) familyStays &= member->GetRoom() == home;
			run.Check(familyStays, "the family stays in the old home");
			run.Check(!teen->IsPendingMoveOut(), "a successful move-out clears the pending flag");
		}
		else {
			run.Check(teen->GetRoom() == home && teen->IsPendingMoveOut(), "without a vacant home the move-out is retried later");
		}
		// 已经一个人住的人标了pendingMoveOut：清掉、不搬。
		Citizen* alone = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen->IsActive() && citizen->GetRoom() && Residents(citizen->GetRoom()).size() == 1) { alone = citizen; break; }
		}
		if (alone) {
			Room* aloneHome = alone->GetRoom();
			alone->SetPendingMoveOut(true);
			Demography::Daily(*world.populace, *world.map, *world.society, *world.player->GetTime(), nullptr, Quiet());
			run.Check(alone->GetRoom() == aloneHome && !alone->IsPendingMoveOut(), "someone already living alone does not move out");
		}
	}

	// 默认参数逐日跑：账本守恒、住户一致、事件写日志(同种子两遍比对)。
	void NaturalRun(TestWorld& world, const string& logPath) {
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
		WorldStepHooks hooks;
		string log;
		size_t born = 0, died = 0, married = 0, moved = 0;
		hooks.onDemography = [&](const DemographyReport& report) {
			const Time& now = *world.player->GetTime();
			const string day = to_string(now.GetYear()) + "-" + to_string(now.GetMonth()) + "-" + to_string(now.GetDay());
			for (const auto& death : report.deaths) log += day + " died " + death.citizen->GetName() + " " + to_string(death.age) + "\n";
			for (const auto& birth : report.births) log += day + " born " + birth.child->GetName() + " to " + birth.mother->GetName() + "\n";
			for (const auto& [a, b] : report.marriages) log += day + " married " + a->GetName() + " " + b->GetName() + "\n";
			for (const auto& move : report.moves) log += day + " moved " + move.citizen->GetName() + " -> " + (move.to ? move.to->GetAddress() : "") + "\n";
			born += report.births.size(); died += report.deaths.size(); married += report.marriages.size(); moved += report.moves.size();
		};
		const long long unscopedBefore = static_cast<long long>(RandomRegistry::UnscopedDraws());
		int badLedgerDays = 0;
		constexpr int kDays = 400;
		for (int day = 0; day < kDays; day++) {
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			WorldStep::Step(domains, world.player->CrossDay(), hooks);
			TickTestScripts(world, 86400.0);
			if (world.society->GetLedger().Total() != 0) badLedgerDays++;
		}
		run.Metric("natural run born", static_cast<double>(born), "");
		run.Metric("natural run died", static_cast<double>(died), "");
		run.Metric("natural run marriages", static_cast<double>(married), "");
		run.Metric("natural run moves", static_cast<double>(moved), "");
		run.Check(badLedgerDays == 0, "ledger total stays zero every day of the natural run", to_string(badLedgerDays));
		run.Check(born > 0 && died > 0 && married > 0, "births, deaths and marriages all happen within 400 days",
			to_string(born) + "/" + to_string(died) + "/" + to_string(married));
		const string residency = CheckResidency(world);
		run.Check(residency.empty(), "homes and households agree after the natural run", residency);
		run.Check(static_cast<long long>(RandomRegistry::UnscopedDraws()) == unscopedBefore, "the population step draws no unscoped random numbers");
		if (!logPath.empty()) {
			ofstream out(logPath, ios::binary);
			out << log;
		}
	}
}

void DemographySuiteBody(TestWorld& world, const TestOptions& options) {
	TestRun& run = TestRun::Get();
	const string residency = CheckResidency(world);
	run.Check(residency.empty(), "homes and households agree right after generation", residency);
	const Time now = *world.player->GetTime();
	CheckDeath(world, now);
	CheckBirth(world, now);
	CheckPairing(world, now);
	CheckMoveOut(world);
	CheckKilled(world, now);
	const string afterScenarios = CheckResidency(world);
	run.Check(afterScenarios.empty(), "homes and households agree after the forced scenarios", afterScenarios);
	run.Check(world.society->GetLedger().Total() == 0, "ledger total is zero after the forced scenarios");

	const string dir = EnvOr("CORETEST_DEMOGRAPHY_DIR", "");
	const string tag = EnvOr("CORETEST_DEMOGRAPHY_RUN", "a");
	NaturalRun(world, dir.empty() ? string() : dir + "/demography_seed" + to_string(options.childSeed) + "_" + tag + ".log");
}

void RunDemographySuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("demography", 0, options.selfCommand + " --suite demography");
	const TestOptions runOptions = options.OneSeedInQuick();
	const string dir = options.outDir + "/demography_logs";
	error_code ec;
	filesystem::remove_all(dir, ec);
	filesystem::create_directories(dir, ec);
	_putenv_s("CORETEST_DEMOGRAPHY_DIR", dir.c_str());
	_putenv_s("CORETEST_DEMOGRAPHY_RUN", "a");
	RunSuiteInChildren(runOptions, "demography", runOptions.EffectiveMapSize());
	if (!options.quick) {
		_putenv_s("CORETEST_DEMOGRAPHY_RUN", "b");
		// full档的第二遍只为了拿事件日志比较，检查和指标第一遍已经记过，不再导入。
		RunSuiteInChildren(runOptions, "demography", runOptions.EffectiveMapSize(), {}, false, "_b");
		for (unsigned long long seed : runOptions.EffectiveSeeds()) {
			const string a = ReadWholeFile(dir + "/demography_seed" + to_string(seed) + "_a.log");
			const string b = ReadWholeFile(dir + "/demography_seed" + to_string(seed) + "_b.log");
			run.Check(!a.empty() && a == b, "same seed gives a byte-identical population event log [seed " + to_string(seed) + "]",
				to_string(a.size()) + " vs " + to_string(b.size()) + " bytes");
		}
	}
}
