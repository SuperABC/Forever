#include "polit/polit.h"

#include "common/error.h"

#include "common/random.h"
#include "common/registry.h"
#include "map/map.h"
#include "map/room.h"
#include "populace/populace.h"
#include "populace/citizen.h"
#include "society/society.h"

#include <algorithm>
#include <unordered_set>
#include "populace/household.h"
#include "society/emigration.h"
#include "polit/agenda.h"
#include <cmath>
#include "common/utility.h"
#include <cstdio>
#include "polit/party_factory.h"
#include "common/save.h"
#include <memory>
#include <unordered_map>


using namespace std;

namespace {
	constexpr int kMeetingRoomAttempts = 4; // 会议室和别的党重叠时最多重选几次，全部重叠就当没有会议室
}

Polit::Polit() : factory(Registry::Get().GetPartyFactory()) {
	powers.RegisterDefaults();
}

Polit::~Polit() {
	for (Party* party : parties) delete party;
	parties.clear();
}

void Polit::Bind(Map& mapRef, Populace& populaceRef, Society& societyRef) {
	map = &mapRef;
	populace = &populaceRef;
	society = &societyRef;
	society->BindPolicy(&policy);
	// 读档后恢复会议室指针。
	for (Party* party : parties) {
		party->meetingRoom = party->meetingAddress.empty() ? nullptr : map->LocateRoom(party->meetingAddress);
	}
}

Party* Polit::FindParty(const string& id) const {
	for (Party* party : parties) {
		if (party->GetId() == id) return party;
	}
	return nullptr;
}

Party* Polit::GetRulingParty() const {
	for (Party* party : parties) {
		if (party->ruling) return party;
	}
	return nullptr;
}

void Polit::Init(RequestHandle& request, const Time& now) {
	CORE_RANDOM_SCOPE("core.polit");
	if (!populace || !map) return;

	vector<string> ids = factory.GetRegisteredIds();
	PolitLog(now, "init", "parties=" + to_string(ids.size()));

	// 候选党员池：在城成年人(党员互斥：一个人最多入一个党)。
	vector<Citizen*> pool;
	for (Citizen* citizen : populace->GetCitizens()) {
		if (citizen && citizen->IsActive() && citizen->IsInSimulation() && citizen->GetAge(now) >= policy.adultAge) pool.push_back(citizen);
	}

	unordered_set<const Room*> usedRooms;
	for (const string& id : ids) {
		PartyMod* mod = factory.CreateParty(id);
		if (!mod) continue;
		Party* party = new Party(&factory, mod, id);
		parties.push_back(party);

		// 按人数无放回随机抽(部分Fisher-Yates)，池不够就抽到没人。
		int want = max(0, mod->memberCount);
		int taken = 0;
		while (taken < want && !pool.empty()) {
			size_t pick = static_cast<size_t>(GetRandom(static_cast<int>(pool.size())));
			party->members.push_back(pool[pick]);
			pool[pick] = pool.back();
			pool.pop_back();
			taken++;
		}
		string names;
		for (Citizen* member : party->members) names += (names.empty() ? "" : ",") + member->GetName();
		PolitLog(now, "party", "id=" + id + " name=" + party->GetName() + " wanted=" + to_string(want) +
			" members=" + to_string(party->members.size()) + " list=" + names);

		// 会议室：mod自己挑(post随机房间)，Core校验有效且没被前面的党占用，最多重试4次。
		for (int attempt = 1; attempt <= kMeetingRoomAttempts; attempt++) {
			{
				RandomScope scope(RandomRegistry::GetInstanceStream(mod));
				MOD_CALL(mod, mod->ChooseMeetingRoom(&request));
			}
			string address = mod->meetingAddress;
			if (address.empty()) {
				PolitLog(now, "meeting_room", "party=" + id + " attempt=" + to_string(attempt) + " address= result=none");
				break; // mod不想要会议室，不用重试
			}
			Room* room = map->LocateRoom(address);
			string result;
			if (!room) result = "invalid";
			else if (usedRooms.count(room)) result = "overlap";
			else result = "ok";
			PolitLog(now, "meeting_room", "party=" + id + " attempt=" + to_string(attempt) + " address=" + address +
				" result=" + result);
			if (result == "ok") {
				party->meetingAddress = address;
				party->meetingRoom = room;
				usedRooms.insert(room);
				break;
			}
		}
		if (party->meetingAddress.empty()) PolitLog(now, "meeting_room", "party=" + id + " final=none");
	}
}

namespace {
	// 党员不在场的原因：离城departed、被剧情移除removed、其余(死亡)dead。
	std::string GoneReason(const Citizen* member) {
		if (member && member->IsDeparted()) return "departed";
		if (member && member->IsRemoved()) return "removed";
		return "dead";
	}
}

void Polit::RemoveGoneMembers(Party& party, const Time& now) {
	vector<Citizen*> kept;
	for (Citizen* member : party.members) {
		if (member && member->IsActive()) {
			kept.push_back(member);
			continue;
		}
		PolitLog(now, "member_removed", "party=" + party.GetId() + " citizen=" + (member ? member->GetName() : string("?")) +
			" reason=" + GoneReason(member));
		if (party.leader == member) {
			party.leader = nullptr;
			PolitLog(now, "leader_cleared", "party=" + party.GetId());
			PushLeaderNotice(party, member, false, GoneReason(member), nullptr, now);
		}
		party.powers.erase(remove_if(party.powers.begin(), party.powers.end(),
			[member](const pair<string, Citizen*>& entry) { return entry.second == member; }), party.powers.end());
	}
	party.members.swap(kept);
}

void Polit::Step(const Time& now) {
	CORE_RANDOM_SCOPE("core.polit");
	int monthKey = MonthKeyOf(now);
	if (lastMonthKey == 0) {
		lastMonthKey = monthKey; // 开局第一次只记录：第一次选举在进入下个月时
	}
	else if (monthKey != lastMonthKey) {
		lastMonthKey = monthKey;
		HoldElection(now);
	}

	for (Party* party : parties) {
		RemoveGoneMembers(*party, now);
		UpdateCongress(*party, now);
	}
}

vector<MeetingNotice> Polit::ConsumeMeetingNotices() {
	vector<MeetingNotice> out;
	out.swap(notices);
	return out;
}

vector<LeaderNotice> Polit::ConsumeLeaderNotices() {
	vector<LeaderNotice> out;
	out.swap(leaderNotices);
	return out;
}

void Polit::AssignPowers(Party& party, const Time& now) {
	party.powers.clear();
	PartyMod* mod = party.GetMod();
	if (!mod) return;

	PartyContext context;
	context.leader = party.leader ? party.leader->GetName() : string();
	for (Citizen* member : party.members) context.members.push_back(member->GetName());
	for (const PowerDef& def : powers.All()) context.powers.push_back({ def.id, def.name, def.policy });

	{
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		MOD_CALL(mod, mod->AssignPowers(context));
	}

	// 复制mod的输出并校验：姓名必须是党员，权力id必须已注册，重复的(权力,人)忽略。
	vector<PowerAssignment> assignments = mod->assignments;
	for (const PowerAssignment& assignment : assignments) {
		Citizen* holder = nullptr;
		for (Citizen* member : party.members) {
			if (member->GetName() == assignment.member) {
				holder = member;
				break;
			}
		}
		if (!holder || !powers.Find(assignment.power)) {
			PolitLog(now, "power_rejected", "party=" + party.GetId() + " member=" + assignment.member + " power=" + assignment.power +
				" reason=" + (holder ? "unknown_power" : "not_member"));
			continue;
		}
		bool duplicate = false;
		for (const auto& entry : party.powers) {
			if (entry.first == assignment.power && entry.second == holder) duplicate = true;
		}
		if (duplicate) continue;
		party.powers.push_back({ assignment.power, holder });
		PolitLog(now, "power", "party=" + party.GetId() + " power=" + assignment.power + " holder=" + holder->GetName());
	}
}

vector<string> Polit::PowersOf(const Citizen* citizen) const {
	vector<string> result;
	Party* ruling = GetRulingParty();
	if (!ruling) return result;
	for (const auto& entry : ruling->powers) {
		if (entry.second == citizen) result.push_back(entry.first);
	}
	return result;
}

vector<Citizen*> Polit::HoldersOf(const string& powerId) const {
	vector<Citizen*> result;
	Party* ruling = GetRulingParty();
	if (!ruling) return result;
	for (const auto& entry : ruling->powers) {
		if (entry.first == powerId) result.push_back(entry.second);
	}
	return result;
}


// 月初选举(Step发现进入新月份时)：全体在城成年人按"各党提议 + 自己的身份"投票，胜者成为这个月的执政党。设计见polit.md"选举"一节。






// ---- 投票模型参数 ----
// 每条提议先换算成相对当前值的比例r并夹到[RATIO_MIN, RATIO_MAX]；选民对一项政策的利益权重w按身份算：
//   税类    w = -(TAX_BASE + TAX_WEALTH*pct)                         越富越反对加税
//   福利类  w = (1-pct) * (BENEFIT_OTHER + (1-BENEFIT_OTHER)*受益)    越穷越支持，本项受益人(退休/失业/户里有未成年)更支持
//   移民    w = (pct-0.5)*2                                          富人欢迎，穷人排斥
// 效用 u = Σ w*(r-1)，支持度 S = exp(VOTE_K*u) * (当前执政党 ? 1/(1+FATIGUE*连任期数) : 1)，每人投S最大的党。
// pct=该市民净资产在全体选民里的百分位(0最穷~1最富)。
#define POLIT_RATIO_MIN 0.9
#define POLIT_RATIO_MAX 1.1
#define POLIT_TAX_BASE 0.1
#define POLIT_TAX_WEALTH 0.3
#define POLIT_BENEFIT_OTHER 0.5
#define POLIT_VOTE_K 4.0
#define POLIT_FATIGUE 0.1

namespace {
	struct Voter {
		Citizen* citizen = nullptr;
		double pct = 0.5;
		bool retired = false;
		bool unemployed = false;
		bool hasMinor = false;
	};

	// 福利类政策对这个选民是否"受益人"。
	bool Beneficiary(const string& policyId, const Voter& voter) {
		if (policyId == PolicyId::kRetirementPension) return voter.retired;
		if (policyId == PolicyId::kUnemploymentBenefit) return voter.unemployed;
		if (policyId == PolicyId::kMinorAllowance) return voter.hasMinor;
		return false;
	}

	double Weight(const PolicyDef& def, const Voter& voter) {
		switch (def.kind) {
		case PolicyDef::TAX:
			return -(POLIT_TAX_BASE + POLIT_TAX_WEALTH * voter.pct);
		case PolicyDef::BENEFIT:
			return (1.0 - voter.pct) * (POLIT_BENEFIT_OTHER + (1.0 - POLIT_BENEFIT_OTHER) * (Beneficiary(def.id, voter) ? 1.0 : 0.0));
		case PolicyDef::IMMIGRATION:
			return (voter.pct - 0.5) * 2.0;
		}
		return 0.0;
	}
}

vector<double> Polit::ComputeRatios(Party& party, const Time& now) {
	const vector<PolicyDef>& defs = PolicyCatalog::All();
	vector<PolicyValue> current;
	for (const PolicyDef& def : defs) current.push_back({ def.id, def.get(policy) });

	PartyMod* mod = party.GetMod();
	if (mod) {
		RandomScope scope(RandomRegistry::GetInstanceStream(mod));
		MOD_CALL(mod, mod->Propose(current));
	}
	vector<PolicyTarget> targets = mod ? mod->targets : vector<PolicyTarget>();

	vector<double> ratios(defs.size(), 1.0);
	for (const PolicyTarget& target : targets) {
		size_t index = defs.size();
		for (size_t i = 0; i < defs.size(); i++) {
			if (defs[i].id == target.policy) index = i;
		}
		if (index == defs.size()) {
			PolitLog(now, "proposal_rejected", "party=" + party.GetId() + " policy=" + target.policy + " reason=unknown_policy");
			continue;
		}
		double base = current[index].value;
		double ratio = base > 0.0 ? target.target / base : 1.0;
		double clamped = max(POLIT_RATIO_MIN, min(POLIT_RATIO_MAX, ratio));
		ratios[index] = clamped;
		PolitLog(now, "proposal", "party=" + party.GetId() + " policy=" + target.policy + " current=" + PolitNum(base) +
			" target=" + PolitNum(target.target) + " ratio=" + PolitNum(ratio) + " clamped=" + PolitNum(clamped));
	}
	return ratios;
}

void Polit::ApplyRatios(const vector<double>& ratios, const Time& now) {
	const vector<PolicyDef>& defs = PolicyCatalog::All();
	for (size_t i = 0; i < defs.size(); i++) {
		const PolicyDef& def = defs[i];
		double oldValue = def.get(policy);
		double wanted = oldValue * ratios[i];
		double applied = PolicyCatalog::Apply(policy, def, wanted);
		string limit = "none";
		if (wanted < def.minValue - 1e-9) limit = "min";
		else if (wanted > def.maxValue + 1e-9) limit = "max";
		PolitLog(now, "policy", "id=" + def.id + " old=" + PolitNum(oldValue) + " ratio=" + PolitNum(ratios[i]) +
			" new=" + PolitNum(applied) + " limit=" + limit);
	}
}

void Polit::HoldElection(const Time& now) {
	CORE_RANDOM_SCOPE("core.polit");
	lastElection = ElectionSummary();
	lastElection.monthKey = MonthKeyOf(now);
	if (parties.empty() || !populace || !society) {
		PolitLog(now, "election", "skipped reason=no_parties");
		return;
	}
	for (const Party* party : parties) lastElection.partyIds.push_back(party->GetId());
	lastElection.votes.assign(parties.size(), 0);

	// 选民：在城成年人；按净资产排名算百分位。
	vector<Voter> voters;
	for (Citizen* citizen : populace->GetCitizens()) {
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation() || citizen->GetAge(now) < policy.adultAge) continue;
		Voter voter;
		voter.citizen = citizen;
		int age = citizen->GetAge(now);
		voter.retired = age >= policy.retirementAge;
		voter.unemployed = !voter.retired && !citizen->GetJob();
		if (citizen->GetHousehold()) {
			for (const Citizen* member : citizen->GetHousehold()->GetMembers()) {
				if (member && member->IsActive() && member->GetAge(now) < policy.adultAge) voter.hasMinor = true;
			}
		}
		voters.push_back(voter);
	}
	lastElection.voters = static_cast<int>(voters.size());
	PolitLog(now, "election", "begin voters=" + to_string(voters.size()) + " parties=" + to_string(parties.size()));
	if (voters.empty()) {
		PolitLog(now, "election", "skipped reason=no_voters");
		return;
	}

	vector<pair<int64_t, size_t>> ranking;
	for (size_t i = 0; i < voters.size(); i++) ranking.push_back({ Emigration::NetWorth(*society, voters[i].citizen), i });
	stable_sort(ranking.begin(), ranking.end(), [](const pair<int64_t, size_t>& a, const pair<int64_t, size_t>& b) { return a.first < b.first; });
	for (size_t rank = 0; rank < ranking.size(); rank++) {
		voters[ranking[rank].second].pct = ranking.size() > 1 ? static_cast<double>(rank) / (ranking.size() - 1) : 0.5;
	}

	// 各党的提议比例。
	const vector<PolicyDef>& defs = PolicyCatalog::All();
	vector<vector<double>> ratios;
	for (Party* party : parties) ratios.push_back(ComputeRatios(*party, now));

	// 投票。
	for (const Voter& voter : voters) {
		vector<double> support(parties.size(), 0.0);
		for (size_t p = 0; p < parties.size(); p++) {
			double utility = 0.0;
			for (size_t i = 0; i < defs.size(); i++) {
				double delta = ratios[p][i] - 1.0;
				if (delta != 0.0) utility += Weight(defs[i], voter) * delta;
			}
			double s = exp(POLIT_VOTE_K * utility);
			if (parties[p]->ruling) s /= (1.0 + POLIT_FATIGUE * parties[p]->terms);
			support[p] = s;
		}
		double best = *max_element(support.begin(), support.end());
		vector<size_t> top;
		for (size_t p = 0; p < parties.size(); p++) {
			if (support[p] >= best - 1e-12) top.push_back(p);
		}
		size_t choice = top.size() == 1 ? top[0] : top[static_cast<size_t>(GetRandom(static_cast<int>(top.size())))];
		lastElection.votes[choice]++;
	}

	int mostVotes = *max_element(lastElection.votes.begin(), lastElection.votes.end());
	vector<size_t> leaders;
	for (size_t p = 0; p < parties.size(); p++) {
		PolitLog(now, "votes", "party=" + parties[p]->GetId() + " count=" + to_string(lastElection.votes[p]) +
			" ruling=" + (parties[p]->ruling ? "1" : "0") + " terms=" + to_string(parties[p]->terms));
		if (lastElection.votes[p] == mostVotes) leaders.push_back(p);
	}
	lastElection.tied = leaders.size() > 1;
	size_t winnerIndex = leaders.size() == 1 ? leaders[0] : leaders[static_cast<size_t>(GetRandom(static_cast<int>(leaders.size())))];
	lastElection.winner = static_cast<int>(winnerIndex);
	Party* winner = parties[winnerIndex];

	// 执政党更替：连任则期数+1，否则新党期数=1、旧执政党清空权力。
	for (Party* party : parties) {
		if (party != winner && party->ruling) {
			party->ruling = false;
			party->terms = 0;
			party->powers.clear();
			PolitLog(now, "ruling_lost", "party=" + party->GetId());
		}
	}
	winner->terms = winner->ruling ? winner->terms + 1 : 1;
	winner->ruling = true;
	PolitLog(now, "election", "winner=" + winner->GetId() + " votes=" + to_string(mostVotes) + " tied=" + (lastElection.tied ? "1" : "0") +
		" terms=" + to_string(winner->terms));

	ApplyRatios(ratios[winnerIndex], now);
	AssignPowers(*winner, now);
}


// 党代会：每月由党派mod给出日程，开始/结束时通知党员，结束时统计到场者并投票选党首。没有会议室的党线上召开。
// 设计见polit.md"党代会"一节。






namespace {
	int DaysInMonth(int year, int month) {
		static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		if (month < 1 || month > 12) return 30;
		bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
		return days[month - 1] + (month == 2 && leap ? 1 : 0);
	}

	Time AtDay(int year, int month, int day, const Time& clock) {
		return Time(year, month, min(max(day, 1), DaysInMonth(year, month)), clock.GetHour(), clock.GetMinute(), clock.GetSecond());
	}
}

void Polit::PushNotice(const Party& party, bool start) {
	MeetingNotice notice;
	notice.party = party.GetId();
	notice.start = start;
	notice.address = party.MeetsOnline() ? string() : party.meetingAddress; // 线上召开：地址为空，收到通知的人不用去任何地方
	for (Citizen* member : party.members) {
		if (member && member->IsActive()) notice.members.push_back(member);
	}
	notices.push_back(std::move(notice));
}

void Polit::UpdateCongress(Party& party, const Time& now) {
	int monthKey = MonthKeyOf(now);
	PartyMod* mod = party.GetMod();
	if (!mod) return;

	// 月份变了：重新取本月日程，进度清零。
	if (party.congress.monthKey != monthKey) {
		party.congress = Party::Congress();
		party.congress.monthKey = monthKey;
		{
			RandomScope scope(RandomRegistry::GetInstanceStream(mod));
			party.congress.plan = MOD_CALL(mod, mod->GetCongress(now.GetYear(), now.GetMonth()));
		}
		const PartyCongress& plan = party.congress.plan;
		PolitLog(now, "congress_plan", "party=" + party.GetId() + " day=" + to_string(plan.day) +
			" start=" + plan.start.Format("HH:mm") + " end=" + plan.end.Format("HH:mm"));
	}

	const PartyCongress& plan = party.congress.plan;
	if (plan.day <= 0) return;
	if (party.ruling) {
		if (!party.congress.skipLogged) {
			party.congress.skipLogged = true;
			PolitLog(now, "congress_skipped", "party=" + party.GetId() + " reason=ruling");
		}
		return;
	}

	Time startTime = AtDay(now.GetYear(), now.GetMonth(), plan.day, plan.start);
	Time endTime = AtDay(now.GetYear(), now.GetMonth(), plan.day, plan.end);

	if (!party.congress.started && now >= startTime) {
		party.congress.started = true;
		PushNotice(party, true);
		size_t count = 0;
		for (Citizen* member : party.members) if (member && member->IsActive()) count++;
		const bool online = party.MeetsOnline();
		PolitLog(now, "congress_start", "party=" + party.GetId() + " address=" + (online ? string() : party.meetingAddress) +
			" notified=" + to_string(count) + (online ? " mode=online" : ""));
	}
	// 跳时间时start和end可能在同一步都过了，先补start再补end。
	if (party.congress.started && !party.congress.ended && now >= endTime) {
		party.congress.ended = true;
		ElectLeader(party, now);
		PushNotice(party, false);
		PolitLog(now, "congress_end", "party=" + party.GetId() + " leader=" + (party.leader ? party.leader->GetName() : string()));
	}
}

void Polit::ElectLeader(Party& party, const Time& now) {
	// 到场者：有会议室 = 这时候在会议室里的党员；没有会议室 = 线上召开，全体在城党员都算到场。
	const bool online = party.MeetsOnline();
	vector<Citizen*> attendees;
	if (online) {
		for (Citizen* member : party.members) {
			if (member && member->IsActive()) attendees.push_back(member);
		}
	}
	else {
		const vector<Citizen*>& occupants = party.meetingRoom->GetOccupants();
		for (Citizen* member : party.members) {
			if (member && member->IsActive() && find(occupants.begin(), occupants.end(), member) != occupants.end()) {
				attendees.push_back(member);
			}
		}
	}
	string names;
	for (Citizen* attendee : attendees) names += (names.empty() ? "" : ",") + attendee->GetName();
	PolitLog(now, "attendance", "party=" + party.GetId() + " present=" + to_string(attendees.size()) + "/" +
		to_string(party.members.size()) + " list=" + names + (online ? " mode=online" : ""));

	if (attendees.size() < 2) {
		PolitLog(now, "leader_vote", "party=" + party.GetId() + " skipped reason=fewer_than_2_attendees keep=" +
			(party.leader ? party.leader->GetName() : string()));
		return;
	}

	// 每个到场者给除自己以外的到场者按权重抽一票：对方在自己熟人表里权重=respect*2，没有关系权重=1。
	vector<int> votes(attendees.size(), 0);
	for (size_t v = 0; v < attendees.size(); v++) {
		const Citizen* voter = attendees[v];
		vector<size_t> candidates;
		vector<double> weights;
		double total = 0.0;
		for (size_t c = 0; c < attendees.size(); c++) {
			if (c == v) continue;
			double weight = 1.0;
			bool related = false;
			auto it = voter->GetAcquaintances().find(attendees[c]->GetName());
			if (it != voter->GetAcquaintances().end()) {
				weight = max(0.0, static_cast<double>(it->second.respect) * 2.0);
				related = true;
			}
			candidates.push_back(c);
			weights.push_back(weight);
			total += weight;
			(void)related;
		}
		size_t pick = candidates.back();
		if (total <= 0.0) {
			pick = candidates[static_cast<size_t>(GetRandom(static_cast<int>(candidates.size())))];
		}
		else {
			double roll = static_cast<double>(GetRandom(1000000)) / 1000000.0 * total;
			double acc = 0.0;
			for (size_t k = 0; k < candidates.size(); k++) {
				acc += weights[k];
				if (roll < acc) {
					pick = candidates[k];
					break;
				}
			}
		}
		votes[pick]++;
		auto relation = voter->GetAcquaintances().find(attendees[pick]->GetName());
		PolitLog(now, "leader_vote", "party=" + party.GetId() + " voter=" + voter->GetName() + " choice=" + attendees[pick]->GetName() +
			" weight=" + PolitNum(relation != voter->GetAcquaintances().end() ? max(0.0, relation->second.respect * 2.0) : 1.0) +
			" related=" + (relation != voter->GetAcquaintances().end() ? "1" : "0") + " total_weight=" + PolitNum(total));
	}

	int best = *max_element(votes.begin(), votes.end());
	vector<size_t> top;
	for (size_t i = 0; i < votes.size(); i++) {
		PolitLog(now, "leader_tally", "party=" + party.GetId() + " candidate=" + attendees[i]->GetName() + " votes=" + to_string(votes[i]));
		if (votes[i] == best) top.push_back(i);
	}
	size_t winner = top.size() == 1 ? top[0] : top[static_cast<size_t>(GetRandom(static_cast<int>(top.size())))];
	Citizen* previous = party.leader;
	party.leader = attendees[winner];
	PolitLog(now, "leader", "party=" + party.GetId() + " leader=" + party.leader->GetName() + " votes=" + to_string(best) +
		" tied=" + (top.size() > 1 ? "1" : "0"));
	// 换了人才通知(连任不发)：先发前任卸任，再发新人当选。
	if (previous != party.leader) {
		if (previous) PushLeaderNotice(party, previous, false, "replaced", party.leader, now);
		PushLeaderNotice(party, party.leader, true, string(), previous, now);
	}
}

void Polit::PushLeaderNotice(const Party& party, Citizen* citizen, bool elected, const string& reason, Citizen* other, const Time& now) {
	if (!citizen) return;
	LeaderNotice notice;
	notice.party = party.GetId();
	notice.partyName = party.GetDisplayName();
	notice.citizen = citizen;
	notice.elected = elected;
	notice.reason = reason;
	notice.other = other;
	leaderNotices.push_back(notice);
	PolitLog(now, "leader_notice", "party=" + party.GetId() + " citizen=" + citizen->GetName() + " kind=" + (elected ? "elected" : "ended") +
		(reason.empty() ? string() : " reason=" + reason) + " other=" + (other ? other->GetName() : string()));
}


namespace {
	PolitLogSink& Sink() {
		static PolitLogSink sink;
		return sink;
	}
}

void SetPolitLogSink(PolitLogSink sink) {
	Sink() = std::move(sink);
}

bool HasPolitLogSink() {
	return static_cast<bool>(Sink());
}

void PolitLog(const Time& now, const string& category, const string& body) {
	if (!Sink()) return;
	string line = "[polit] " + now.Format("YYYY-MM-DD HH:mm") + " " + category;
	if (!body.empty()) line += " " + body;
	Sink()(line);
}

string PolitNum(double value) {
	char buffer[64];
	snprintf(buffer, sizeof(buffer), "%.3f", value);
	return buffer;
}


namespace {
	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}

	void WriteClock(const Time& t, ByteWriter& w) {
		w.I32(t.GetHour());
		w.I32(t.GetMinute());
		w.I32(t.GetSecond());
	}

	Time ReadClock(ByteReader& r) {
		int h = r.I32(), m = r.I32(), s = r.I32();
		return Time(1, 1, 1, h, m, s);
	}
}

void PolitSaveCodec::Save(const Polit& polit, const Populace& populace, SaveArchive& archive) {
	ByteWriter w;

	unordered_map<const Citizen*, int> citizenIndex;
	const vector<Citizen*>& citizens = populace.GetCitizens();
	for (size_t i = 0; i < citizens.size(); i++) citizenIndex[citizens[i]] = static_cast<int>(i);
	auto citizenRef = [&](const Citizen* c) {
		if (!c) return -1;
		auto it = citizenIndex.find(c);
		return it != citizenIndex.end() ? it->second : -1;
	};

	w.I32(polit.lastMonthKey);

	// 政策值：按目录顺序(id+值)。
	const vector<PolicyDef>& defs = PolicyCatalog::All();
	w.U32(static_cast<uint32_t>(defs.size()));
	for (const PolicyDef& def : defs) {
		w.Str(def.id);
		w.F64(def.get(polit.policy));
	}

	auto partyIds = SaveRefs::LiveIds<PartyFactory, PartyMod>(polit.factory);
	w.U32(static_cast<uint32_t>(polit.parties.size()));
	for (const Party* party : polit.parties) {
		w.Str(SaveRefs::LookupId(partyIds, party->GetMod()));
		SaveRefs::WriteModState(party->GetMod(), w);
		w.Str(party->meetingAddress);
		w.I32(party->terms);
		w.U8(party->ruling ? 1 : 0);
		w.I32(citizenRef(party->leader));
		w.U32(static_cast<uint32_t>(party->members.size()));
		for (const Citizen* member : party->members) w.I32(citizenRef(member));

		const Party::Congress& congress = party->congress;
		w.I32(congress.monthKey);
		w.I32(congress.plan.day);
		WriteClock(congress.plan.start, w);
		WriteClock(congress.plan.end, w);
		w.U8(congress.started ? 1 : 0);
		w.U8(congress.ended ? 1 : 0);
		w.U8(congress.skipLogged ? 1 : 0);

		w.U32(static_cast<uint32_t>(party->powers.size()));
		for (const auto& entry : party->powers) {
			w.Str(entry.first);
			w.I32(citizenRef(entry.second));
		}
	}

	archive.SetBinary(SAVE_SECTION_POLIT, VersionOf(SAVE_SECTION_POLIT), w.Take());
}

Polit* PolitSaveCodec::Load(const SaveArchive& archive, Map& map, Populace& populace, Society& society, string& error) {
	const SaveSection* section = archive.Find(SAVE_SECTION_POLIT);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_POLIT "'";
		return nullptr;
	}

	try {
		ByteReader r(section->data);
		const vector<Citizen*>& citizens = populace.GetCitizens();
		auto citizenAt = [&](int index) -> Citizen* {
			return index >= 0 && index < static_cast<int>(citizens.size()) ? citizens[index] : nullptr;
		};

		unique_ptr<Polit> polit(new Polit());
		PartyFactory& factory = polit->factory;
		polit->lastMonthKey = r.I32();

		uint32_t policyCount = r.U32();
		for (uint32_t i = 0; i < policyCount && !r.Failed(); i++) {
			string id = r.Str();
			double value = r.F64();
			const PolicyDef* def = PolicyCatalog::Find(id);
			if (def) PolicyCatalog::Apply(polit->policy, *def, value);
		}

		uint32_t partyCount = r.U32();
		for (uint32_t i = 0; i < partyCount && !r.Failed(); i++) {
			string id = r.Str();
			PartyMod* mod = id.empty() ? nullptr : factory.CreateParty(id);
			// 先交给Party持有再读mod状态：读状态抛异常时mod随owner销毁，不漏。
			Party scratchParty(nullptr, nullptr, id); // mod不可用时也要把数据读完
			Party* party = mod ? new Party(&factory, mod, id) : &scratchParty;
			unique_ptr<Party> owner(mod ? party : nullptr);
			if (!SaveRefs::ReadModState(mod, r)) {
				debugf(DebugLevel::Warning, "failed to parse saved state of party mod %s.\n", id.c_str());
			}

			party->meetingAddress = r.Str();
			party->terms = r.I32();
			party->ruling = r.U8() != 0;
			party->leader = citizenAt(r.I32());
			uint32_t memberCount = r.U32();
			for (uint32_t k = 0; k < memberCount && !r.Failed(); k++) {
				Citizen* member = citizenAt(r.I32());
				if (member) party->members.push_back(member);
			}

			party->congress.monthKey = r.I32();
			party->congress.plan.day = r.I32();
			party->congress.plan.start = ReadClock(r);
			party->congress.plan.end = ReadClock(r);
			party->congress.started = r.U8() != 0;
			party->congress.ended = r.U8() != 0;
			party->congress.skipLogged = r.U8() != 0;

			uint32_t powerCount = r.U32();
			for (uint32_t k = 0; k < powerCount && !r.Failed(); k++) {
				string powerId = r.Str();
				Citizen* holder = citizenAt(r.I32());
				if (holder) party->powers.push_back({ powerId, holder });
			}

			if (mod) {
				polit->parties.push_back(owner.release());
			}
			else {
				debugf(DebugLevel::Warning, "party mod %s is not available, party dropped.\n", id.c_str());
			}
		}

		if (r.Failed()) {
			error = "polit section is truncated";
			return nullptr;
		}
		polit->Bind(map, populace, society);
		return polit.release();
	}
	catch (...) {
		error = "polit load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}
