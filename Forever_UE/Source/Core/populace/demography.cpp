#include "populace/demography.h"

#include "common/random.h"
#include "common/utility.h"

#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "map/zone.h"
#include "player/asset.h"
#include "populace/citizen.h"
#include "populace/household.h"
#include "populace/kinship.h"
#include "populace/populace.h"
#include "society/job.h"
#include "society/ledger.h"
#include "society/organization.h"
#include "society/society.h"

#include <algorithm>
#include <unordered_set>


using namespace std;

namespace {
	constexpr int kChanceSteps = 1 << 30;

	// 按概率p抽一次(p<=0不抽直接false)。
	bool Chance(double p) {
		if (p <= 0.0) return false;
		return static_cast<double>(GetRandom(kChanceSteps)) / kChanceSteps < p;
	}

	Time DateOf(const Time& now) { return Time(now.GetYear(), now.GetMonth(), now.GetDay()); }

	bool IsBirthday(const Citizen* citizen, const Time& now) {
		return citizen->GetBirthMonth() == now.GetMonth() && citizen->GetBirthDay() == now.GetDay();
	}

	// 家里除了自己还有没有活着的人。
	bool LivesWithOthers(const Citizen* citizen) {
		const Room* home = citizen->GetRoom();
		if (!home) return false;
		for (const Household* household : home->GetHouseholds()) {
			for (const Citizen* member : household->GetMembers()) {
				if (member && member != citizen && member->IsActive()) return true;
			}
		}
		return false;
	}

	// 成年搬出时家里的成年人给一笔安家钱(2026-12-12)：每个成年人(不含搬出的人)给 本人财富(余额+存款+国债)的一半 ÷ (户里未成年人数+1，
	// +1是搬出的这个刚成年的孩子)。从活期付，不够先取存款，国债不动，所以最多给到活期+存款；财富<=0的不给。之后孩子自己结算收支。
	void GiveMoveOutFunds(Society& society, Citizen* leaver, const Time& now, int adultAge) {
		Household* household = leaver->GetHousehold();
		if (!household) return;
		vector<Citizen*> adults;
		int minors = 1;
		for (Citizen* member : household->GetMembers()) {
			if (!member || member == leaver || !member->IsActive()) continue;
			if (member->GetAge(now) < adultAge) minors++;
			else adults.push_back(member);
		}
		for (Citizen* adult : adults) {
			int64_t amount = society.WealthOf(adult) / 2 / minors;
			amount = min(amount, society.SpendableOf(adult)); // 只给手上拿得出的，不为安家钱欠债
			society.Pay(Holder::Of(adult), Holder::Of(leaver), amount, Flow::MOVE_OUT_FUNDS);
		}
	}

	// 把资产从死者的列表挪到继承人的列表(heir为空=只从死者那里摘掉)。
	void MoveAsset(Citizen* from, Citizen* heir, Asset* asset) {
		from->RemoveAsset(asset);
		if (heir) heir->AddAsset(asset);
	}
}

namespace {
	// 过户本身：不看这个人现在是死是活(被打死的人到这里时已经标成死亡了)。规则见Demography::Bequeath的声明。
	vector<Citizen*> TransferEstate(Map& map, Society& society, Citizen* citizen);

	// 岗位让出来，怀孕和待搬出标记清掉(自然死亡和被打死共用)。
	void ReleaseTies(Citizen* citizen) {
		if (Job* job = citizen->GetJob()) {
			job->SetOccupant(nullptr);
			citizen->SetJob(nullptr);
		}
		citizen->ClearPregnancy();
		citizen->SetPendingMoveOut(false);
	}
}

vector<Citizen*> Demography::Bequeath(Map& map, Society& society, Citizen* citizen) {
	if (!citizen || !citizen->IsActive()) return {};
	return TransferEstate(map, society, citizen);
}

namespace {
vector<Citizen*> TransferEstate(Map& map, Society& society, Citizen* citizen) {
	vector<Citizen*> heirs;

	// 继承人：在世配偶；没有就在世的子女(按出生顺序)。
	if (citizen->HasLivingSpouse()) heirs.push_back(citizen->GetSpouse());
	else {
		for (Citizen* child : citizen->GetChildren()) {
			if (child && child->IsActive()) heirs.push_back(child);
		}
	}
	Citizen* firstHeir = heirs.empty() ? nullptr : heirs.front();

	// 遗产原样过户，不变卖(变卖股票要公司按市价掏钱，市价可以是净资产的十几倍，大股东一死公司就倒闭)：现金、存款、国债、
	// 股票各自平分给继承人，除不尽的零头给第一个。没有继承人：现金归政府，存款和国债政府不用再还，股票变回公司的库存股。
	// 欠款不由继承人背，由城市外核销。
	Ledger& ledger = society.GetLedger();
	const int64_t heirCount = static_cast<int64_t>(heirs.size());
	for (Organization* organization : society.GetOrganizations()) {
		const int64_t shares = organization->SharesOf(citizen);
		if (shares <= 0) continue;
		organization->AdjustShares(citizen, -shares);
		for (size_t i = 0; i < heirs.size(); i++) {
			organization->AdjustShares(heirs[i], shares / heirCount + (i == 0 ? shares % heirCount : 0));
		}
	}
	society.GetTreasury().Inherit(citizen, heirs);
	int64_t balance = ledger.Balance(Holder::Of(citizen));
	if (balance < 0) ledger.Transfer(Holder::Outside(), Holder::Of(citizen), -balance, Flow::DEBT_WRITE_OFF);
	else if (balance > 0) {
		if (heirs.empty()) ledger.Transfer(Holder::Of(citizen), Holder::Government(), balance, Flow::INHERIT);
		else {
			const int64_t share = balance / static_cast<int64_t>(heirs.size());
			const int64_t remainder = balance - share * static_cast<int64_t>(heirs.size());
			for (size_t i = 0; i < heirs.size(); i++) {
				ledger.Transfer(Holder::Of(citizen), Holder::Of(heirs[i]), share + (i == 0 ? remainder : 0), Flow::INHERIT);
			}
		}
	}

	// 名下的不动产和载具：给第一个继承人；没有继承人不动产清空所有者，载具留着不动(没人会开它)。
	const vector<Asset*> assets = citizen->GetAssets();
	for (Asset* asset : assets) {
		if (EstateAsset* estate = dynamic_cast<EstateAsset*>(asset)) {
			switch (estate->GetLevel()) {
			case EstateAsset::Level::Zone: if (estate->GetZone()) estate->GetZone()->SetOwner(firstHeir); break;
			case EstateAsset::Level::Building: if (estate->GetBuilding()) estate->GetBuilding()->SetOwner(firstHeir); break;
			case EstateAsset::Level::Room: if (estate->GetRoom()) estate->GetRoom()->SetOwner(firstHeir); break;
			}
			estate->SetOwner(firstHeir);
			MoveAsset(citizen, firstHeir, estate);
		}
		else if (VehicleAsset* vehicle = dynamic_cast<VehicleAsset*>(asset)) {
			if (!firstHeir) continue;
			vehicle->SetOwnerCitizen(firstHeir);
			MoveAsset(citizen, firstHeir, vehicle);
		}
	}
	// 没挂在资产列表上的归属(保险起见，同离城扫一遍)。
	for (const auto& [name, building] : map.GetBuildings()) {
		if (!building) continue;
		if (building->GetOwner() == citizen) building->SetOwner(firstHeir);
		for (Room* room : building->GetRooms()) {
			if (room && room->GetOwner() == citizen) room->SetOwner(firstHeir);
		}
	}
	for (const auto& [name, zone] : map.GetZones()) {
		if (zone && zone->GetOwner() == citizen) zone->SetOwner(firstHeir);
	}
	return heirs;
}
}

vector<Citizen*> Demography::Kill(Map& map, Society& society, Citizen* citizen) {
	if (!citizen || !citizen->IsActive()) return {};
	vector<Citizen*> heirs = TransferEstate(map, society, citizen);
	ReleaseTies(citizen);
	citizen->Die();
	// 移出住户：独居的人死了房子就空出来。家(GetRoom)留着当记录。
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
	return heirs;
}

vector<Citizen*> Demography::SettleKilled(Map& map, Society& society, Citizen* citizen) {
	// 只管"已经死了、人还算在城里"的：没死的走Kill，离城/被移除的当时就结算过了。
	if (!citizen || !citizen->IsDead() || citizen->IsDeparted() || citizen->IsRemoved()) return {};
	// 剧情角色只由脚本安排，不结算(同自然死亡、配对等对他们的处理)。
	if (!citizen->IsInSimulation()) return {};
	vector<Citizen*> heirs = TransferEstate(map, society, citizen);
	ReleaseTies(citizen);
	if (Room* home = citizen->GetRoom()) home->RemoveResident(citizen);
	return heirs;
}

void Demography::Revive(Map& map, Citizen* citizen, float health) {
	if (!citizen || !citizen->IsDead()) return;
	CORE_RANDOM_SCOPE("core.populace");
	citizen->Revive(health);
	if (citizen->IsDeparted() || citizen->IsRemoved()) return;

	// 死的这段时间配偶已经再婚(配对时不会去动死者的指针)：他这边的婚姻也结束，不然会被当成有配偶，也会被算成那一户的亲属。
	if (Citizen* spouse = citizen->GetSpouse(); spouse && spouse->GetSpouse() != citizen) citizen->SetSpouse(nullptr);

	// 被结算过的人：家(GetRoom)留着当记录，但已经不在任何户里。没结算过的(剧情角色)还在原来的户里，不用动。
	Room* home = citizen->GetRoom();
	if (!home || citizen->GetHousehold()) return;
	Room* target = home;
	bool family = false;
	for (const Household* household : home->GetHouseholds()) {
		if (household->IsRelatedTo(citizen)) {
			family = true;
			break;
		}
	}
	// 原来的家被别人住了：找一间空房；没有空房就回原来的家合住(AddResident给他另起一户)。
	if (!family && !home->GetHouseholds().empty()) {
		if (Room* vacant = map.PickVacantResidence()) target = vacant;
	}
	map.SettleCitizen(citizen, target);
	citizen->SetCurrentRoom(nullptr); // SettleCitizen顺手把人放进了家里；复活后人在哪由npc_teleport决定
}

DemographyReport Demography::Daily(Populace& populace, Map& map, Society& society, const Time& now,
	const Citizen* controlled, const DemographyConfig& config) {
	CORE_RANDOM_SCOPE("core.populace");
	DemographyReport report;
	const Time today = DateOf(now);
	// 出生会往citizens末尾追加，按开始时的人数遍历(新生儿当天不参与后面的步骤)。
	const vector<Citizen*>& citizens = populace.GetCitizens();
	const size_t count = citizens.size();

	// 1. 自然死亡：每天概率(年龄-60)×0.00001。
	for (size_t i = 0; i < count; i++) {
		Citizen* citizen = citizens[i];
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation() || citizen == controlled) continue;
		const int age = citizen->GetAge(now);
		if (age < config.deathStartAge) continue;
		if (!Chance((age - config.deathStartAge) * config.deathRatePerYear)) continue;
		DemographyReport::Death death;
		death.citizen = citizen;
		death.age = age;
		death.heirs = Kill(map, society, citizen);
		report.deaths.push_back(death);
	}

	// 2. 出生：怀孕到预产期的母亲生下孩子。孩子住父母共同的家，父母不住一起(开局遗留)就住母亲家。
	for (size_t i = 0; i < count; i++) {
		Citizen* mother = citizens[i];
		if (!mother || !mother->IsActive() || !mother->IsPregnant()) continue;
		if (today < DateOf(mother->GetPregnancyDue())) continue;
		Citizen* father = mother->GetSpouse();
		mother->ClearPregnancy();
		mother->SetLastBirth(today);
		Citizen* child = populace.SpawnNewborn(father ? father : mother, today);
		if (!child) continue; // 只有取名mod返回空串时为空(撞名重试用完会直接抛异常退出本局，不会走到这里)
		child->SetInSimulation(true); // 账户第一次有进账时才建，开局余额就是0

		// 亲属：父母各自记子女，和父母、已有的兄弟姐妹互相写亲属关系。必须在入住之前：入住是按亲属关系归户的(Room::AddResident)，
		// 先入住的话孩子这时和谁都没有关系，会自成一户。
		vector<Citizen*> siblings;
		for (Citizen* sibling : mother->GetChildren()) if (sibling) siblings.push_back(sibling);
		if (father) {
			for (Citizen* sibling : father->GetChildren()) {
				if (sibling && find(siblings.begin(), siblings.end(), sibling) == siblings.end()) siblings.push_back(sibling);
			}
		}
		const int year = today.GetYear();
		mother->AddChild(child);
		LinkKin(mother, child, RELATIVE_CHILD, RELATIVE_PARENT, year);
		if (father) {
			father->AddChild(child);
			LinkKin(father, child, RELATIVE_CHILD, RELATIVE_PARENT, year);
		}
		for (Citizen* sibling : siblings) LinkKin(sibling, child, RELATIVE_SIBLING, RELATIVE_SIBLING, year);

		// 入住：并入父母那一户。
		Room* home = mother->GetRoom();
		if (father && father->IsActive() && father->GetRoom() && father->GetRoom() == mother->GetRoom()) home = father->GetRoom();
		if (home) map.SettleCitizen(child, home);

		DemographyReport::Birth birth;
		birth.child = child;
		birth.mother = mother;
		birth.father = father;
		report.births.push_back(birth);
	}

	// 3. 怀孕：育龄、配偶在世、距上次生育满一年的女性。
	for (size_t i = 0; i < count; i++) {
		Citizen* woman = citizens[i];
		if (!woman || !woman->IsActive() || !woman->IsInSimulation() || woman->GetGender() != GENDER_FEMALE || woman->IsPregnant()) continue;
		if (!woman->HasLivingSpouse()) continue;
		const int age = woman->GetAge(now);
		if (age < config.fertileMinAge || age > config.fertileMaxAge) continue;
		if (woman->GetLastBirth().IsValid()) {
			Time ready = DateOf(woman->GetLastBirth());
			ready.AddDays(config.birthSpacingDays);
			if (today < ready) continue;
		}
		if (!Chance(config.pregnancyChancePerDay)) continue;
		Time due = today;
		due.AddDays(config.pregnancyDays);
		woman->SetPregnancyDue(due);
	}

	// 4. 配对：成年单身(没有在世配偶)的人按年龄概率找对象，配上就结婚，随机一方搬到另一方家里。
	vector<Citizen*> singles;
	for (size_t i = 0; i < count; i++) {
		Citizen* citizen = citizens[i];
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation() || citizen == controlled) continue;
		if (citizen->HasLivingSpouse() || citizen->GetAge(now) < config.adultAge) continue;
		singles.push_back(citizen);
	}
	unordered_set<const Citizen*> pairedToday;
	// 搬家：把mover(和他同住的未成年子女)搬到target，记进报告。
	auto relocate = [&](Citizen* mover, Room* target, DemographyReport::MoveReason reason) {
		Room* from = mover->GetRoom();
		if (!target || from == target) return;
		vector<Citizen*> minors;
		if (from) {
			for (Citizen* child : mover->GetChildren()) {
				if (child && child->IsActive() && child->GetRoom() == from && child->GetAge(now) < config.adultAge &&
					child != controlled) minors.push_back(child);
			}
		}
		map.MoveCitizen(mover, target);
		mover->SetPendingMoveOut(false);
		report.moves.push_back({ mover, from, target, reason });
		for (Citizen* child : minors) {
			map.MoveCitizen(child, target);
			report.moves.push_back({ child, from, target, reason });
		}
	};
	for (Citizen* citizen : singles) {
		if (pairedToday.count(citizen)) continue;
		if (!Chance(DatingHazardForAge(citizen->GetAge(now)) * config.datingScale)) continue;
		Citizen* partner = nullptr;
		for (int attempt = 0; attempt < config.pairingAttempts && !singles.empty(); attempt++) {
			Citizen* candidate = singles[GetRandom(static_cast<int>(singles.size()))];
			if (candidate == citizen || pairedToday.count(candidate)) continue;
			if (candidate->GetGender() == citizen->GetGender()) continue;
			if (IsCloseRelative(citizen, candidate)) continue;
			partner = candidate;
			break;
		}
		if (!partner) continue;
		pairedToday.insert(citizen);
		pairedToday.insert(partner);
		citizen->SetSpouse(partner);
		partner->SetSpouse(citizen);
		LinkKin(citizen, partner, RELATIVE_SPOUSE, RELATIVE_SPOUSE, today.GetYear());
		report.marriages.push_back({ citizen, partner });

		Room* homeA = citizen->GetRoom();
		Room* homeB = partner->GetRoom();
		if (homeA && homeB) {
			if (homeA == homeB) continue;
			if (GetRandom(2) == 0) relocate(citizen, homeB, DemographyReport::MoveReason::Marriage);
			else relocate(partner, homeA, DemographyReport::MoveReason::Marriage);
		}
		else if (homeA) relocate(partner, homeA, DemographyReport::MoveReason::Marriage);
		else if (homeB) relocate(citizen, homeB, DemographyReport::MoveReason::Marriage);
		else if (Room* vacant = map.PickVacantResidence()) {
			relocate(citizen, vacant, DemographyReport::MoveReason::Marriage);
			relocate(partner, vacant, DemographyReport::MoveReason::Marriage);
		}
	}

	// 5. 成年搬出：满18岁那天(或之前没找到空房、标了pendingMoveOut的)家里还有别人，就搬到随机一间空房。
	for (size_t i = 0; i < count; i++) {
		Citizen* citizen = citizens[i];
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation() || citizen == controlled) continue;
		const bool turnsAdult = citizen->GetAge(now) == config.adultAge && IsBirthday(citizen, now);
		if (!turnsAdult && !citizen->IsPendingMoveOut()) continue;
		// 已经结婚(和配偶住)、或者本来就一个人住：不用搬。
		if (citizen->HasLivingSpouse() || !LivesWithOthers(citizen)) {
			citizen->SetPendingMoveOut(false);
			continue;
		}
		Room* vacant = map.PickVacantResidence();
		if (!vacant) {
			citizen->SetPendingMoveOut(true);
			continue;
		}
		Room* from = citizen->GetRoom();
		GiveMoveOutFunds(society, citizen, now, config.adultAge); // 搬走前，户还是原来那户
		map.MoveCitizen(citizen, vacant);
		citizen->SetPendingMoveOut(false);
		report.moves.push_back({ citizen, from, vacant, DemographyReport::MoveReason::MoveOut });
	}
	return report;
}
