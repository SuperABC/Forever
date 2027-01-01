#include "populace/populace.h"

#include "common/random.h"
#include "common/utility.h"
#include "common/error.h"
#include "story/change.h"

#include "populace/citizen.h"
#include "populace/name.h"
#include "populace/scheduler.h"
#include "populace/experience.h"
#include "populace/kinship.h"
#include "populace/school.h"
#include "common/registry.h"
#include "common/config.h"
#include "society/job.h"
#include "player/player.h"
#include "story/script.h"

#include <cmath>
#include <algorithm>
#include <iterator>
#include <map>
#include <unordered_map>
#include "populace/household.h"
#include "map/room.h"
#include "society/society.h"
#include "common/save.h"
#include <memory>
#include <set>
#include <tuple>
#include <unordered_set>
#include "common/implement.h"
#include <vector>


using namespace std;

namespace {

// LIFE_TYPE/Human：只在模拟期间用，不对外暴露，也不保留进Citizen。
enum LIFE_TYPE : int {
	LIFE_SINGLE,
	LIFE_MARRY,
	LIFE_BIRTH,
	LIFE_DEAD
};

struct Human {
	int idx;
	string name;
	int birth;
	int marry;
	LIFE_TYPE life;
	GENDER_TYPE gender;
	int father;
	int mother;
	int spouse;
	vector<pair<GENDER_TYPE, int>> childs;
};

constexpr int kDatingMinAge = 14;
constexpr int kMarriageMinAge = kAdultAge; // 历史婚姻的硬下限跟统一定义一致；运行时婚配判断直接用kAdultAge

// 亲属关系的RandomizeKinshipRelation、DatingHazardForAge、IsCloseRelative在populace/kinship.cpp(运行时人口推进也用)。
void RandomizeRomanticRelation(Citizen* citizen, const string& otherName) {
	citizen->SetAcquaintanceValue(otherName, RELATION_FAMILIARITY, clamp(GetRandomNormal(0.85f, 0.1f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_RESPECT, clamp(GetRandomNormal(0.6f, 0.2f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_FAVOUR, clamp(GetRandomNormal(0.9f, 0.1f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_TRUST, clamp(GetRandomNormal(0.75f, 0.15f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_COMPETING, clamp(GetRandomNormal(0.1f, 0.1f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_RELIABILITY, clamp(GetRandomNormal(0.75f, 0.15f), 0.0f, 1.0f));
}

void RandomizeClassmateRelation(Citizen* citizen, const string& otherName) {
	citizen->SetAcquaintanceValue(otherName, RELATION_FAMILIARITY, clamp(GetRandomNormal(0.5f, 0.3f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_RESPECT, clamp(GetRandomNormal(0.5f, 0.25f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_FAVOUR, clamp(GetRandomNormal(0.5f, 0.3f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_TRUST, clamp(GetRandomNormal(0.4f, 0.25f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_COMPETING, clamp(GetRandomNormal(0.3f, 0.2f), 0.0f, 1.0f));
	citizen->SetAcquaintanceValue(otherName, RELATION_RELIABILITY, clamp(GetRandomNormal(0.4f, 0.25f), 0.0f, 1.0f));
}

// 是否已经是citizen当前的情人(避免重复选中同一个人)。
bool IsCurrentLoverOf(Citizen* citizen, Citizen* candidate) {
	for (Citizen* lover : citizen->GetCurrentLovers()) {
		if (lover == candidate) return true;
	}
	return false;
}

// 随机找一个满足条件的恋爱/情人对象：异性、atYear时年满kDatingMinAge岁、不是近亲、不是
// citizen自己、不是citizen当前已有的情人。最多尝试若干次随机候选，找不到就返回nullptr，
// 不强行凑数。
Citizen* FindRomanticCandidate(vector<Citizen*>& citizens, Citizen* citizen, int atYear) {
	if (citizens.empty()) return nullptr;
	for (int attempt = 0; attempt < 10; attempt++) {
		Citizen* candidate = citizens[GetRandom(static_cast<int>(citizens.size()))];
		if (candidate == citizen) continue;
		if (candidate->GetGender() == citizen->GetGender()) continue;
		if (candidate->GetAge(atYear) < kDatingMinAge) continue;
		if (IsCloseRelative(citizen, candidate)) continue;
		if (IsCurrentLoverOf(citizen, candidate)) continue;
		return candidate;
	}
	return nullptr;
}

// 兄弟姐妹/配偶反推需要的模拟阶段数据(父母索引/结婚年份)，物化成Citizen后就丢弃，只能
// 在GenerateCitizens函数体内、females/males数组还在作用域内时处理，见populace.md
// "四类人际关系生成"一节。
void GenerateKinshipRelations(vector<Citizen*>& citizens, const vector<Human>& females, const vector<Human>& males) {
	// 配偶的结婚年份——human.marry在模拟阶段已经算好，这里只是转成真实年份原样带出来，
	// 不是重新计算一个结婚时间(一个人只有一个结婚年份，这次不模拟离婚/再婚)。
	unordered_map<Citizen*, int> marriageYearOf;
	for (const Human& human : females) {
		if (human.idx >= 0 && human.spouse >= 0 && static_cast<size_t>(human.spouse) < males.size() &&
			males[human.spouse].idx >= 0) {
			marriageYearOf[citizens[human.idx]] = 2000 + human.marry;
		}
	}
	for (const Human& human : males) {
		if (human.idx >= 0 && human.spouse >= 0 && static_cast<size_t>(human.spouse) < females.size() &&
			females[human.spouse].idx >= 0) {
			marriageYearOf[citizens[human.idx]] = 2000 + human.marry;
		}
	}

	for (Citizen* citizen : citizens) {
		if (Citizen* spouse = citizen->GetSpouse()) {
			if (citizen->GetName() < spouse->GetName()) { // 避免同一对处理两次
				int marriageYear = marriageYearOf[citizen];
				citizen->AddAcquaintance(spouse->GetName(), RELATIONSHIP_KINSHIP);
				RandomizeKinshipRelation(citizen, spouse->GetName());
				citizen->AddExperience(new KinshipExperience(spouse, RELATIVE_SPOUSE, marriageYear));
				spouse->AddAcquaintance(citizen->GetName(), RELATIONSHIP_KINSHIP);
				RandomizeKinshipRelation(spouse, citizen->GetName());
				spouse->AddExperience(new KinshipExperience(citizen, RELATIVE_SPOUSE, marriageYear));
			}
		}
		for (Citizen* child : citizen->GetChildren()) {
			citizen->AddAcquaintance(child->GetName(), RELATIONSHIP_KINSHIP);
			RandomizeKinshipRelation(citizen, child->GetName());
			citizen->AddExperience(new KinshipExperience(child, RELATIVE_CHILD, child->GetBirthYear()));
			child->AddAcquaintance(citizen->GetName(), RELATIONSHIP_KINSHIP);
			RandomizeKinshipRelation(child, citizen->GetName());
			child->AddExperience(new KinshipExperience(citizen, RELATIVE_PARENT, child->GetBirthYear()));
		}
	}

	// 兄弟姐妹——按(father index, mother index)对females/males临时分组，组内两两互相
	// 标记。不持久化"父母是谁"这份数据本身，这个函数结束(GenerateCitizens返回)后
	// females/males就丢弃了。
	map<pair<int, int>, vector<Citizen*>> siblingGroups;
	for (const Human& human : females) {
		if (human.idx >= 0 && human.father >= 0 && human.mother >= 0) {
			siblingGroups[{human.father, human.mother}].push_back(citizens[human.idx]);
		}
	}
	for (const Human& human : males) {
		if (human.idx >= 0 && human.father >= 0 && human.mother >= 0) {
			siblingGroups[{human.father, human.mother}].push_back(citizens[human.idx]);
		}
	}
	for (auto& [key, siblings] : siblingGroups) {
		for (size_t i = 0; i < siblings.size(); i++) {
			for (size_t j = i + 1; j < siblings.size(); j++) {
				Citizen* a = siblings[i];
				Citizen* b = siblings[j];
				int beginYear = max(a->GetBirthYear(), b->GetBirthYear());
				a->AddAcquaintance(b->GetName(), RELATIONSHIP_KINSHIP);
				RandomizeKinshipRelation(a, b->GetName());
				a->AddExperience(new KinshipExperience(b, RELATIVE_SIBLING, beginYear));
				b->AddAcquaintance(a->GetName(), RELATIONSHIP_KINSHIP);
				RandomizeKinshipRelation(b, a->GetName());
				b->AddExperience(new KinshipExperience(a, RELATIVE_SIBLING, beginYear));
			}
		}
	}
}

// 按年份逐年推进的编年模拟生成过去恋爱史，不是"按总跨度套公式一次性算出总段数再切分"——
// 每年是否开始一段新恋情按DatingHazardForAge(当时的年龄)独立判定，年纪越大频率越低。
// 时长用pow(r,4)让持续时间偏短。前任也保留在acquaintances里——"曾经谈过恋爱"本身就是
// 一种认识关系，不因为关系结束就删除。
void GeneratePastRelationships(vector<Citizen*>& citizens, Citizen* citizen, int boundEndYear) {
	int startYear = citizen->GetBirthYear() + kDatingMinAge;

	for (int year = startYear; year < boundEndYear; year++) {
		float hazard = DatingHazardForAge(citizen->GetAge(year));
		if (GetRandom(10000) / 10000.0f >= hazard) continue; // 这一年没有开始新恋情

		int remaining = boundEndYear - year;
		float r = GetRandom(1000) / 1000.0f;
		int duration = 1 + static_cast<int>(powf(r, 4.0f) * remaining);
		duration = min(duration, remaining);
		int begin = year;
		int end = min(begin + duration, boundEndYear);

		Citizen* partner = FindRomanticCandidate(citizens, citizen, begin);
		if (partner) {
			citizen->AddAcquaintance(partner->GetName(), RELATIONSHIP_ROMANTIC);
			RandomizeRomanticRelation(citizen, partner->GetName());
			citizen->AddExperience(new EmotionExperience(partner, begin, end));
			partner->AddAcquaintance(citizen->GetName(), RELATIONSHIP_ROMANTIC);
			RandomizeRomanticRelation(partner, citizen->GetName());
			partner->AddExperience(new EmotionExperience(citizen, begin, end));
		}
		year = end + GetRandom(2); // 恋情(或本次失败的尝试)结束后间隔一段时间，循环末尾还会+1
	}
}

// 生成一个或多个当前情人——同一个人可以同时有多个情人；已婚概率明显低于未婚，且基础
// 概率按DatingHazardForAge随年龄递减(不是常数)——年纪越大，不管已婚未婚，新恋情/婚外情
// 都应该更少见。已婚只尝试一次(不连续叠加多个婚外情人)，未婚最多连续尝试几次。
void TryAddCurrentLovers(vector<Citizen*>& citizens, Citizen* citizen, bool married, int currentYear) {
	constexpr float kMarriedMultiplier = 0.15f; // 已婚情人概率相对同龄未婚大幅降低
	constexpr int kMaxAttemptsMarried = 1;
	constexpr int kMaxAttemptsUnmarried = 3;

	float baseChance = DatingHazardForAge(citizen->GetAge(currentYear));
	float chance = married ? baseChance * kMarriedMultiplier : baseChance;
	int maxAttempts = married ? kMaxAttemptsMarried : kMaxAttemptsUnmarried;

	for (int attempt = 0; attempt < maxAttempts; attempt++) {
		if (GetRandom(10000) / 10000.0f >= chance) break; // 未命中，不再继续尝试

		int minStartYear = citizen->GetBirthYear() + kDatingMinAge;
		for (Experience* experience : citizen->GetExperiences()) {
			if (experience->GetCategory() == RELATIONSHIP_ROMANTIC && !experience->IsOngoing()) {
				minStartYear = max(minStartYear, experience->GetEndYear());
			}
		}
		if (minStartYear >= currentYear) break;
		int startYear = minStartYear + GetRandom(currentYear - minStartYear + 1);

		Citizen* partner = FindRomanticCandidate(citizens, citizen, startYear);
		if (partner) {
			citizen->AddAcquaintance(partner->GetName(), RELATIONSHIP_ROMANTIC);
			RandomizeRomanticRelation(citizen, partner->GetName());
			citizen->AddExperience(new EmotionExperience(partner, startYear));
			partner->AddAcquaintance(citizen->GetName(), RELATIONSHIP_ROMANTIC);
			RandomizeRomanticRelation(partner, citizen->GetName());
			partner->AddExperience(new EmotionExperience(citizen, startYear));
		}

		chance *= 0.5f; // 后续尝试概率递减
	}
}

} // namespace

Populace::Populace() :
	nameFactory(Registry::Get().GetNameFactory()),
	schedulerFactory(Registry::Get().GetSchedulerFactory()),
	scriptFactory(Registry::Get().GetScriptFactory()) {
}

Populace::~Populace() {
	for (Citizen* citizen : citizens) {
		delete citizen;
	}
	for (SchoolClass* schoolClass : schoolClasses) {
		delete schoolClass;
	}
	delete name;
}

void Populace::Init(int accommodation, int workCapacity) {
	CORE_RANDOM_SCOPE("core.populace");
	InitNames();
	// 扰动系数exp(-0.2~0.2)≈0.82~1.22(2026-12-08用户从-0.5~0.5收窄：原来最多1.65倍，大地图上人口波动太大)。
	int target = static_cast<int>(accommodation * expf(GetRandom(1000) / 1000.0f * 0.4f - 0.2f));
	target = min(target, workCapacity); // 工位总容量只封顶，不参与上面的随机采样
	GenerateCitizens(target);
	AssignSchedulers();
	GenerateRomanticRelations();
	GenerateEducations();
	initialPopulation = static_cast<int>(citizens.size());
}

void Populace::InitNames() {
	// name mod dll的发现/注册不在这里做，属于`Registry`全局一次性注册的范围(见
	// Source/Core/common/registry.md)，nameFactory已经是绑定好的引用成员。

	// 取名是单选concept(不是Terrain/Zone/Building那种按优先级/权重多mod叠加)：用配置里启用的那一个。
	// 一个都没启用、或者启用的那个没有dll提供，就没法生成任何市民，属于致命配置错误，直接抛异常，交给
	// AForeverFrameworkActor::BeginPlay()的try/catch统一处理(打日志+退出游戏)。和Map::InitRoadnet同一个处理。
	const string activeId = Config::GetUniqueConceptMod("Names");
	if (activeId.empty()) {
		THROW_EXCEPTION(DataException, "No name mod enabled.\n");
	}
	if (!nameFactory.CheckRegistered(activeId)) {
		THROW_EXCEPTION(DataException, "Name mod '" + activeId + "' is enabled in the config but no loaded dll provides it.\n");
	}
	name = new Name(&nameFactory, activeId);

	// 主线剧情.script的name_reserve字段——剧情作者显式列出脚本里会用到的姓名，在生成
	// 市民之前占位，姓名生成器之后不会再生成同名结果，见name.md"ReserveName"一节。
	for (const string& path : Config::GetMainStoryScriptPaths()) {
		for (const string& reserved : Script::GetNameReserve(path)) {
			name->ReserveName(reserved);
		}
	}
}

string Populace::PickSchedulerId() const {
	CORE_RANDOM_SCOPE("core.populace");
	// 累加所有已注册Scheduler类型的权重建CDF，和Society::Init选Organization类型同一套
	// 算法（society.cpp），用SchedulerFactory::GetPower(id)单个查询建CDF。
	vector<string> ids = schedulerFactory.GetRegisteredIds();
	if (ids.empty()) return string(); // 没有任何调度mod被注册(配置不完整)

	vector<float> weights;
	float total = 0.f;
	for (const string& id : ids) {
		float w = ClampModWeight(schedulerFactory.GetPower(id), "scheduler", id);
		weights.push_back(w);
		total += w;
	}

	if (total > 0.f) {
		float roll = (GetRandom(10000) / 10000.f) * total;
		float acc = 0.f;
		for (size_t i = 0; i < ids.size(); i++) {
			acc += weights[i];
			if (roll <= acc) return ids[i];
		}
	}
	// 所有已注册类型权重都是0时的兜底：退化成均匀随机，保证人人都有Scheduler。声明了保底人数的先排除(权重0+保底N=恰好N个人)，
	// 只剩它们时才用。
	vector<string> candidates;
	for (const string& id : ids) if (schedulerFactory.GetCount(id) <= 0) candidates.push_back(id);
	if (candidates.empty()) candidates = ids;
	return candidates[GetRandom(static_cast<int>(candidates.size()))];
}

void Populace::AssignSchedulers() {
	auto assign = [this](Citizen* citizen, const string& id) {
		citizen->SetScheduler(new Scheduler(&schedulerFactory, &scriptFactory, id, citizen));
		// 开局的市民性别、生日在分配日程之前就由人口模拟定好了(牵涉配偶、亲子、取名)，日程mod指定的性别生日这里不用。
		ResolveAttributes(citizen, 0.f, 0.f, string());
		WriteScriptAge(citizen);
	};
	// 先保证声明了保底人数的scheduler(GetRegisteredIds已按id排序)：各自在符合条件、还没分到的市民里随机抽这么多个。
	for (const string& id : schedulerFactory.GetRegisteredIds()) {
		const int count = schedulerFactory.GetCount(id);
		if (count <= 0) continue;
		vector<Citizen*> eligible;
		for (Citizen* citizen : citizens) {
			if (!citizen || citizen->GetScheduler()) continue;
			if (schedulerFactory.AcceptCitizen(id, citizen->GetAge(currentYear), citizen->GetGender() == GENDER_FEMALE)) eligible.push_back(citizen);
		}
		if (static_cast<int>(eligible.size()) < count) {
			debugf(DebugLevel::Warning, "Scheduler mod %s wants %d citizens but only %d are available.\n", id.c_str(), count, static_cast<int>(eligible.size()));
		}
		CORE_RANDOM_SCOPE("core.populace");
		for (int i = 0; i < count && !eligible.empty(); i++) {
			const size_t pick = static_cast<size_t>(GetRandom(static_cast<int>(eligible.size())));
			assign(eligible[pick], id);
			eligible[pick] = eligible.back();
			eligible.pop_back();
		}
	}
	// 剩下的人按权重抽。
	for (Citizen* citizen : citizens) {
		if (!citizen || citizen->GetScheduler()) continue;
		string selected = PickSchedulerId();
		if (selected.empty()) return;
		assign(citizen, selected);
	}
	for (size_t i = 0; i < citizens.size(); i++) {
		Script* script = citizens[i] && citizens[i]->GetScheduler() ? citizens[i]->GetScheduler()->GetScript() : nullptr;
		if (script) script->SetStableKey(ScriptSaveCodec::SchedulerKey(i));
	}
}

Citizen* Populace::SpawnCitizen(const string& name, GENDER_TYPE gender, int birthYear, int birthMonth, int birthDay,
	const string& schedulerId, const string& avatar) {
	CitizenSpec spec;
	spec.name = name;
	spec.hasGender = true;
	spec.gender = gender;
	spec.birthday = Time(birthYear, birthMonth, birthDay);
	spec.avatar = avatar;
	spec.schedulerId = schedulerId;
	return SpawnCitizen(spec);
}

Citizen* Populace::SpawnCitizen(const CitizenSpec& spec) {
	if (spec.name.empty() || FindCitizenByName(spec.name)) return nullptr;
	// 性别、生日没指定的先放占位，日程建好以后用它声明的补上(日程实例构造时要绑定市民，所以先建市民)。
	Citizen* citizen = new Citizen(spec.name, spec.gender, spec.birthday.IsValid() ? spec.birthday.GetYear() : currentYear,
		spec.birthday.IsValid() ? spec.birthday.GetMonth() : 1, spec.birthday.IsValid() ? spec.birthday.GetDay() : 1);
	string selected = spec.schedulerId.empty() ? PickSchedulerId() : spec.schedulerId;
	Scheduler* scheduler = new Scheduler(&schedulerFactory, &scriptFactory, selected, citizen);
	citizen->SetScheduler(scheduler);
	bool complete = true;
	if (!spec.hasGender) {
		const string gender = scheduler->GetGender();
		if (gender == "male" || gender == "男") citizen->SetGender(GENDER_MALE);
		else if (gender == "female" || gender == "女") citizen->SetGender(GENDER_FEMALE);
		else complete = false;
	}
	if (!spec.birthday.IsValid()) {
		Time birthday;
		if (Time::TryParse(scheduler->GetBirthday(), birthday) && birthday.IsValid()) citizen->SetBirthday(birthday.GetYear(), birthday.GetMonth(), birthday.GetDay());
		else complete = false;
	}
	if (!complete) {
		debugf(DebugLevel::Warning, "Citizen %s has no gender or birthday: neither given nor declared by scheduler mod %s, skipped.\n",
			spec.name.c_str(), selected.c_str());
		delete citizen; // 连同scheduler
		return nullptr;
	}
	ResolveAttributes(citizen, spec.height, spec.weight, spec.avatar);
	WriteScriptAge(citizen);
	citizens.push_back(citizen);
	if (Script* script = scheduler->GetScript()) script->SetStableKey(ScriptSaveCodec::SchedulerKey(citizens.size() - 1));
	return citizen;
}

void Populace::ResolveAttributes(Citizen* citizen, float height, float weight, const string& avatar) const {
	if (!citizen) return;
	Scheduler* scheduler = citizen->GetScheduler();
	if (scheduler) scheduler->SetCitizen();
	if (height <= 0.f && scheduler) height = scheduler->GetHeight();
	if (weight <= 0.f && scheduler) weight = scheduler->GetWeight();
	CORE_RANDOM_SCOPE("core.populace");
	if (height <= 0.f) {
		// 都没指定：按性别的标准身高乘一个随机系数(正态，标准差4%，限制在0.9~1.1)。
		const float factor = min(max(GetRandomNormal(1.f, 0.04f), 0.9f), 1.1f);
		height = Citizen::StandardAdultHeight(citizen->GetGender()) * factor;
	}
	if (weight <= 0.f) {
		// 都没指定：按体重指数算(男21.5、女20.5，标准差2，限制在17~28)，身高用上面定下来的。
		const float bmi = min(max(GetRandomNormal(citizen->GetGender() == GENDER_FEMALE ? 20.5f : 21.5f, 2.f), 17.f), 28.f);
		weight = bmi * (height / 100.f) * (height / 100.f);
	}
	citizen->SetAdultBody(height, weight);
	const string selected = !avatar.empty() ? avatar : (scheduler ? scheduler->GetAvatar() : string());
	if (!selected.empty()) citizen->SetAvatar(selected);
}

Citizen* Populace::SpawnImmigrant(int year) {
	CORE_RANDOM_SCOPE("core.populace");
	constexpr int kMinAge = 20;
	constexpr int kAgeSpan = 26; // 20~45岁
	if (!name) return nullptr;

	GENDER_TYPE gender = GetRandom(2) == 0 ? GENDER_MALE : GENDER_FEMALE;
	int birthYear = year - kMinAge - GetRandom(kAgeSpan);
	int birthMonth = 1 + GetRandom(12);
	int birthDay = 1 + GetRandom(28);
	// 避开所有已有市民(含已死亡/离城的，市民对象不删)；重试用完还撞名就抛异常退出本局，见name.md。
	const string candidate = name->GenerateName(gender == GENDER_MALE, gender == GENDER_FEMALE, true,
		[this](const string& value) { return FindCitizenByName(value) != nullptr; });
	return SpawnCitizen(candidate, gender, birthYear, birthMonth, birthDay, ""); // 只有取名mod返回空串时为nullptr
}

Citizen* Populace::SpawnNewborn(const Citizen* surnameFrom, const Time& birthday) {
	CORE_RANDOM_SCOPE("core.populace");
	if (!name || !surnameFrom) return nullptr;
	GENDER_TYPE gender = GetRandom(2) == 0 ? GENDER_MALE : GENDER_FEMALE;
	string surname = name->GetSurname(surnameFrom->GetName());
	// 出生的孩子不能丢：重试用完还撞名就抛异常退出本局，不返回nullptr让这次生育作废，见name.md。
	const string candidate = name->GenerateName(surname, gender == GENDER_MALE, gender == GENDER_FEMALE, true,
		[this](const string& value) { return FindCitizenByName(value) != nullptr; });
	return SpawnCitizen(candidate, gender, birthday.GetYear(), birthday.GetMonth(), birthday.GetDay(), ""); // 只有取名mod返回空串时为nullptr
}

const vector<Citizen*>& Populace::GetCitizens() const { return citizens; }
int Populace::GetCurrentYear() const { return currentYear; }
void Populace::SetCurrentYear(int year) { currentYear = year; }

void Populace::RefreshScriptAges(const Time& now) {
	for (Citizen* citizen : citizens) {
		Script* script = citizen && citizen->GetScheduler() ? citizen->GetScheduler()->GetScript() : nullptr;
		if (script) script->SetValue("age", ValueType(citizen->GetAge(now)));
	}
}

void Populace::WriteScriptAge(Citizen* citizen) const {
	Script* script = citizen && citizen->GetScheduler() ? citizen->GetScheduler()->GetScript() : nullptr;
	if (!script) return;
	script->SetValue("age", ValueType(hasLastTickTime ? citizen->GetAge(lastTickTime) : citizen->GetAge(currentYear)));
}

bool Populace::HasDueTimers(const Time& currentTime) const {
	return (!jobTimerSet.empty() && std::get<0>(*jobTimerSet.begin()) <= currentTime)
		|| (!schedulerTimerSet.empty() && std::get<0>(*schedulerTimerSet.begin()) <= currentTime);
}

vector<Citizen*> Populace::ConsumeForcedSleepers() {
	vector<Citizen*> out;
	out.swap(forcedSleepers);
	return out;
}

void Populace::Tick(const Time& currentTime, bool crossedDay,
	const function<void(Citizen*, const vector<Change*>&)>& onActions, RequestHandle* request,
	const Citizen* controlled) {
	// 清醒度：**只处理玩家正在操控的那个市民(controlled)**，不遍历全体市民。lastTickTime不存档，读档后第一帧只记时间不算。
	//   换了操控对象：新的那个先按"没被操控期间慢慢恢复"补算到现在(Citizen::RecoverSleepiness，惰性结算)。
	//   之后每个Tick：睡着的到点醒来回满；醒着的按时段的速度往下掉(Citizen::SleepinessDrop)，掉到0就地强制睡下并记进forcedSleepers。
	//   放手的市民结算时间停在最后一次被操控的Tick，以后再被操控时从那里开始恢复。
	//   服务需求(饱食度等)不在这里，见Society::TickPlayerServices。
	// controlled就是本Populace持有的市民(钩子里只是按const传)，这里要改它的清醒度。
	Citizen* current = const_cast<Citizen*>(controlled);
	if (current != sleepTicked) {
		if (current) current->RecoverSleepiness(currentTime);
		sleepTicked = current;
	}
	else if (current && hasLastTickTime) {
		const double seconds = lastTickTime.DifferenceInSeconds(currentTime);
		if (seconds > 0) {
			if (current->IsSleeping()) {
				if (currentTime >= current->GetSleepUntil()) current->WakeUp();
			}
			else {
				current->DropSleepiness(Citizen::SleepinessDrop(lastTickTime, seconds));
				if (current->GetSleepiness() <= 0.f) {
					current->BeginSleep(currentTime, Citizen::kForcedSleepHours);
					forcedSleepers.push_back(current);
				}
			}
		}
		current->SettleSleepiness(currentTime);
	}
	lastTickTime = currentTime;
	hasLastTickTime = true;

	// 跨天刷新脚本里的self.age(过生日的人加一岁)；新开局的第一帧也当成跨天(见AForeverFrameworkActor的bIsFirstTick)，在这里给每个人的脚本写上初值。
	if (crossedDay) RefreshScriptAges(currentTime);

	if (crossedDay) {
		// 死亡/离城的人(IsActive为false)不再排工作和日程的计划，到点的旧计时器也不执行。
		for (Citizen* citizen : citizens) {
			Job* job = citizen->GetJob();
			if (!job || !citizen->IsActive()) continue;
			job->DailyPlan(currentTime, request);
			for (const auto& [node, time] : job->GetPlans()) {
				jobTimerSet.insert({ time, citizen, node });
			}
		}
	}

	int jobCount = 0;
	while (jobCount < kMaxJobTimersPerTick && !jobTimerSet.empty()) {
		auto it = jobTimerSet.begin();
		const auto& [target, citizen, node] = *it;
		if (currentTime < target) break;
		Job* job = citizen->GetJob();
		if (job && citizen->IsActive()) {
			vector<Change*> changes = job->ExecNode(node, request);
			onActions(citizen, changes);
		}
		jobTimerSet.erase(it);
		jobCount++;
	}

	// Scheduler的timer，和上面Job的timer平行，共用onActions回调。
	if (crossedDay) {
		for (Citizen* citizen : citizens) {
			Scheduler* scheduler = citizen->GetScheduler();
			if (!scheduler || !citizen->IsActive()) continue;
			scheduler->DailyPlan(currentTime, request);
			for (const auto& [node, time] : scheduler->GetPlans()) {
				schedulerTimerSet.insert({ time, citizen, node });
			}
		}
	}

	int schedulerCount = 0;
	while (schedulerCount < kMaxSchedulerTimersPerTick && !schedulerTimerSet.empty()) {
		auto it = schedulerTimerSet.begin();
		const auto& [target, citizen, node] = *it;
		if (currentTime < target) break;
		Scheduler* scheduler = citizen->GetScheduler();
		if (scheduler && citizen->IsActive()) {
			vector<Change*> changes = scheduler->ExecNode(node, request);
			onActions(citizen, changes);
		}
		schedulerTimerSet.erase(it);
		schedulerCount++;
	}
}

bool Populace::ApplyChange(const Change* change, const ScriptContext& context) {
	switch (change->GetKind()) {
	case ChangeKind::AddOption: {
		auto* addOption = static_cast<const AddOptionChange*>(change);
		if (!addOption->GetCategory().empty() && addOption->GetCategory() != "citizen") return false; // 指定了别的类别：不是这个域的
		Citizen* target = FindCitizenByName(ToString(EvaluateExpression(addOption->GetName(), context)));
		if (target) target->AddOption(ToString(EvaluateExpression(addOption->GetOption(), context)));
		return true;
	}
	case ChangeKind::RemoveOption: {
		auto* removeOption = static_cast<const RemoveOptionChange*>(change);
		if (!removeOption->GetCategory().empty() && removeOption->GetCategory() != "citizen") return false; // 指定了别的类别：不是这个域的
		Citizen* target = FindCitizenByName(ToString(EvaluateExpression(removeOption->GetName(), context)));
		if (target) target->RemoveOption(ToString(EvaluateExpression(removeOption->GetOption(), context)));
		return true;
	}
	default:
		break;
	}

	// 占位：Populace域目前只认add_option/remove_option。
	return false;
}

Citizen* Populace::FindCitizenByName(const std::string& name) const {
	for (; nameIndexedCount < citizens.size(); nameIndexedCount++) {
		Citizen* citizen = citizens[nameIndexedCount];
		if (citizen) nameIndex.emplace(citizen->GetName(), citizen); // 同名保留最先的
	}
	auto it = nameIndex.find(name);
	return it == nameIndex.end() ? nullptr : it->second;
}

void Populace::GenerateCitizens(int target) {
	CORE_RANDOM_SCOPE("core.populace");
	// 临时男女数组及年表，见populace.md"年表模拟算法"一节。
	vector<Human> females(1, { -1, "", 0, 0, LIFE_DEAD, GENDER_FEMALE, -1, -1, -1, {} });
	vector<Human> males(1, { -1, "", 0, 0, LIFE_DEAD, GENDER_MALE, -1, -1, -1, {} });
	vector<int> maleBirths(4096, -1);
	int currentBirth = 0;
	vector<vector<pair<int, LIFE_TYPE>>> chronology(4096);

	// 姓名全局唯一：这一轮年表里生成过的名字(含之后死掉、没物化成市民的)都记下来，后面生成的避开它们。
	// 重试用完还撞名就抛异常退出(见name.md)。
	unordered_set<string> usedNames;
	const Name::TakenFn taken = [&usedNames](const string& value) { return usedNames.count(value) > 0; };

	// 初始添加100男100女——按性别选对应词库+中性词库永远允许，和下面LIFE_BIRTH事件里
	// "按孩子实际性别选对应词库、中性词库永远允许"的写法一致。
	for (int i = 1; i <= 100; i++) {
		string n = name->GenerateName(false, true, true, taken);
		if (n.empty()) continue;
		usedNames.insert(n);
		females.push_back({ -1, n, GetRandom(20), -1, LIFE_SINGLE, GENDER_FEMALE,
			-1, -1, -1, {} });
		int marryIdx = static_cast<int>(females.size()) - 1;
		int marryYear = females.back().birth + 20 + GetRandom(15);
		if (marryYear >= 0 && marryYear < 4096) {
			chronology[marryYear].emplace_back(marryIdx, LIFE_MARRY);
		}
		int deathYear = females.back().birth + 60 + GetRandom(40);
		if (deathYear >= 0 && deathYear < 4096) {
			chronology[deathYear].emplace_back(marryIdx, LIFE_DEAD);
		}
	}
	for (int i = 1; i <= 100; i++) {
		string n = name->GenerateName(true, false, true, taken);
		if (n.empty()) continue;
		usedNames.insert(n);
		males.push_back({ -1, n, GetRandom(20), -1, LIFE_SINGLE, GENDER_MALE,
			-1, -1, -1, {} });
	}
	sort(males.begin() + 1, males.end(),
		[](const Human& x, const Human& y) { return x.birth < y.birth; });
	maleBirths[0] = 0;
	for (int i = 1; i <= 100; i++) {
		if (males[i].birth > currentBirth) {
			for (int j = currentBirth + 1; j <= males[i].birth && j < 4096; j++) {
				maleBirths[j] = i;
			}
			currentBirth = males[i].birth;
		}
		int deathYear = males[i].birth + 60 + GetRandom(40);
		if (deathYear >= 0 && deathYear < 4096) {
			chronology[deathYear].emplace_back(-i, LIFE_DEAD);
		}
	}

	// 自动迭代繁殖最多4096年，至少跑满100年，之后年份<4096且当前活人数(aliveCount)达到
	// target前继续——是当前还活着的人数，不是累计出生过的人数：出生时+1，死亡事件把活着的
	// 人标成LIFE_DEAD时-1。
	int aliveCount = static_cast<int>(females.size()) - 1 + static_cast<int>(males.size()) - 1;
	int year = 1;
	while (year < 100 || (year < 4096 && aliveCount < target)) {
		for (const auto& [eventIdx, lifeType] : chronology[year]) {
			if (eventIdx >= 0) {
				if (eventIdx >= static_cast<int>(females.size())) {
					continue;
				}
				switch (lifeType) {
				case LIFE_MARRY: {
					int lowId = max(0, females[eventIdx].birth - 10);
					int highId = max(0, females[eventIdx].birth + 5);
					if (lowId >= 4096 || highId >= 4096) break;
					if (maleBirths[lowId] == maleBirths[highId]) break;
					if (maleBirths[highId] == -1) break;
					// 下标0是数组哨兵(名字空、idx=-1)，不是可婚配的真实男性；女性出生年<=10时lowId会落到0，
					// 不排除它就会偶尔把孩子父亲选成哨兵，导致孩子没有姓、也没有父亲关系。
					const int firstCandidate = max(1, maleBirths[lowId]);
					if (firstCandidate >= maleBirths[highId]) break;
					int selectId = -1;
					for (int i = 0; i < 10; i++) {
						int candidate = firstCandidate +
							GetRandom(maleBirths[highId] - firstCandidate);
						if (candidate <= 0 || candidate >= static_cast<int>(males.size()) ||
							males[candidate].spouse >= 0) {
							continue;
						}
						selectId = candidate;
						break;
					}
					if (selectId < 0 || selectId >= static_cast<int>(males.size())) break;
					females[eventIdx].spouse = selectId;
					females[eventIdx].life = LIFE_MARRY;
					females[eventIdx].marry = year;
					males[selectId].spouse = eventIdx;
					males[selectId].life = LIFE_MARRY;
					males[selectId].marry = year;
					int childs = ((GetRandom(8) == 0) ? 0 : (1 + GetRandom(6)));
					int interval = 1 + GetRandom(3);
					for (int i = 0; i < childs; i++) {
						if (year + interval - females[eventIdx].birth > 45) break;
						int birthYear = year + interval;
						if (birthYear >= 0 && birthYear < 4096) {
							chronology[birthYear].emplace_back(eventIdx, LIFE_BIRTH);
						}
						interval += 1 + GetRandom(3);
					}
					break;
				}
				case LIFE_BIRTH: {
					int gender = GetRandom(2);
					// 孩子继承父亲的姓——GetSurname()取姓名的第一个UTF-8字符，父亲是
					// females[eventIdx].spouse这个男性。
					string surname = name->GetSurname(males[females[eventIdx].spouse].name);
					string n = name->GenerateName(surname,
						gender == GENDER_MALE, gender == GENDER_FEMALE, true, taken);
					if (n.empty()) break; // 取名mod返回空串(理论上不会发生)，这次生育事件作废
					usedNames.insert(n);
					if (gender == GENDER_FEMALE) {
						females[eventIdx].childs.emplace_back(GENDER_FEMALE,
							static_cast<int>(females.size()));
						males[females[eventIdx].spouse].childs.emplace_back(GENDER_FEMALE,
							static_cast<int>(females.size()));
						females.push_back({ -1, n, year, -1, LIFE_SINGLE, GENDER_FEMALE,
							females[eventIdx].spouse, eventIdx, -1, {} });
						aliveCount++;
						int newIdx = static_cast<int>(females.size()) - 1;
						if (GetRandom(10) > 0) {
							int marryYear = females.back().birth + 20 + GetRandom(15);
							if (marryYear >= 0 && marryYear < 4096) {
								chronology[marryYear].emplace_back(newIdx, LIFE_MARRY);
							}
						}
						int deathYear = females.back().birth + 60 + GetRandom(40);
						if (deathYear >= 0 && deathYear < 4096) {
							chronology[deathYear].emplace_back(newIdx, LIFE_DEAD);
						}
					}
					else {
						females[eventIdx].childs.emplace_back(GENDER_MALE,
							static_cast<int>(males.size()));
						males[females[eventIdx].spouse].childs.emplace_back(GENDER_MALE,
							static_cast<int>(males.size()));
						males.push_back({ -1, n, year, -1, LIFE_SINGLE, GENDER_MALE,
							females[eventIdx].spouse, eventIdx, -1, {} });
						aliveCount++;
						int newIdx = static_cast<int>(males.size()) - 1;
						if (males.back().birth > currentBirth) {
							for (int j = currentBirth + 1;
								j <= males.back().birth && j < 4096; j++) {
								maleBirths[j] = newIdx;
							}
							currentBirth = males.back().birth;
						}
						int deathYear = males.back().birth + 60 + GetRandom(40);
						if (deathYear >= 0 && deathYear < 4096) {
							chronology[deathYear].emplace_back(-newIdx, LIFE_DEAD);
						}
					}
					break;
				}
				case LIFE_DEAD:
					if (females[eventIdx].life != LIFE_DEAD) aliveCount--;
					females[eventIdx].life = LIFE_DEAD;
					break;
				default:
					break;
				}
			}
			else {
				int maleIdx = -eventIdx;
				if (maleIdx >= 0 && maleIdx < static_cast<int>(males.size())) {
					switch (lifeType) {
					case LIFE_DEAD:
						if (males[maleIdx].life != LIFE_DEAD) aliveCount--;
						males[maleIdx].life = LIFE_DEAD;
						break;
					default:
						break;
					}
				}
			}
		}
		year++;
	}
	currentYear = year + 2000;

	// 只把姓名/性别/生日+配偶/子女链接物化进Citizen——父母/兄弟姐妹等其它血缘关系只在上面
	// 的Human临时结构里用来推进人口数量，这次不保留(Citizen这次的字段范围只到配偶/子女，
	// 见citizen.h；Map::Checkin()要靠配偶/子女判断"一家人要不要搬进同一间"，见
	// populace.md)。只有模拟结束时活着(life != LIFE_DEAD)且额外通过95%存活过滤
	// (GetRandom(20) > 0)的个体才会真正物化成Citizen。生日年份用"2000+模拟内部年份"
	// 的换算。Human.idx记录物化后在citizens里的下标，-1表示没有幸存/物化，下面第二遍
	// 关系登记要用它把Human下标翻译成Citizen*。
	for (size_t i = 1; i < females.size(); i++) {
		if (females[i].life != LIFE_DEAD && GetRandom(20) > 0) {
			int month = 1 + GetRandom(12);
			int day = 1 + GetRandom(Time::DaysInMonth(2000 + females[i].birth, month));
			females[i].idx = static_cast<int>(citizens.size());
			citizens.push_back(new Citizen(females[i].name, GENDER_FEMALE,
				2000 + females[i].birth, month, day));
		}
	}
	for (size_t i = 1; i < males.size(); i++) {
		if (males[i].life != LIFE_DEAD && GetRandom(20) > 0) {
			int month = 1 + GetRandom(12);
			int day = 1 + GetRandom(Time::DaysInMonth(2000 + males[i].birth, month));
			males[i].idx = static_cast<int>(citizens.size());
			citizens.push_back(new Citizen(males[i].name, GENDER_MALE,
				2000 + males[i].birth, month, day));
		}
	}

	// 记录配偶/子女关系——只有配偶/子女双方都幸存物化(idx>=0)才登记，只有一方活下来的
	// 婚姻/亲子关系直接丢弃(没物化的一方本来就没有Citizen*可以指)。
	for (size_t i = 1; i < females.size(); i++) {
		if (females[i].idx < 0) continue;
		Citizen* person = citizens[females[i].idx];
		if (females[i].spouse >= 0 && static_cast<size_t>(females[i].spouse) < males.size() &&
			males[females[i].spouse].idx >= 0) {
			person->SetSpouse(citizens[males[females[i].spouse].idx]);
		}
		for (const auto& [gender, childIdx] : females[i].childs) {
			if (gender == GENDER_FEMALE) {
				if (static_cast<size_t>(childIdx) < females.size() && females[childIdx].idx >= 0)
					person->AddChild(citizens[females[childIdx].idx]);
			}
			else {
				if (static_cast<size_t>(childIdx) < males.size() && males[childIdx].idx >= 0)
					person->AddChild(citizens[males[childIdx].idx]);
			}
		}
	}
	for (size_t i = 1; i < males.size(); i++) {
		if (males[i].idx < 0) continue;
		Citizen* person = citizens[males[i].idx];
		if (males[i].spouse >= 0 && static_cast<size_t>(males[i].spouse) < females.size() &&
			females[males[i].spouse].idx >= 0) {
			person->SetSpouse(citizens[females[males[i].spouse].idx]);
		}
		for (const auto& [gender, childIdx] : males[i].childs) {
			if (gender == GENDER_FEMALE) {
				if (static_cast<size_t>(childIdx) < females.size() && females[childIdx].idx >= 0)
					person->AddChild(citizens[females[childIdx].idx]);
			}
			else {
				if (static_cast<size_t>(childIdx) < males.size() && males[childIdx].idx >= 0)
					person->AddChild(citizens[males[childIdx].idx]);
			}
		}
	}

	// 亲属关系(配偶/子女/兄弟姐妹)——需要用到上面females/males数组里的结婚年份/父母索引，
	// 这些数据物化成Citizen后就丢弃，只能在这两个数组还在作用域内、也就是这个函数体结束
	// 之前处理，见populace.md"四类人际关系生成"一节。
	GenerateKinshipRelations(citizens, females, males);
}

void Populace::GenerateRomanticRelations() {
	CORE_RANDOM_SCOPE("core.populace");
	// 已婚：恋爱开始年份 + 更早的恋爱史 + 婚外情人
	for (Citizen* citizen : citizens) {
		Citizen* spouse = citizen->GetSpouse();
		if (!spouse || citizen->GetName() >= spouse->GetName()) continue; // 避免同一对处理两次

		// 结婚年份直接读GenerateKinshipRelations()已经写好的KinshipExperience(RELATIVE_
		// SPOUSE)，不重新计算——一个人只有一个结婚年份。
		int marriageYear = currentYear;
		for (Experience* experience : citizen->GetExperiences()) {
			if (experience->GetCategory() != RELATIONSHIP_KINSHIP) continue;
			KinshipExperience* kinship = static_cast<KinshipExperience*>(experience);
			if (kinship->GetRelativeType() == RELATIVE_SPOUSE && kinship->GetOther() == spouse) {
				marriageYear = kinship->GetBeginYear();
				break;
			}
		}
		// 防御性下限——模拟阶段的结婚年龄公式(20-34岁)本来就满足18岁以上，这里只是兜底
		// 极端情况，确保"结婚要在双方18岁之后"这条硬约束不会被打破。
		marriageYear = max(marriageYear, max(citizen->GetBirthYear(), spouse->GetBirthYear()) + kMarriageMinAge);

		int datingLowerBound = max(citizen->GetBirthYear(), spouse->GetBirthYear()) + kDatingMinAge;
		int datingStartYear = marriageYear;
		if (marriageYear > datingLowerBound) {
			datingStartYear = datingLowerBound + GetRandom(marriageYear - datingLowerBound);
		}

		citizen->AddExperience(new EmotionExperience(spouse, datingStartYear));
		spouse->AddExperience(new EmotionExperience(citizen, datingStartYear));
		RandomizeRomanticRelation(citizen, spouse->GetName());
		RandomizeRomanticRelation(spouse, citizen->GetName());

		GeneratePastRelationships(citizens, citizen, datingStartYear);
		GeneratePastRelationships(citizens, spouse, datingStartYear);

		// 婚外情人——概率明显低于未婚情形，走同一套TryAddCurrentLovers。
		TryAddCurrentLovers(citizens, citizen, /*married=*/true, currentYear);
		TryAddCurrentLovers(citizens, spouse, /*married=*/true, currentYear);
	}

	// 未婚：当前情人(可以有多个)
	for (Citizen* citizen : citizens) {
		if (citizen->GetSpouse()) continue; // 已婚在上面处理过
		TryAddCurrentLovers(citizens, citizen, /*married=*/false, currentYear);
	}

	// 未婚：更早的恋爱史，跨度截止到最早一个当前情人的开始年份(如果有)或currentYear
	for (Citizen* citizen : citizens) {
		if (citizen->GetSpouse()) continue;
		int boundEndYear = currentYear;
		for (Citizen* lover : citizen->GetCurrentLovers()) {
			for (Experience* experience : citizen->GetExperiences()) {
				if (experience->GetCategory() != RELATIONSHIP_ROMANTIC) continue;
				EmotionExperience* emotion = static_cast<EmotionExperience*>(experience);
				if (emotion->GetOther() == lover) boundEndYear = min(boundEndYear, emotion->GetBeginYear());
			}
		}
		GeneratePastRelationships(citizens, citizen, boundEndYear);
	}
}

void Populace::GenerateEducations() {
	CORE_RANDOM_SCOPE("core.populace");
	constexpr int kElementaryStartAge = 6;
	constexpr int kMiddleStartAge = 12;
	constexpr int kUniversityStartAge = 18;
	constexpr int kElementaryDuration = kMiddleStartAge - kElementaryStartAge; // 6年
	constexpr int kMiddleDuration = kUniversityStartAge - kMiddleStartAge; // 6年
	constexpr int kUniversityDuration = 4;
	constexpr float kUniversityAttendanceRate = 0.5f;
	constexpr int kMaxClassSize = 35;

	// 每个citizen最多3个学历阶段各一条记录：{level, class}
	unordered_map<Citizen*, unordered_map<int, SchoolClass*>> enrollment;
	unordered_map<Citizen*, bool> universityRolled;

	int earliestYear = currentYear;
	for (Citizen* citizen : citizens) {
		earliestYear = min(earliestYear, citizen->GetBirthYear() + kElementaryStartAge);
	}

	auto EnrollInto = [&](Citizen* citizen, EDUCATION_LEVEL level, int year, const char* namePrefix) -> SchoolClass* {
		SchoolClass* target = nullptr;
		for (SchoolClass* schoolClass : schoolClasses) {
			if (schoolClass->GetLevel() == level && schoolClass->GetStartYear() == year &&
				static_cast<int>(schoolClass->GetStudents().size()) < kMaxClassSize) {
				target = schoolClass;
				break;
			}
		}
		if (!target) {
			int sameLevelCount = 0;
			for (SchoolClass* schoolClass : schoolClasses) {
				if (schoolClass->GetLevel() == level) sameLevelCount++;
			}
			target = new SchoolClass(namePrefix + to_string(sameLevelCount + 1), level, year);
			schoolClasses.push_back(target);
		}
		target->AddStudent(citizen);
		enrollment[citizen][static_cast<int>(level)] = target;
		return target;
	};

	// 按年份正序推进，逐年判断谁该入学/升学/是否摇号上大学——已经毕业的人自然是模拟推进
	// 到他们毕业那年就不再变化，正在上学的人自然是推进到currentYear时还卡在某个阶段中间，
	// 一套年份循环天然同时覆盖两种情况，见populace.md"四类人际关系生成"一节。
	for (int year = earliestYear; year <= currentYear; year++) {
		for (Citizen* citizen : citizens) {
			int age = citizen->GetAge(year);
			if (age == kElementaryStartAge) {
				EnrollInto(citizen, EDUCATION_ELEMENTARY, year, "第");
			}
			else if (age == kMiddleStartAge && enrollment[citizen].count(EDUCATION_ELEMENTARY)) {
				EnrollInto(citizen, EDUCATION_MIDDLE, year, "第");
			}
			else if (age == kUniversityStartAge && enrollment[citizen].count(EDUCATION_MIDDLE) &&
				!universityRolled[citizen]) {
				universityRolled[citizen] = true;
				if (GetRandom(1000) / 1000.0f < kUniversityAttendanceRate) {
					EnrollInto(citizen, EDUCATION_UNIVERSITY, year, "第");
				}
			}
		}
	}

	// 每个citizen自己的EducationExperience(一对多里"一"的那一份) + 最后一次毕业年份
	for (Citizen* citizen : citizens) {
		int lastGraduationYear = -1;
		for (const auto& [levelInt, schoolClass] : enrollment[citizen]) {
			int duration = kElementaryDuration;
			if (levelInt == EDUCATION_MIDDLE) duration = kMiddleDuration;
			else if (levelInt == EDUCATION_UNIVERSITY) duration = kUniversityDuration;
			int graduationYear = schoolClass->GetStartYear() + duration;
			citizen->AddExperience(new EducationExperience(schoolClass, schoolClass->GetStartYear(), graduationYear));
			if (graduationYear <= currentYear) {
				lastGraduationYear = max(lastGraduationYear, graduationYear);
			}
		}
		citizen->SetLastGraduationYear(lastGraduationYear);
	}

	// 同学关系——从EducationExperience派生出的一对多数据，全班互相认识。
	for (SchoolClass* schoolClass : schoolClasses) {
		const vector<Citizen*>& students = schoolClass->GetStudents();
		for (size_t i = 0; i < students.size(); i++) {
			for (size_t j = i + 1; j < students.size(); j++) {
				students[i]->AddAcquaintance(students[j]->GetName(), RELATIONSHIP_CLASSMATE);
				RandomizeClassmateRelation(students[i], students[j]->GetName());
				students[j]->AddAcquaintance(students[i]->GetName(), RELATIONSHIP_CLASSMATE);
				RandomizeClassmateRelation(students[j], students[i]->GetName());
			}
		}
	}
}


using namespace std;

namespace {
	enum ExperienceKind : uint8_t {
		EXPERIENCE_PLAIN = 0,
		EXPERIENCE_KINSHIP = 1,
		EXPERIENCE_EMOTION = 2,
		EXPERIENCE_EDUCATION = 3,
		EXPERIENCE_JOB = 4,
	};

	constexpr int kPersonalityCount = PERSONALITY_PERCEPTION + 1;
	constexpr int kRelationCount = RELATION_RELIABILITY + 1;

	vector<string> SortedNames(const unordered_map<string, Relation>& m) {
		vector<string> keys;
		keys.reserve(m.size());
		for (auto& [k, _] : m) keys.push_back(k);
		sort(keys.begin(), keys.end());
		return keys;
	}

	template <typename T>
	vector<T> SortedSet(const unordered_set<T>& s) {
		vector<T> v(s.begin(), s.end());
		sort(v.begin(), v.end());
		return v;
	}

	void WriteStrings(const vector<string>& v, ByteWriter& w) {
		w.U32(static_cast<uint32_t>(v.size()));
		for (const string& s : v) w.Str(s);
	}
	vector<string> ReadStrings(ByteReader& r) {
		vector<string> v(r.U32());
		for (string& s : v) s = r.Str();
		return v;
	}

	int VersionOf(const char* name) {
		for (const SaveSectionVersion& v : GetSaveSectionVersions()) {
			if (string(v.name) == name) return v.current;
		}
		return 1;
	}
}

void PopulaceSaveCodec::Save(const Populace& populace, const Map& map, const Society* society, SaveArchive& archive) {
	ByteWriter w;

	unordered_map<const Citizen*, int> citizenIndex;
	for (size_t i = 0; i < populace.citizens.size(); i++) citizenIndex[populace.citizens[i]] = static_cast<int>(i);
	auto citizenRef = [&](const Citizen* c) {
		if (!c) return -1;
		auto it = citizenIndex.find(c);
		return it != citizenIndex.end() ? it->second : -1;
		};
	unordered_map<const SchoolClass*, int> classIndex;
	for (size_t i = 0; i < populace.schoolClasses.size(); i++) classIndex[populace.schoolClasses[i]] = static_cast<int>(i);
	unordered_map<const Organization*, int> organizationIndex;
	if (society) {
		const vector<Organization*>& organizations = society->GetOrganizations();
		for (size_t i = 0; i < organizations.size(); i++) organizationIndex[organizations[i]] = static_cast<int>(i);
	}

	w.I32(populace.currentYear);
	w.I32(populace.initialPopulation);

	// 取名器：注册id + 占位名(已经用掉/剧情保留的名字，之后新生成的市民不会重名)。
	const Name* name = populace.name;
	w.U8(name ? 1 : 0);
	if (name) {
		auto nameIds = SaveRefs::LiveIds<NameFactory, NameMod>(populace.nameFactory);
		w.Str(SaveRefs::LookupId(nameIds, static_cast<const NameMod*>(name->mod)));
		SaveRefs::WriteModState(name->mod, w);
		WriteStrings(SortedSet(name->reserve), w);
	}

	auto schedulerIds = SaveRefs::LiveIds<SchedulerFactory, SchedulerMod>(populace.schedulerFactory);

	// 第一遍：市民自身的字段(不含指向别的市民/班级/组织的引用)。
	w.U32(static_cast<uint32_t>(populace.citizens.size()));
	for (const Citizen* c : populace.citizens) {
		w.Str(c->name);
		w.I32(static_cast<int>(c->gender));
		w.I32(c->birthYear); w.I32(c->birthMonth); w.I32(c->birthDay);
		for (int i = 0; i < kPersonalityCount; i++) w.F32(c->personality[static_cast<PERSONALITY_TYPE>(i)]);
		w.U32(static_cast<uint32_t>(c->acquaintances.size()));
		for (const string& other : SortedNames(c->acquaintances)) {
			const Relation& relation = c->acquaintances.at(other);
			w.Str(other);
			w.I32(static_cast<int>(relation.category));
			for (int i = 0; i < kRelationCount; i++) w.F32(relation[static_cast<RELATION_TYPE>(i)]);
		}
		w.I32(c->lastGraduationYear);
		SaveRefs::WriteRoom(c->room, w);
		SaveRefs::WriteRoom(c->currentRoom, w);
		w.U8(c->hasPosition ? 1 : 0);
		w.F32(c->posX); w.F32(c->posY); w.F32(c->posZ);
		w.F32(c->health);
		w.F32(c->maxHealth);
		w.U8(c->isDead ? 1 : 0);
		WriteStrings(c->options, w);
		const Scheduler* scheduler = c->scheduler;
		w.U8(scheduler ? 1 : 0);
		if (scheduler) {
			w.Str(SaveRefs::LookupId(schedulerIds, static_cast<const SchedulerMod*>(scheduler->mod)));
			SaveRefs::WriteModState(scheduler->mod, w);
		}
		// 头像。
		w.Str(c->avatar);
		w.I32(c->avatarIndex);
		w.F32(c->sleepiness);
		w.U8(c->sleeping ? 1 : 0);
		SaveRefs::WriteTime(c->sleepUntil, w);
		SaveRefs::WriteTime(c->sleepinessTime, w);
		// 服务需求：大类 -> 需求值，std::map按键排序写。
		w.U32(static_cast<uint32_t>(c->serviceDemand.size()));
		for (const auto& [category, demand] : c->serviceDemand) {
			w.Str(category);
			w.F32(demand);
		}
		w.U8(c->departed ? 1 : 0);
		// 即时行进状态和"是否已实例化"(追加在记录最后，按项目约定没升段版本)：路径首点是当前位置，
		// 读档后沿同一条路继续走；wasSpawned让UE侧读档后先把这些市民生成出来，见citizen.md。
		w.U8(c->wasSpawned ? 1 : 0);
		bool walking = c->IsWalking();
		w.U8(walking ? 1 : 0);
		if (walking) {
			SaveRefs::WriteRoom(c->walkDestination, w);
			w.F32(c->walkSpeed);
			w.U32(static_cast<uint32_t>(c->walkPath.size()));
			for (const Citizen::WalkPoint& point : c->walkPath) { w.F32(point.x); w.F32(point.y); w.F32(point.z); }
		}
		// 行走实例化概率和当前这趟的抽签结果(追加在记录最后，按项目约定没升段版本)。
		w.F32(c->walkInstantiateProbability);
		w.U8(c->walkInstantiable ? 1 : 0);
		w.F32(c->walkSpeedScale);
		w.F32(c->walkSpeedJitter);
		w.Str(c->fleeFrom);
		// 绿化区：当前所在的圆，以及行进目的地是绿化区时的目的地(追加在记录最后，按项目约定没升段版本)。
		SaveRefs::WriteGreen(map, c->currentGreen, w);
		w.I32(c->currentGreenCircle);
		SaveRefs::WriteGreen(map, c->walkGreen, w);
		w.I32(c->walkGreenCircle);
		// 运行时人口推进的生育/搬出状态(追加在记录最后，按项目约定没升段版本)，见demography.md。
		SaveRefs::WriteTime(c->pregnancyDue, w);
		SaveRefs::WriteTime(c->lastBirth, w);
		w.U8(c->pendingMoveOut ? 1 : 0);
		// 被剧情移除(remove_npc，追加在记录最后，按项目约定没升段版本)。
		w.U8(c->removed ? 1 : 0);
		w.U8(c->inSimulation ? 1 : 0);
		// 成年身高体重(追加在记录最后，按项目约定没升段版本)。
		w.F32(c->adultHeight);
		w.F32(c->adultWeight);
		// 尸体还在不在世界里和它的朝向(追加在记录最后，按项目约定没升段版本)；位置就是上面的hasPosition/posX/Y/Z。
		w.U8(c->corpse ? 1 : 0);
		w.F32(c->corpseYaw);
	}

	// 班级。
	w.U32(static_cast<uint32_t>(populace.schoolClasses.size()));
	for (const SchoolClass* schoolClass : populace.schoolClasses) {
		w.Str(schoolClass->GetSchoolName());
		w.I32(static_cast<int>(schoolClass->GetLevel()));
		w.I32(schoolClass->GetStartYear());
		const vector<Citizen*>& students = schoolClass->GetStudents();
		w.U32(static_cast<uint32_t>(students.size()));
		for (const Citizen* student : students) w.I32(citizenRef(student));
	}

	// 第二遍：市民之间/市民到班级、组织的引用。
	for (const Citizen* c : populace.citizens) {
		w.I32(citizenRef(c->spouse));
		w.U32(static_cast<uint32_t>(c->children.size()));
		for (const Citizen* child : c->children) w.I32(citizenRef(child));
		w.U32(static_cast<uint32_t>(c->experiences.size()));
		for (const Experience* e : c->experiences) {
			uint8_t kind = EXPERIENCE_PLAIN;
			if (dynamic_cast<const KinshipExperience*>(e)) kind = EXPERIENCE_KINSHIP;
			else if (dynamic_cast<const EmotionExperience*>(e)) kind = EXPERIENCE_EMOTION;
			else if (dynamic_cast<const EducationExperience*>(e)) kind = EXPERIENCE_EDUCATION;
			else if (dynamic_cast<const JobExperience*>(e)) kind = EXPERIENCE_JOB;
			w.U8(kind);
			w.I32(static_cast<int>(e->GetCategory()));
			w.I32(e->GetBeginYear());
			w.I32(e->GetEndYear());
			switch (kind) {
			case EXPERIENCE_KINSHIP: {
				auto* k = static_cast<const KinshipExperience*>(e);
				w.I32(citizenRef(k->GetOther()));
				w.I32(static_cast<int>(k->GetRelativeType()));
				break;
			}
			case EXPERIENCE_EMOTION:
				w.I32(citizenRef(static_cast<const EmotionExperience*>(e)->GetOther()));
				break;
			case EXPERIENCE_EDUCATION: {
				auto it = classIndex.find(static_cast<const EducationExperience*>(e)->GetSchoolClass());
				w.I32(it != classIndex.end() ? it->second : -1);
				break;
			}
			case EXPERIENCE_JOB: {
				auto it = organizationIndex.find(static_cast<const JobExperience*>(e)->GetOrganization());
				w.I32(it != organizationIndex.end() ? it->second : -1);
				break;
			}
			default:
				break;
			}
		}
	}

	// Job/Scheduler定时器。std::set同一时刻的条目按Citizen*地址排序，地址每次运行都不同，
	// 所以换成按(时间, 市民下标, 节点名)排序后写出，保证写出的字节稳定。
	auto writeTimers = [&](const set<tuple<Time, Citizen*, string>>& timers) {
		vector<tuple<Time, int, string>> sorted;
		sorted.reserve(timers.size());
		for (const auto& [time, citizen, node] : timers) sorted.emplace_back(time, citizenRef(citizen), node);
		sort(sorted.begin(), sorted.end());
		w.U32(static_cast<uint32_t>(sorted.size()));
		for (const auto& [time, citizen, node] : sorted) {
			SaveRefs::WriteTime(time, w);
			w.I32(citizen);
			w.Str(node);
		}
		};
	writeTimers(populace.jobTimerSet);
	writeTimers(populace.schedulerTimerSet);

	// 市民和地图之间的归属(地图段只存了stated，owner/households/occupants指向市民，放在人口段)。
	vector<string> zoneNames;
	for (auto& [zoneName, zone] : map.GetZones()) zoneNames.push_back(zoneName);
	sort(zoneNames.begin(), zoneNames.end());
	w.U32(static_cast<uint32_t>(zoneNames.size()));
	for (const string& zoneName : zoneNames) {
		w.Str(zoneName);
		w.I32(citizenRef(map.GetZone(zoneName)->GetOwner()));
	}
	vector<string> buildingNames;
	for (auto& [buildingName, building] : map.GetBuildings()) buildingNames.push_back(buildingName);
	sort(buildingNames.begin(), buildingNames.end());
	w.U32(static_cast<uint32_t>(buildingNames.size()));
	for (const string& buildingName : buildingNames) {
		const Building* building = map.GetBuilding(buildingName);
		w.Str(buildingName);
		w.I32(citizenRef(building->GetOwner()));
		const vector<Room*>& rooms = building->GetRooms();
		w.U32(static_cast<uint32_t>(rooms.size()));
		for (const Room* room : rooms) {
			w.I32(citizenRef(room->GetOwner()));
			w.U32(static_cast<uint32_t>(room->GetHouseholds().size()));
			for (const Household* household : room->GetHouseholds()) {
				w.U32(static_cast<uint32_t>(household->GetMembers().size()));
				for (const Citizen* member : household->GetMembers()) w.I32(citizenRef(member));
			}
			w.U32(static_cast<uint32_t>(room->GetOccupants().size()));
			for (const Citizen* occupant : room->GetOccupants()) w.I32(citizenRef(occupant));
		}
	}

	archive.SetBinary(SAVE_SECTION_POPULACE, VersionOf(SAVE_SECTION_POPULACE), w.Take());
}

Populace* PopulaceSaveCodec::Load(const SaveArchive& archive, Map& map,
	vector<pair<JobExperience*, int>>& outPendingOrganizations, string& error) {
	outPendingOrganizations.clear();
	const SaveSection* section = archive.Find(SAVE_SECTION_POPULACE);
	if (!section) {
		error = "the save has no section '" SAVE_SECTION_POPULACE "'";
		return nullptr;
	}

	try {
		ByteReader r(section->data);
		// 失败路径由guard析构整个Populace(含已读入的市民/班级/Name)，成功才release。
		unique_ptr<Populace> guard(new Populace());
		Populace* populace = guard.get();
		populace->currentYear = r.I32();
		populace->initialPopulation = r.I32();

		if (r.U8() != 0) {
			string nameId = r.Str();
			if (!populace->nameFactory.CheckRegistered(nameId)) {
				error = "name mod '" + nameId + "' is not available";
				outPendingOrganizations.clear();
				return nullptr;
			}
			populace->name = new Name(&populace->nameFactory, nameId);
			if (!SaveRefs::ReadModState(populace->name->mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of name mod %s.\n", nameId.c_str());
			for (const string& reserved : ReadStrings(r)) populace->name->reserve.insert(reserved);
		}

		uint32_t citizenCount = r.U32();
		vector<Citizen*>& citizens = populace->citizens;
		for (uint32_t i = 0; i < citizenCount && !r.Failed(); i++) {
			string citizenName = r.Str();
			GENDER_TYPE gender = static_cast<GENDER_TYPE>(r.I32());
			int birthYear = r.I32(), birthMonth = r.I32(), birthDay = r.I32();
			Citizen* c = new Citizen(citizenName, gender, birthYear, birthMonth, birthDay);
			citizens.push_back(c);
			for (int k = 0; k < kPersonalityCount; k++) c->personality[static_cast<PERSONALITY_TYPE>(k)] = r.F32();
			uint32_t acquaintanceCount = r.U32();
			for (uint32_t k = 0; k < acquaintanceCount && !r.Failed(); k++) {
				string other = r.Str();
				RELATIONSHIP_CATEGORY category = static_cast<RELATIONSHIP_CATEGORY>(r.I32());
				Relation relation(category);
				for (int m = 0; m < kRelationCount; m++) relation[static_cast<RELATION_TYPE>(m)] = r.F32();
				c->acquaintances.insert_or_assign(other, relation);
			}
			c->lastGraduationYear = r.I32();
			// 住处：lot/zone/building按Map::Checkin同一套规则从房间推出来。
			c->room = SaveRefs::ReadRoom(map, r);
			c->currentRoom = SaveRefs::ReadRoom(map, r);
			if (c->room) {
				Building* building = c->room->GetParentBuilding();
				c->building = building;
				if (building) {
					c->zone = building->GetParentZone();
					c->lot = building->GetParentLot();
				}
			}
			c->hasPosition = r.U8() != 0;
			c->posX = r.F32(); c->posY = r.F32(); c->posZ = r.F32();
			c->health = r.F32();
			c->maxHealth = r.F32();
			c->isDead = r.U8() != 0;
			// options(剧情脚本加的交互选项)：读档跳过game_start广播，按存档恢复。
			vector<string> options = ReadStrings(r);
			c->options = options;
			if (r.U8() != 0) {
				string schedulerId = r.Str();
				c->scheduler = new Scheduler(&populace->schedulerFactory, &populace->scriptFactory, schedulerId, c);
				if (!SaveRefs::ReadModState(c->scheduler->mod, r)) debugf(DebugLevel::Warning, "failed to parse saved state of scheduler mod %s.\n", schedulerId.c_str());
				if (c->scheduler->GetScript()) c->scheduler->GetScript()->SetStableKey(ScriptSaveCodec::SchedulerKey(i));
			}
			// 头像。
			c->avatar = r.Str();
			c->avatarIndex = r.I32();
			c->sleepiness = r.F32();
			c->sleeping = r.U8() != 0;
			c->sleepUntil = SaveRefs::ReadTime(r);
			c->sleepinessTime = SaveRefs::ReadTime(r);
			const uint32_t demandCount = r.U32();
			for (uint32_t k = 0; k < demandCount; k++) {
				string category = r.Str();
				c->serviceDemand[category] = r.F32();
			}
			c->departed = r.U8() != 0;
			c->wasSpawned = r.U8() != 0;
			// 行进目的地可能是房间或绿化区(绿化区的在记录最后读到，所以BeginWalk推迟到下面)。
			bool savedWalking = r.U8() != 0;
			Room* walkRoom = nullptr;
			float walkSpeedSaved = 0.f;
			vector<Citizen::WalkPoint> walkPathSaved;
			if (savedWalking) {
				walkRoom = SaveRefs::ReadRoom(map, r);
				walkSpeedSaved = r.F32();
				uint32_t pointCount = r.U32();
				for (uint32_t k = 0; k < pointCount && !r.Failed(); k++) {
					Citizen::WalkPoint point;
					point.x = r.F32(); point.y = r.F32(); point.z = r.F32();
					walkPathSaved.push_back(point);
				}
			}
			c->walkInstantiateProbability = r.F32();
			c->walkInstantiable = r.U8() != 0;
			c->walkSpeedScale = r.F32();
			c->walkSpeedJitter = r.F32();
			c->fleeFrom = r.Str();
			c->currentGreen = SaveRefs::ReadGreen(map, r);
			c->currentGreenCircle = r.I32();
			if (!c->currentGreen) c->currentGreenCircle = -1;
			Green* walkGreenSaved = SaveRefs::ReadGreen(map, r);
			int walkGreenCircleSaved = r.I32();
			c->pregnancyDue = SaveRefs::ReadTime(r);
			c->lastBirth = SaveRefs::ReadTime(r);
			c->pendingMoveOut = r.U8() != 0;
			c->removed = r.U8() != 0;
			c->inSimulation = r.U8() != 0;
			c->adultHeight = r.F32();
			c->adultWeight = r.F32();
			c->corpse = r.U8() != 0;
			c->corpseYaw = r.F32();
			if (savedWalking && !r.Failed()) {
				// 起算时间先记0，UE侧GenerateCitizens再用RebaseWalk对齐到当前游戏时钟。
				if (walkGreenSaved) c->BeginWalkToGreen(walkPathSaved, walkGreenSaved, walkGreenCircleSaved, 0.0, walkSpeedSaved);
				else c->BeginWalk(walkPathSaved, walkRoom, 0.0, walkSpeedSaved);
				// BeginWalk会清currentGreen(出发=离开)，读档的状态里正在走的人本来就没有currentGreen，无需还原。
			}
		}
		auto citizenAt = [&](int index) -> Citizen* {
			return (index >= 0 && index < static_cast<int>(citizens.size())) ? citizens[index] : nullptr;
			};

		uint32_t classCount = r.U32();
		for (uint32_t i = 0; i < classCount && !r.Failed(); i++) {
			string schoolName = r.Str();
			EDUCATION_LEVEL level = static_cast<EDUCATION_LEVEL>(r.I32());
			int startYear = r.I32();
			SchoolClass* schoolClass = new SchoolClass(schoolName, level, startYear);
			populace->schoolClasses.push_back(schoolClass);
			uint32_t students = r.U32();
			for (uint32_t k = 0; k < students && !r.Failed(); k++) {
				if (Citizen* student = citizenAt(r.I32())) schoolClass->AddStudent(student);
			}
		}
		auto classAt = [&](int index) -> SchoolClass* {
			return (index >= 0 && index < static_cast<int>(populace->schoolClasses.size())) ? populace->schoolClasses[index] : nullptr;
			};

		for (Citizen* c : citizens) {
			if (r.Failed()) break;
			c->spouse = citizenAt(r.I32());
			uint32_t childCount = r.U32();
			for (uint32_t k = 0; k < childCount && !r.Failed(); k++) {
				if (Citizen* child = citizenAt(r.I32())) c->children.push_back(child);
			}
			uint32_t experienceCount = r.U32();
			for (uint32_t k = 0; k < experienceCount && !r.Failed(); k++) {
				uint8_t kind = r.U8();
				RELATIONSHIP_CATEGORY category = static_cast<RELATIONSHIP_CATEGORY>(r.I32());
				int beginYear = r.I32();
				int endYear = r.I32();
				Experience* e = nullptr;
				switch (kind) {
				case EXPERIENCE_KINSHIP: {
					Citizen* other = citizenAt(r.I32());
					RELATIVE_TYPE relativeType = static_cast<RELATIVE_TYPE>(r.I32());
					e = new KinshipExperience(other, relativeType, beginYear);
					break;
				}
				case EXPERIENCE_EMOTION:
					e = new EmotionExperience(citizenAt(r.I32()), beginYear, endYear);
					break;
				case EXPERIENCE_EDUCATION:
					e = new EducationExperience(classAt(r.I32()), beginYear, endYear);
					break;
				case EXPERIENCE_JOB: {
					int organizationIndex = r.I32();
					JobExperience* job = new JobExperience(nullptr, beginYear, endYear);
					outPendingOrganizations.emplace_back(job, organizationIndex);
					e = job;
					break;
				}
				default:
					e = new Experience(category, beginYear, endYear);
					break;
				}
				c->experiences.push_back(e);
			}
		}

		auto readTimers = [&](set<tuple<Time, Citizen*, string>>& timers) {
			uint32_t n = r.U32();
			for (uint32_t i = 0; i < n && !r.Failed(); i++) {
				Time time = SaveRefs::ReadTime(r);
				Citizen* citizen = citizenAt(r.I32());
				string node = r.Str();
				if (citizen) timers.insert({ time, citizen, node });
			}
			};
		readTimers(populace->jobTimerSet);
		readTimers(populace->schedulerTimerSet);

		// 下面这些写在地图对象上(房主、住户、在场的人)，指向guard持有的市民：失败时guard删市民之前
		// 先由undo撤回，否则地图上留着悬空指针，退回重新生成人口时Map::Checkin会接着往上加。
		// undo声明在guard之后，析构在它之前。
		struct MapWriteUndo {
			vector<pair<Zone*, Citizen*>> zoneOwners;         // 改之前的房主
			vector<pair<Building*, Citizen*>> buildingOwners;
			vector<pair<Room*, Citizen*>> roomOwners;
			vector<pair<Room*, Citizen*>> residents;
			vector<pair<Room*, Citizen*>> occupants;
			bool released = false;
			~MapWriteUndo() {
				if (released) return;
				for (auto& [room, citizen] : occupants) room->RemoveOccupant(citizen);
				for (auto& [room, citizen] : residents) room->RemoveResident(citizen);
				for (auto it = roomOwners.rbegin(); it != roomOwners.rend(); ++it) it->first->SetOwner(it->second);
				for (auto it = buildingOwners.rbegin(); it != buildingOwners.rend(); ++it) it->first->SetOwner(it->second);
				for (auto it = zoneOwners.rbegin(); it != zoneOwners.rend(); ++it) it->first->SetOwner(it->second);
			}
		} undo;

		uint32_t zoneCount = r.U32();
		for (uint32_t i = 0; i < zoneCount && !r.Failed(); i++) {
			string zoneName = r.Str();
			Citizen* owner = citizenAt(r.I32());
			if (Zone* zone = map.GetZone(zoneName)) {
				undo.zoneOwners.emplace_back(zone, zone->GetOwner());
				zone->SetOwner(owner);
			}
		}
		uint32_t buildingCount = r.U32();
		for (uint32_t i = 0; i < buildingCount && !r.Failed(); i++) {
			string buildingName = r.Str();
			Citizen* owner = citizenAt(r.I32());
			Building* building = map.GetBuilding(buildingName);
			if (building) {
				undo.buildingOwners.emplace_back(building, building->GetOwner());
				building->SetOwner(owner);
			}
			uint32_t roomCount = r.U32();
			for (uint32_t k = 0; k < roomCount && !r.Failed(); k++) {
				Room* room = (building && k < building->GetRooms().size()) ? building->GetRooms()[k] : nullptr;
				Citizen* roomOwner = citizenAt(r.I32());
				if (room) {
					undo.roomOwners.emplace_back(room, room->GetOwner());
					room->SetOwner(roomOwner);
				}
				uint32_t households = r.U32();
				for (uint32_t m = 0; m < households && !r.Failed(); m++) {
					// 有第一个成员才建户：空户撤回不掉(Room::RemoveResident只在户空时删户)，正常存档里也没有空户。
					Household* household = nullptr;
					uint32_t members = r.U32();
					for (uint32_t n = 0; n < members && !r.Failed(); n++) {
						Citizen* member = citizenAt(r.I32());
						if (room && member) {
							if (!household) household = room->AddHousehold();
							household->AddMember(member);
							member->SetHousehold(household);
							undo.residents.emplace_back(room, member);
						}
					}
				}
				uint32_t occupants = r.U32();
				for (uint32_t m = 0; m < occupants && !r.Failed(); m++) {
					Citizen* occupant = citizenAt(r.I32());
					if (room && occupant) {
						room->AddOccupant(occupant);
						undo.occupants.emplace_back(room, occupant);
					}
				}
			}
		}

		if (r.Failed()) {
			error = "populace section is truncated";
			outPendingOrganizations.clear(); // 指向guard将释放的JobExperience
			return nullptr;
		}
		undo.released = true;
		return guard.release();
	}
	catch (...) {
		error = "populace load failed: " + DescribeCurrentException().ToLine();
		outPendingOrganizations.clear();
		return nullptr;
	}
}


// 人口类请求，见implement.md。





namespace {
	// GET random citizen -> {name}：只挑有家的(没有房间的市民UE层算不出世界坐标，玩家会无报错地卡在飞行相机上)。
	RequestStatus GetRandomCitizen(const RequestContext& context, const JsonValue&, JsonValue& response) {
		REQUIRE_DOMAIN(context.populace, "populace", response);
		vector<Citizen*> housed;
		for (Citizen* citizen : context.populace->GetCitizens()) {
			// 死亡/离城/被移除的市民还留着"家"，脚本随时都能发这个请求，所以只挑在场的。
			if (citizen && citizen->IsActive() && citizen->GetRoom()) housed.push_back(citizen);
		}
		if (housed.empty()) return Fail(response, RequestStatus::NotFound, "no housed citizen available");
		response["name"] = housed[GetRandom(static_cast<int>(housed.size()))]->GetName();
		return RequestStatus::Ok;
	}

	// citizen home / citizen workplace共用：按姓名找市民，再取家或工位所在房间的地址。
	// 不给name时取玩家正在操控的市民(手机导航app"收藏"标签用，app拿不到操控者的名字)。
	RequestStatus GetCitizenRoom(const RequestContext& context, const JsonValue& params, JsonValue& response, bool home) {
		REQUIRE_DOMAIN(context.populace, "populace", response);
		string name = params["name"].AsString();
		if (name.empty() && context.player) name = context.player->GetControlledName();
		if (name.empty()) return Fail(response, RequestStatus::BadRequest, "name is required (no controlled citizen)");
		Citizen* citizen = context.populace->FindCitizenByName(name);
		if (!citizen) return Fail(response, RequestStatus::NotFound, "citizen not found: " + name);
		Room* room = home ? citizen->GetRoom() : (citizen->GetJob() ? citizen->GetJob()->GetPosition() : nullptr);
		if (!room) return Fail(response, RequestStatus::NotFound, home ? "citizen has no home room" : "citizen has no workplace room");
		response["address"] = room->GetAddress();
		return RequestStatus::Ok;
	}

	// GET citizen home {name} -> {address}
	RequestStatus GetCitizenHome(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		return GetCitizenRoom(context, params, response, true);
	}

	// GET citizen workplace {name} -> {address}
	RequestStatus GetCitizenWorkplace(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		return GetCitizenRoom(context, params, response, false);
	}
}

void RegisterPopulaceRequests(RequestRoutes& routes) {
	routes.Get("random citizen", &GetRandomCitizen);
	routes.Get("citizen home", &GetCitizenHome);
	routes.Get("citizen workplace", &GetCitizenWorkplace);
}
