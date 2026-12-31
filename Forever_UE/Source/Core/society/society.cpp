#include "society/society.h"

#include "common/random.h"

#include "society/organization.h"
#include "society/job.h"
#include "society/service.h"
#include "story/script.h"
#include "map/component.h"
#include "map/room.h"
#include "player/asset.h"
#include "populace/citizen.h"
#include "populace/experience.h"
#include "common/registry.h"
#include "common/implement.h"
#include "society/economy.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include "common/error.h"
#include "populace/populace.h"
#include "common/save.h"
#include "common/utility.h"
#include <memory>
#include <tuple>

using namespace std;

namespace {
	constexpr int kMinAdultAge = 18;

	// 同事关系Relation随机初始化——familiarity/trust中等，competing比同学/亲属更高一些，
	// 体现职场竞争，数值量级参考，实现后可再调。
	void RandomizeColleagueRelation(Citizen* citizen, const string& otherName) {
		CORE_RANDOM_SCOPE("core.society");
		citizen->SetAcquaintanceValue(otherName, RELATION_FAMILIARITY, clamp(GetRandomNormal(0.5f, 0.2f), 0.0f, 1.0f));
		citizen->SetAcquaintanceValue(otherName, RELATION_RESPECT, clamp(GetRandomNormal(0.5f, 0.2f), 0.0f, 1.0f));
		citizen->SetAcquaintanceValue(otherName, RELATION_FAVOUR, clamp(GetRandomNormal(0.45f, 0.2f), 0.0f, 1.0f));
		citizen->SetAcquaintanceValue(otherName, RELATION_TRUST, clamp(GetRandomNormal(0.5f, 0.2f), 0.0f, 1.0f));
		citizen->SetAcquaintanceValue(otherName, RELATION_COMPETING, clamp(GetRandomNormal(0.5f, 0.2f), 0.0f, 1.0f));
		citizen->SetAcquaintanceValue(otherName, RELATION_RELIABILITY, clamp(GetRandomNormal(0.5f, 0.2f), 0.0f, 1.0f));
	}

	// 服务分配和需求初始值用的稳定哈希(64位FNV-1a)：只看字符串，不用随机数、不用存档，同一个市民永远得到同一个值。
	double StableFraction(const string& text) {
		uint64_t hash = 1469598103934665603ULL;
		for (unsigned char ch : text) {
			hash ^= ch;
			hash *= 1099511628211ULL;
		}
		return static_cast<double>(hash >> 11) / 9007199254740992.0; // 高53位 -> [0,1)
	}

	int DayKey(const Time& time) {
		return time.GetYear() * 512 + time.GetMonth() * 32 + time.GetDay();
	}
}

Society::Society() :
	organizationFactory(Registry::Get().GetOrganizationFactory()),
	jobFactory(Registry::Get().GetJobFactory()),
	scriptFactory(Registry::Get().GetScriptFactory()),
	serviceFactory(Registry::Get().GetServiceFactory()) {
	InitServices();
}

Society::~Society() {
	for (Organization* organization : organizations) {
		delete organization;
	}
	for (Service* service : services) {
		delete service;
	}
}

void Society::InitServices() {
	// mod的构造函数/SetProperty里如果抽随机数，走一个专用的域流，不影响其它域。
	CORE_RANDOM_SCOPE("core.service");
	for (const string& id : serviceFactory.GetRegisteredIds()) {
		ServiceMod* mod = serviceFactory.CreateService(id);
		if (!mod) {
			debugf(DebugLevel::Warning, "Service mod %s could not create an instance, skipped.\n", id.c_str());
			continue;
		}
		services.push_back(new Service(&serviceFactory, mod, id, serviceFactory.GetCategory(id),
			ClampModWeight(serviceFactory.GetPower(id), "service", id)));
	}
	// 按大类分组(大类id排序)。services已按id排序，所以每个大类里也按id排序；显示名取第一个声明的，后面不同的舍弃并警告。
	map<string, ServiceCategory> grouped;
	for (Service* service : services) {
		if (service->GetCategory().empty() || service->GetPower() <= 0.f) continue;
		ServiceCategory& category = grouped[service->GetCategory()];
		category.id = service->GetCategory();
		const string statusName = service->GetStatusName();
		if (category.services.empty()) category.statusName = statusName;
		else if (statusName != category.statusName) {
			debugf(DebugLevel::Warning, "Service mod %s names category '%s' as \"%s\" but \"%s\" is already used, ignored.\n",
				service->GetId().c_str(), category.id.c_str(), statusName.c_str(), category.statusName.c_str());
		}
		category.services.push_back(service);
		category.totalPower += service->GetPower();
	}
	for (auto& [id, category] : grouped) serviceCategories.push_back(std::move(category));
}

int Society::FindServiceCategory(const string& category) const {
	for (size_t i = 0; i < serviceCategories.size(); i++) {
		if (serviceCategories[i].id == category) return static_cast<int>(i);
	}
	return -1;
}

Service* Society::AssignedService(const Citizen* citizen, size_t index) const {
	if (!citizen || index >= serviceCategories.size()) return nullptr;
	const ServiceCategory& category = serviceCategories[index];
	double pick = StableFraction(citizen->GetName() + "|" + category.id) * category.totalPower;
	for (Service* service : category.services) {
		pick -= service->GetPower();
		if (pick < 0.0) return service;
	}
	return category.services.back();
}

float Society::GetServiceDemand(const Citizen* citizen, size_t index) const {
	if (!citizen || index >= serviceCategories.size()) return 0.f;
	float demand = 0.f;
	if (citizen->FindServiceDemand(serviceCategories[index].id, demand)) return demand;
	return static_cast<float>(StableFraction(citizen->GetName() + "#" + serviceCategories[index].id));
}

int64_t Society::WealthOf(const Citizen* citizen) const {
	return SpendableOf(citizen) + treasury.BondsOf(citizen);
}

int64_t Society::StockValueOf(const Citizen* citizen) const {
	int64_t value = 0;
	for (const Organization* organization : organizations) {
		const int64_t shares = organization->SharesOf(citizen);
		if (shares > 0) value += shares * market.Price(ledger, organization);
	}
	return value;
}

Society::Account Society::AccountOf(const Holder& holder) const {
	Account account;
	account.cash = ledger.Balance(holder);
	if (holder.kind == Holder::CITIZEN) {
		const Citizen* citizen = static_cast<const Citizen*>(holder.ref);
		account.deposit = treasury.DepositOf(citizen);
		account.bond = treasury.BondsOf(citizen);
		account.stock = StockValueOf(citizen);
	}
	else if (holder.kind == Holder::GOVERNMENT) {
		account.deposit = -treasury.TotalDeposits();
		account.bond = -treasury.TotalBonds();
	}
	return account;
}

vector<int64_t> Society::SplitByWealth(int64_t amount, const vector<Citizen*>& payers) const {
	vector<int64_t> shares(payers.size(), 0);
	if (payers.empty()) return shares;
	vector<int64_t> weights(payers.size(), 0);
	int64_t total = 0;
	for (size_t i = 0; i < payers.size(); i++) {
		weights[i] = payers[i] ? max<int64_t>(0, WealthOf(payers[i])) : 0;
		total += weights[i];
	}
	if (total <= 0) {
		// 全家都没钱：退回均摊。
		for (size_t i = 0; i < payers.size(); i++) weights[i] = 1;
		total = static_cast<int64_t>(payers.size());
	}
	int64_t assigned = 0;
	for (size_t i = 0; i < payers.size(); i++) {
		shares[i] = static_cast<int64_t>(floor(static_cast<long double>(amount) * weights[i] / total));
		assigned += shares[i];
	}
	vector<size_t> order(payers.size());
	for (size_t i = 0; i < order.size(); i++) order[i] = i;
	stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return weights[a] > weights[b]; });
	for (size_t k = 0; assigned < amount; k = (k + 1) % order.size(), assigned++) shares[order[k]]++;
	return shares;
}

void Society::TickPlayerServices(Citizen* player, const Time& now) {
	PlayerServiceState& state = playerServices;
	if (!player) {
		state.citizen = nullptr;
		state.hasLastTime = false;
		return;
	}
	const size_t count = serviceCategories.size();
	const int dayKey = DayKey(now);
	if (player != state.citizen || dayKey != state.dayKey) {
		// 换了人：从需求值算出百分数，不扣这一步；跨天：百分数不变，按新的每天需求换回需求值。
		const bool samePlayer = player == state.citizen;
		state.daily.resize(count);
		state.percent.resize(count);
		for (size_t i = 0; i < count; i++) {
			Service* service = AssignedService(player, i);
			state.daily[i] = service->DailyDemand(WealthOf(player), player->GetAge(now));
			if (samePlayer) player->SetServiceDemand(serviceCategories[i].id, service->PercentToDemand(state.percent[i], state.daily[i]));
			else state.percent[i] = service->DemandToPercent(GetServiceDemand(player, i), state.daily[i]);
		}
		if (!samePlayer) state.hasLastTime = false;
		state.citizen = player;
		state.dayKey = dayKey;
	}
	if (state.hasLastTime) {
		const double seconds = state.lastTime.DifferenceInSeconds(now);
		if (seconds > 0.0) {
			for (size_t i = 0; i < count; i++) {
				Service* service = AssignedService(player, i);
				state.percent[i] = service->DecayPercent(state.percent[i], seconds, state.daily[i]);
				player->SetServiceDemand(serviceCategories[i].id, service->PercentToDemand(state.percent[i], state.daily[i]));
			}
		}
	}
	state.lastTime = now;
	state.hasLastTime = true;
}

bool Society::GetPlayerServicePercent(const Citizen* player, size_t index, float& percent) const {
	if (!player || player != playerServices.citizen || index >= playerServices.percent.size()) return false;
	percent = playerServices.percent[index];
	return true;
}

bool Society::SatisfyService(Citizen* citizen, const string& category, float count) {
	const int index = FindServiceCategory(category);
	if (!citizen || index < 0) return false;
	Service* service = AssignedService(citizen, static_cast<size_t>(index));
	const float demand = max(0.f, GetServiceDemand(citizen, static_cast<size_t>(index)) - count);
	citizen->SetServiceDemand(category, demand);
	if (citizen == playerServices.citizen && static_cast<size_t>(index) < playerServices.percent.size()) {
		playerServices.percent[index] = service->DemandToPercent(demand, playerServices.daily[index]);
	}
	return true;
}

double Society::GovernmentNetRatio() const {
	int64_t injection = ledger.GetInitialInjection();
	if (injection <= 0) return 0.0;
	return static_cast<double>(treasury.NetPosition(ledger)) / static_cast<double>(injection);
}

bool Society::AddGovernmentAsset(Asset* asset) {
	if (!asset) return false;
	if (asset->GetMobility() != AssetMobility::Estate && asset->GetMobility() != AssetMobility::Vehicle) return false;
	if (find(governmentAssets.begin(), governmentAssets.end(), asset) != governmentAssets.end()) return true;
	governmentAssets.push_back(asset);
	return true;
}

void Society::SetGovernmentAssets(const vector<Asset*>& assets) {
	governmentAssets.clear();
	for (Asset* asset : assets) AddGovernmentAsset(asset);
}

Holder Society::OwnerOf(const Room* room) const {
	if (roomOwnersDirty) {
		roomOwners.clear();
		for (Organization* organization : organizations) {
			for (Component* component : organization->GetComponents()) {
				if (!component) continue;
				for (Room* owned : component->GetRooms()) roomOwners[owned] = organization;
			}
		}
		roomOwnersDirty = false;
	}
	if (!room) return Holder::Government();
	auto it = roomOwners.find(room);
	return it != roomOwners.end() ? Holder::Of(it->second) : Holder::Government();
}

void Society::AssignShareholders(const vector<Citizen*>& citizens, const Time& now) {
	CORE_RANDOM_SCOPE("core.society");
	vector<Citizen*> adults;
	for (Citizen* citizen : citizens) {
		if (citizen && citizen->IsInSimulation() && citizen->GetAge(now) >= kMinAdultAge) adults.push_back(citizen);
	}

	for (Organization* organization : organizations) {
		OrganizationMod* mod = organization->GetMod();
		if (!mod || mod->shareholders.empty() || adults.empty()) continue;

		float sum = 0.f;
		for (float share : mod->shareholders) sum += share;
		if (sum <= 0.f) continue;

		// 不放回随机抽样：成年人不够时只选得出多少算多少。
		vector<Citizen*> pool = adults;
		vector<Citizen*> picked;
		vector<float> pickedShare;
		for (float share : mod->shareholders) {
			if (pool.empty()) break;
			int index = GetRandom(static_cast<int>(pool.size()));
			picked.push_back(pool[index]);
			pickedShare.push_back(share);
			pool[index] = pool.back();
			pool.pop_back();
		}
		organization->SetShareholders(Organization::SplitShares(picked, pickedShare));
	}
}

void Society::Init(const vector<Component*>& components) {
	CORE_RANDOM_SCOPE("core.society");
	roomOwnersDirty = true;
	// 第一步：直接读各已注册组织类型的static组件需求(不构造mod实例)，只读引用。
	unordered_map<string, const unordered_map<string, pair<int, int>>*> requirementsByType;
	for (const string& id : organizationFactory.GetRegisteredIds()) {
		requirementsByType[id] = &organizationFactory.GetRequirements(id);
	}

	// 按类型分组，池子会在下面的循环里被逐步摘取。
	unordered_map<string, vector<Component*>> componentsByType;
	for (Component* component : components) {
		if (component) componentsByType[component->GetType()].push_back(component);
	}

	while (true) {
		// 筛出每种要求的类型在componentsByType里剩余数量都>=min的候选类型。
		vector<string> candidates;
		vector<float> weights;
		for (const auto& [id, requirementsPtr] : requirementsByType) {
			const auto& requirements = *requirementsPtr;
			// 没有Component需求的类型永远"满足"又不消耗Component，会让循环死循环，跳过。
			if (requirements.empty()) continue;
			bool satisfied = true;
			for (const auto& [type, range] : requirements) {
				auto it = componentsByType.find(type);
				int available = it != componentsByType.end() ? static_cast<int>(it->second.size()) : 0;
				if (available < range.first) {
					satisfied = false;
					break;
				}
			}
			if (satisfied) {
				candidates.push_back(id);
				weights.push_back(ClampModWeight(organizationFactory.GetPower(id), "organization", id));
			}
		}
		if (candidates.empty()) break;

		// 加权CDF随机选一个候选类型。
		float total = 0.f;
		for (float w : weights) total += w;
		int chosenIdx = 0;
		if (total > 0.f) {
			float roll = (GetRandom(10000) / 10000.f) * total;
			float acc = 0.f;
			for (size_t i = 0; i < weights.size(); i++) {
				acc += weights[i];
				if (roll <= acc) {
					chosenIdx = static_cast<int>(i);
					break;
				}
			}
		}
		const string& chosenId = candidates[chosenIdx];
		const auto& requirements = *requirementsByType[chosenId];

		vector<Component*> claimed;
		for (const auto& [type, range] : requirements) {
			auto& pool = componentsByType[type];
			int count = range.first + GetRandom(range.second - range.first + 1);
			count = min(count, static_cast<int>(pool.size()));
			for (int i = 0; i < count; i++) {
				claimed.push_back(pool.back());
				pool.pop_back();
			}
		}

		organizations.push_back(new Organization(&organizationFactory, &jobFactory, &scriptFactory,
			chosenId, move(claimed)));
		organizations.back()->SetSocietyIndex(organizations.size() - 1);
	}
}

void Society::RecruitCitizens(const vector<Citizen*>& citizens, const Time& now) {
	MatchUnemployed(citizens, now);
}

int Society::MatchUnemployed(const vector<Citizen*>& citizens, const Time& now) {
	CORE_RANDOM_SCOPE("core.society");
	vector<Job*> vacancies;
	for (Organization* organization : organizations) {
		for (Job* job : organization->GetJobs()) {
			if (job && job->IsOpen() && !job->GetOccupant()) vacancies.push_back(job);
		}
	}
	if (vacancies.empty()) return 0;

	// 只招成年人：未成年人和老年人（>=退休年龄）不工作。
	vector<Citizen*> adults;
	for (Citizen* citizen : citizens) {
		if (!citizen || !citizen->IsActive() || !citizen->IsInSimulation() || citizen->GetJob()) continue;
		int age = citizen->GetAge(now);
		if (age >= kMinAdultAge && age < GetPolicy().retirementAge) adults.push_back(citizen);
	}

	// Fisher-Yates洗牌，用项目统一的GetRandom(n)（不引入std::shuffle额外的<random>引擎）。
	for (size_t i = vacancies.size(); i > 1; i--) {
		size_t j = static_cast<size_t>(GetRandom(static_cast<int>(i)));
		swap(vacancies[i - 1], vacancies[j]);
	}
	for (size_t i = adults.size(); i > 1; i--) {
		size_t j = static_cast<size_t>(GetRandom(static_cast<int>(i)));
		swap(adults[i - 1], adults[j]);
	}

	size_t n = min(vacancies.size(), adults.size());
	for (size_t i = 0; i < n; i++) {
		vacancies[i]->SetOccupant(adults[i]);
		adults[i]->SetJob(vacancies[i]);
	}
	return static_cast<int>(n);
}

Job* Society::FindJobByScript(const Container* script) const {
	if (!script) return nullptr;
	for (Organization* organization : organizations) {
		for (Job* job : organization->GetJobs()) {
			if (job && static_cast<const Container*>(job->GetScript()) == script) return job;
		}
	}
	return nullptr;
}

Organization* Society::FindOrganizationOfJobScript(const Container* script) const {
	if (!script) return nullptr;
	if (auto* s = dynamic_cast<const Script*>(script)) {
		if (s->GetOwnerKind() == ScriptOwnerKind::Job && s->GetOwnerParent()) {
			return static_cast<Organization*>(s->GetOwnerParent());
		}
	}
	return FindOrganizationOfJob(FindJobByScript(script));
}

Organization* Society::FindOrganizationByScript(const Container* script) const {
	if (!script) return nullptr;
	if (auto* s = dynamic_cast<const Script*>(script)) {
		if (s->GetOwnerKind() == ScriptOwnerKind::Organization && s->GetOwner()) {
			return static_cast<Organization*>(s->GetOwner());
		}
	}
	for (Organization* organization : organizations) {
		if (organization && static_cast<const Container*>(organization->GetScript()) == script) return organization;
	}
	return nullptr;
}

Organization* Society::FindOrganizationOfJob(const Job* job) const {
	if (!job) return nullptr;
	for (Organization* organization : organizations) {
		for (const Job* candidate : organization->GetJobs()) {
			if (candidate == job) return organization;
		}
	}
	return nullptr;
}

bool Society::RecruitCitizen(Citizen* citizen, const Time& now) {
	CORE_RANDOM_SCOPE("core.society");
	if (!citizen || citizen->GetJob()) return false;
	int age = citizen->GetAge(now);
	if (age < kMinAdultAge || age >= GetPolicy().retirementAge) return false;

	vector<Job*> vacancies;
	for (Organization* organization : organizations) {
		for (Job* job : organization->GetJobs()) {
			if (job && job->IsOpen() && !job->GetOccupant()) vacancies.push_back(job);
		}
	}
	if (vacancies.empty()) return false;

	Job* job = vacancies[GetRandom(static_cast<int>(vacancies.size()))];
	job->SetOccupant(citizen);
	citizen->SetJob(job);
	return true;
}

Job* Society::HireCitizen(Citizen* citizen, Organization* organization, const Room* preferred, const Citizen* controlled) {
	CORE_RANDOM_SCOPE("core.society");
	if (!citizen || !organization || organization->IsBankrupt()) return nullptr;

	vector<Job*> inRoom, all;
	for (Job* job : organization->GetJobs()) {
		if (!job || !job->IsOpen()) continue;
		all.push_back(job);
		if (preferred && job->GetPosition() == preferred) inRoom.push_back(job);
	}
	Job* chosen = nullptr;
	for (const vector<Job*>* pool : { &inRoom, &all }) {
		vector<Job*> replaceable;
		for (Job* job : *pool) {
			Citizen* worker = job->GetOccupant();
			if (worker == citizen) return job;
			if (!worker) {
				if (!chosen) chosen = job;
			}
			else if (worker->IsInSimulation() && worker != controlled) replaceable.push_back(job);
		}
		if (!chosen && !replaceable.empty()) chosen = replaceable[GetRandom(static_cast<int>(replaceable.size()))];
		if (chosen) break;
	}
	if (!chosen) return nullptr;

	if (Citizen* replaced = chosen->GetOccupant()) replaced->SetJob(nullptr);
	if (Job* previous = citizen->GetJob()) previous->SetOccupant(nullptr);
	chosen->SetOccupant(citizen);
	citizen->SetJob(chosen);
	return chosen;
}

bool Society::HasDueTimers(const Time& currentTime) const {
	return !organizationTimerSet.empty() && std::get<0>(*organizationTimerSet.begin()) <= currentTime;
}

void Society::Tick(const Time& currentTime, bool crossedDay,
	const function<void(Organization*, const vector<Change*>&)>& onActions, RequestHandle* request) {
	if (crossedDay) {
		for (Organization* organization : organizations) {
			organization->DailyPlan(currentTime, request);
			for (const auto& [node, time] : organization->GetPlans()) {
				organizationTimerSet.insert({ time, organization, node });
			}
		}
	}

	int count = 0;
	while (count < kMaxOrganizationTimersPerTick && !organizationTimerSet.empty()) {
		auto it = organizationTimerSet.begin();
		const auto& [target, organization, node] = *it;
		if (currentTime < target) break;
		vector<Change*> changes = organization->ExecNode(node, request);
		onActions(organization, changes);
		organizationTimerSet.erase(it);
		count++;
	}
}

bool Society::ApplyChange(const Change* change, const ScriptContext& context) {
	// 占位：Society域目前没有需要处理的Change子类。
	return false;
}

const vector<Organization*>& Society::GetOrganizations() const { return organizations; }

void Society::GenerateEmploymentHistory(const vector<Citizen*>& citizens, int currentYear) {
	CORE_RANDOM_SCOPE("core.society");
	constexpr int kHireEventChancePercent = 15; // 对应平均约6-7年一任
	constexpr int kColleagueChancePercent = 40;

	// 空闲成年人池：没有当前工作、年满18岁的citizen，随着链条往回推逐步摘取。
	vector<Citizen*> idlePool;
	for (Citizen* citizen : citizens) {
		if (citizen && !citizen->GetJob() && citizen->GetAge(currentYear) >= kMinAdultAge) {
			idlePool.push_back(citizen);
		}
	}

	auto EarliestHire = [](Citizen* citizen) {
		int graduation = citizen->GetLastGraduationYear();
		int adultYear = citizen->GetBirthYear() + kMinAdultAge;
		return graduation >= 0 ? max(adultYear, graduation) : adultYear;
	};

	// 每个当前有人在职的Job维护一条"待定链条"：链条头是目前认为占着这个职位的citizen，
	// knownSinceYear是"这个人干到哪一年"（-1表示至今仍在干，即当前在职者本人）。
	struct PendingChain {
		Organization* org;
		Citizen* occupant;
		int knownSinceYear;
	};
	vector<PendingChain> pending;
	int floorYear = currentYear;
	for (Organization* organization : organizations) {
		for (Job* job : organization->GetJobs()) {
			if (!job || !job->GetOccupant()) continue;
			Citizen* occupant = job->GetOccupant();
			pending.push_back({ organization, occupant, -1 });
			floorYear = min(floorYear, EarliestHire(occupant));
		}
	}

	// 逐年往回推，每年对每条链条做一次概率判定："这位是不是恰好这一年入职的"——命中就
	// 写一条JobExperience、从空闲成年人池里挑一个前任接上链条继续往回推；没命中就把年份
	// 继续往前推一年、下次再判定同一个人。链条终止于"推到硬下限"或"空闲成年人池耗尽"。
	for (int year = currentYear; !pending.empty() && year >= floorYear; year--) {
		for (size_t i = 0; i < pending.size(); ) {
			PendingChain& chain = pending[i];
			int earliestHire = EarliestHire(chain.occupant);
			bool finalize = (year <= earliestHire) || (GetRandom(100) < kHireEventChancePercent);

			if (!finalize) { i++; continue; }

			int hireYear = max(year, earliestHire);
			chain.occupant->AddExperience(new JobExperience(chain.org, hireYear, chain.knownSinceYear));

			if (hireYear <= earliestHire) {
				pending.erase(pending.begin() + i);
				continue;
			}

			// 从idlePool挑一个前任：要求在接任前一年就已年满18岁。
			int candidateIdx = -1;
			for (int attempt = 0; attempt < 10 && !idlePool.empty(); attempt++) {
				int idx = GetRandom(static_cast<int>(idlePool.size()));
				if (idlePool[idx]->GetAge(hireYear - 1) >= kMinAdultAge) { candidateIdx = idx; break; }
			}

			if (candidateIdx >= 0) {
				Citizen* predecessor = idlePool[candidateIdx];
				idlePool.erase(idlePool.begin() + candidateIdx);
				chain.occupant = predecessor;
				chain.knownSinceYear = hireYear;
				i++;
			}
			else {
				pending.erase(pending.begin() + i);
			}
		}
	}
	// 循环结束后pending里剩下的（因为floorYear下限，理论上不会剩太多）：兜底按各自当前
	// occupant的earliestHire收尾。
	for (PendingChain& chain : pending) {
		int earliestHire = EarliestHire(chain.occupant);
		chain.occupant->AddExperience(new JobExperience(chain.org, earliestHire, chain.knownSinceYear));
	}

	// 同事关系——从上面"一"的JobExperience派生出"多"：当前在职者两两随机互认，不是全组织
	// 都互相认识。
	for (Organization* organization : organizations) {
		vector<Citizen*> occupants;
		for (Job* job : organization->GetJobs()) {
			if (job && job->GetOccupant()) occupants.push_back(job->GetOccupant());
		}
		for (size_t i = 0; i < occupants.size(); i++) {
			for (size_t j = i + 1; j < occupants.size(); j++) {
				if (GetRandom(100) >= kColleagueChancePercent) continue;
				occupants[i]->AddAcquaintance(occupants[j]->GetName(), RELATIONSHIP_COLLEAGUE);
				RandomizeColleagueRelation(occupants[i], occupants[j]->GetName());
				occupants[j]->AddAcquaintance(occupants[i]->GetName(), RELATIONSHIP_COLLEAGUE);
				RandomizeColleagueRelation(occupants[j], occupants[i]->GetName());
			}
		}
	}
}


using namespace std;

namespace {
	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}
}

void SocietySaveCodec::Save(const Society& society, const Map& map, const Populace& populace, SaveArchive& archive) {
	(void)map;
	ByteWriter w;

	unordered_map<const Citizen*, int> citizenIndex;
	const vector<Citizen*>& citizens = populace.GetCitizens();
	for (size_t i = 0; i < citizens.size(); i++) citizenIndex[citizens[i]] = static_cast<int>(i);
	auto citizenRef = [&](const Citizen* c) {
		if (!c) return -1;
		auto it = citizenIndex.find(c);
		return it != citizenIndex.end() ? it->second : -1;
		};

	auto organizationIds = SaveRefs::LiveIds<OrganizationFactory, OrganizationMod>(society.organizationFactory);
	auto jobIds = SaveRefs::LiveIds<JobFactory, JobMod>(society.jobFactory);

	unordered_map<const Organization*, int> organizationIndex;
	w.U32(static_cast<uint32_t>(society.organizations.size()));
	for (size_t i = 0; i < society.organizations.size(); i++) {
		const Organization* o = society.organizations[i];
		organizationIndex[o] = static_cast<int>(i);
		w.Str(SaveRefs::LookupId(organizationIds, static_cast<const OrganizationMod*>(o->mod)));
		SaveRefs::WriteModState(o->mod, w);
		// mod自己的名字(脚本里$$self.name用的就是它)：读档时重新创建的mod会按计数器拿到新名字，
		// 要把脚本变量改回存档时的名字。
		w.Str(o->mod ? string(o->mod->GetName()) : string());
		w.U32(static_cast<uint32_t>(o->components.size()));
		for (const Component* component : o->components) SaveRefs::WriteComponent(component, w);
		w.U32(static_cast<uint32_t>(o->jobs.size()));
		for (const Job* job : o->jobs) {
			w.Str(SaveRefs::LookupId(jobIds, static_cast<const JobMod*>(job->mod)));
			SaveRefs::WriteModState(job->mod, w);
			w.Str(job->mod ? string(job->mod->GetName()) : string());
			SaveRefs::WriteRoom(job->position, w);
			w.I32(citizenRef(job->occupant));
			w.U8(job->closed ? 1 : 0);
		}
		w.U32(static_cast<uint32_t>(o->shareholders.size()));
		for (const Organization::Shareholder& s : o->shareholders) {
			w.I32(citizenRef(s.citizen));
			w.I64(s.shares);
		}
		w.U8(o->bankrupt ? 1 : 0);
		w.I64(o->totalShares);
		w.I64(o->lastSettledBalance);
		{
			// 岗位计划由mod基类的虚函数写成文本（vacancies的内存始终在mod一侧分配释放）。
			JsonStateWriter vacancyWriter;
			if (o->mod) MOD_CALL(o->mod, o->mod->SaveVacancies(vacancyWriter));
			w.Str(vacancyWriter.Finish().WriteCompact());
		}
	}

	// 同一时刻的条目std::set按Organization*地址排序，换成按(时间, 组织下标, 节点名)排序后写出。
	vector<tuple<Time, int, string>> timers;
	for (const auto& [time, organization, node] : society.organizationTimerSet) {
		auto it = organizationIndex.find(organization);
		timers.emplace_back(time, it != organizationIndex.end() ? it->second : -1, node);
	}
	sort(timers.begin(), timers.end());
	w.U32(static_cast<uint32_t>(timers.size()));
	for (const auto& [time, organization, node] : timers) {
		SaveRefs::WriteTime(time, w);
		w.I32(organization);
		w.Str(node);
	}

	// 账本：城市外、政府余额，再是市民和组织的余额（按下标引用，下标升序）。
	w.I64(society.ledger.outside);
	w.I64(society.ledger.government);
	vector<pair<int, int64_t>> citizenBalances;
	for (const auto& [citizen, balance] : society.ledger.citizens) {
		int index = citizenRef(citizen);
		if (index >= 0) citizenBalances.push_back({ index, balance });
	}
	sort(citizenBalances.begin(), citizenBalances.end());
	w.U32(static_cast<uint32_t>(citizenBalances.size()));
	for (const auto& [index, balance] : citizenBalances) { w.I32(index); w.I64(balance); }
	vector<pair<int, int64_t>> organizationBalances;
	for (const auto& [organization, balance] : society.ledger.organizations) {
		auto it = organizationIndex.find(organization);
		if (it != organizationIndex.end()) organizationBalances.push_back({ it->second, balance });
	}
	sort(organizationBalances.begin(), organizationBalances.end());
	w.U32(static_cast<uint32_t>(organizationBalances.size()));
	for (const auto& [index, balance] : organizationBalances) { w.I32(index); w.I64(balance); }

	w.I32(society.lastMonthKey);

	// 累计流水统计（报表用）。
	for (int64_t total : society.ledger.flowTotals) w.I64(total);
	w.I64(society.ledger.initialInjection);

	// 政府负债簿：天序号、存款（市民下标升序）、国债。
	w.I64(society.treasury.day);
	vector<pair<int, int64_t>> deposits;
	for (const auto& [citizen, amount] : society.treasury.deposits) {
		int index = citizenRef(citizen);
		if (index >= 0) deposits.push_back({ index, amount });
	}
	sort(deposits.begin(), deposits.end());
	w.U32(static_cast<uint32_t>(deposits.size()));
	for (const auto& [index, amount] : deposits) { w.I32(index); w.I64(amount); }
	w.U32(static_cast<uint32_t>(society.treasury.bonds.size()));
	for (const Treasury::Bond& bond : society.treasury.bonds) {
		w.I32(citizenRef(bond.holder));
		w.I64(bond.principal);
		w.I32(bond.rateBp);
		w.I64(bond.maturityDay);
	}

	// 股市行情（组织下标升序）。
	vector<tuple<int, double, double>> quotes;
	for (const auto& [organization, quote] : society.market.quotes) {
		auto it = organizationIndex.find(organization);
		if (it != organizationIndex.end()) quotes.emplace_back(it->second, quote.priceFactor, quote.dividendPerShare);
	}
	sort(quotes.begin(), quotes.end());
	w.U32(static_cast<uint32_t>(quotes.size()));
	for (const auto& [index, factor, dividend] : quotes) { w.I32(index); w.F64(factor); w.F64(dividend); }

	archive.SetBinary(SAVE_SECTION_SOCIETY, VersionOf(SAVE_SECTION_SOCIETY), w.Take());
}

Society* SocietySaveCodec::Load(const SaveArchive& archive, Map& map, Populace& populace,
	const vector<pair<JobExperience*, int>>& pendingOrganizations, string& error) {
	const SaveSection* section = archive.Find(SAVE_SECTION_SOCIETY);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_SOCIETY "'";
		return nullptr;
	}

	try {
		ByteReader r(section->data);
		unique_ptr<Society> guard(new Society());
		Society* society = guard.get();
		const vector<Citizen*>& citizens = populace.GetCitizens();
		auto citizenAt = [&](int index) -> Citizen* {
			return (index >= 0 && index < static_cast<int>(citizens.size())) ? citizens[index] : nullptr;
			};
		// 市民身上记的岗位指向guard持有的Job：失败时guard删Job之前先撤回(改回读之前的值)，否则退回
		// 重新生成社会时RecruitCitizens看到的是悬空的GetJob()。undo声明在guard之后，析构在它之前。
		struct JobUndo {
			vector<pair<Citizen*, Job*>> previous;
			bool released = false;
			~JobUndo() {
				if (released) return;
				for (auto it = previous.rbegin(); it != previous.rend(); ++it) it->first->SetJob(it->second);
			}
		} undo;

		uint32_t organizationCount = r.U32();
		for (uint32_t i = 0; i < organizationCount && !r.Failed(); i++) {
			string id = r.Str();
			// 空Component列表构造：只创建mod和Script，不按Component重新设计岗位(岗位按存档恢复)。
			Organization* o = new Organization(&society->organizationFactory, &society->jobFactory,
				&society->scriptFactory, id, {});
			society->organizations.push_back(o);
			o->SetSocietyIndex(society->organizations.size() - 1);
			if (!SaveRefs::ReadModState(o->mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of organization mod %s.\n", id.c_str());
			string modName = r.Str();
			if (o->script && !modName.empty()) o->script->SetValue("name", ValueType(modName));
			uint32_t componentCount = r.U32();
			for (uint32_t k = 0; k < componentCount && !r.Failed(); k++) {
				if (Component* component = SaveRefs::ReadComponent(map, r)) o->components.push_back(component);
			}
			uint32_t jobCount = r.U32();
			for (uint32_t k = 0; k < jobCount && !r.Failed(); k++) {
				string jobId = r.Str();
				// Job的构造函数要先拿到工位房间，mod状态和名字写在房间引用前面，先暂存。
				int stateVersion = r.I32();
				string stateText = r.Str();
				string jobName = r.Str();
				Room* position = SaveRefs::ReadRoom(map, r);
				Citizen* occupant = citizenAt(r.I32());
				bool closed = r.U8() != 0;
				Job* job = new Job(&society->jobFactory, &society->scriptFactory, jobId, position);
				job->closed = closed;
				o->jobs.push_back(job);
			if (job->GetScript()) job->GetScript()->SetOwnerParent(o);
				if (job->GetScript()) job->GetScript()->SetStableKey(ScriptSaveCodec::JobKey(i, o->jobs.size() - 1));
				if (job->mod && !stateText.empty()) {
					JsonValue root;
					JsonReader reader;
					if (reader.Parse(stateText, root, false)) {
						JsonStateReader stateReader(root, stateVersion);
						MOD_CALL(job->mod, job->mod->LoadState(stateReader));
					}
					else {
						debugf(DebugLevel::Warning, "failed to parse saved state of job mod %s.\n", jobId.c_str());
					}
				}
				if (job->script && !jobName.empty()) job->script->SetValue("name", ValueType(jobName));
				if (occupant) {
					job->SetOccupant(occupant);
					undo.previous.emplace_back(occupant, occupant->GetJob());
					occupant->SetJob(job);
				}
			}
			uint32_t shareholderCount = r.U32();
			for (uint32_t k = 0; k < shareholderCount && !r.Failed(); k++) {
				Citizen* citizen = citizenAt(r.I32());
				int64_t shares = r.I64();
				if (citizen) o->shareholders.push_back({ citizen, shares });
			}
			o->bankrupt = r.U8() != 0;
			o->totalShares = r.I64();
			o->lastSettledBalance = r.I64();
			string vacancyText = r.Str();
			if (o->mod && !vacancyText.empty()) {
				JsonValue vacancyRoot;
				JsonReader vacancyParser;
				if (vacancyParser.Parse(vacancyText, vacancyRoot, false)) {
					JsonStateReader vacancyReader(vacancyRoot, 0);
					MOD_CALL(o->mod, o->mod->LoadVacancies(vacancyReader));
				}
				else {
					debugf(DebugLevel::Warning, "failed to parse saved job plan of organization %s.\n", id.c_str());
				}
			}
		}
		auto organizationAt = [&](int index) -> Organization* {
			return (index >= 0 && index < static_cast<int>(society->organizations.size())) ? society->organizations[index] : nullptr;
			};

		uint32_t timerCount = r.U32();
		for (uint32_t i = 0; i < timerCount && !r.Failed(); i++) {
			Time time = SaveRefs::ReadTime(r);
			Organization* organization = organizationAt(r.I32());
			string node = r.Str();
			if (organization) society->organizationTimerSet.insert({ time, organization, node });
		}

		society->ledger.outside = r.I64();
		society->ledger.government = r.I64();
		uint32_t citizenBalanceCount = r.U32();
		for (uint32_t i = 0; i < citizenBalanceCount && !r.Failed(); i++) {
			int index = r.I32();
			int64_t balance = r.I64();
			if (Citizen* citizen = citizenAt(index)) society->ledger.citizens[citizen] = balance;
		}
		uint32_t organizationBalanceCount = r.U32();
		for (uint32_t i = 0; i < organizationBalanceCount && !r.Failed(); i++) {
			int index = r.I32();
			int64_t balance = r.I64();
			if (Organization* organization = organizationAt(index)) society->ledger.organizations[organization] = balance;
		}

		society->lastMonthKey = r.I32();
		for (int64_t& total : society->ledger.flowTotals) total = r.I64();
		society->ledger.initialInjection = r.I64();

		society->treasury.day = r.I64();
		uint32_t depositCount = r.U32();
		for (uint32_t i = 0; i < depositCount && !r.Failed(); i++) {
			int index = r.I32();
			int64_t amount = r.I64();
			if (Citizen* citizen = citizenAt(index)) society->treasury.deposits[citizen] = amount;
		}
		uint32_t bondCount = r.U32();
		for (uint32_t i = 0; i < bondCount && !r.Failed(); i++) {
			Citizen* holder = citizenAt(r.I32());
			Treasury::Bond bond;
			bond.principal = r.I64();
			bond.rateBp = r.I32();
			bond.maturityDay = r.I64();
			bond.holder = holder;
			if (holder) society->treasury.bonds.push_back(bond);
		}
		uint32_t quoteCount = r.U32();
		for (uint32_t i = 0; i < quoteCount && !r.Failed(); i++) {
			Organization* organization = organizationAt(r.I32());
			Market::Quote quote;
			quote.priceFactor = r.F64();
			quote.dividendPerShare = r.F64();
			if (organization) society->market.quotes[organization] = quote;
		}

		if (r.Failed()) {
			error = "society section is truncated";
			return nullptr;
		}

		for (auto& [experience, index] : pendingOrganizations) {
			if (experience) experience->organization = organizationAt(index);
		}
		undo.released = true;
		return guard.release();
	}
	catch (...) {
		error = "society load failed: " + DescribeCurrentException().ToLine();
		return nullptr;
	}
}


// 社会类请求，见implement.md。


namespace {
	// GET account balance {kind, name} -> {cash, deposit, bond, stock, total}，单位都是分。
	RequestStatus GetAccountBalance(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.society, "society", response);
		Holder holder;
		string error;
		const RequestStatus status = Economy::FindHolder(*context.society, context.map, context.populace, context.player,
			params["kind"].AsString(), params["name"].AsString(), holder, error);
		if (status != RequestStatus::Ok) return Fail(response, status, error);
		const Society::Account account = context.society->AccountOf(holder);
		response["cash"] = static_cast<long long>(account.cash);
		response["deposit"] = static_cast<long long>(account.deposit);
		response["bond"] = static_cast<long long>(account.bond);
		response["stock"] = static_cast<long long>(account.stock);
		response["total"] = static_cast<long long>(account.Total());
		return RequestStatus::Ok;
	}
}

void RegisterSocietyRequests(RequestRoutes& routes) {
	routes.Get("account balance", &GetAccountBalance);
}
