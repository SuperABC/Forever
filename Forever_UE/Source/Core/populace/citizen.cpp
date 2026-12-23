#include "populace/citizen.h"

#include "common/random.h"
#include "common/utility.h"
#include "common/error.h"

#include "populace/scheduler.h"
#include "populace/experience.h"
#include "map/room.h"
#include "player/asset.h"
#include "society/job.h"

#include <algorithm>
#include <cmath>


using namespace std;

namespace {
constexpr float kPersonalityStddev = 1.0f / 3.0f; // ±1边界大致对应3σ，落在范围外clamp的比例很小
}

namespace {
	// 初始化列表里没法放作用域，所以包一层：这两个函数固定从core.populace流取。
	float PopulaceNormal(float mean, float stddev) { CORE_RANDOM_SCOPE("core.populace"); return GetRandomNormal(mean, stddev); }
	int PopulaceRandom(int range) { CORE_RANDOM_SCOPE("core.populace"); return GetRandom(range); }
}

Personality::Personality() :
	appearance(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	fitness(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	energy(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	intelligence(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	eloquence(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	confidence(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	morality(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	mentality(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	imagination(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	knowledge(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	art(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	reasoning(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)),
	perception(clamp(PopulaceNormal(0.0f, kPersonalityStddev), -1.0f, 1.0f)) {
}

float& Personality::operator[](PERSONALITY_TYPE type) {
	switch (type) {
	case PERSONALITY_APPEARANCE: return appearance;
	case PERSONALITY_FITNESS: return fitness;
	case PERSONALITY_ENERGY: return energy;
	case PERSONALITY_INTELLIGENCE: return intelligence;
	case PERSONALITY_ELOQUENCE: return eloquence;
	case PERSONALITY_CONFIDENCE: return confidence;
	case PERSONALITY_MORALITY: return morality;
	case PERSONALITY_MENTALITY: return mentality;
	case PERSONALITY_IMAGINATION: return imagination;
	case PERSONALITY_KNOWLEDGE: return knowledge;
	case PERSONALITY_ART: return art;
	case PERSONALITY_REASONING: return reasoning;
	case PERSONALITY_PERCEPTION: default: return perception;
	}
}

float Personality::operator[](PERSONALITY_TYPE type) const { return const_cast<Personality*>(this)->operator[](type); }

float& Personality::operator()(const string& name) {
	if (name == "appearance") return appearance;
	if (name == "fitness") return fitness;
	if (name == "energy") return energy;
	if (name == "intelligence") return intelligence;
	if (name == "eloquence") return eloquence;
	if (name == "confidence") return confidence;
	if (name == "morality") return morality;
	if (name == "mentality") return mentality;
	if (name == "imagination") return imagination;
	if (name == "knowledge") return knowledge;
	if (name == "art") return art;
	if (name == "reasoning") return reasoning;
	if (name == "perception") return perception;
	THROW_EXCEPTION(DataException, "Unknown personality field " + name + ".\n");
}

float Personality::operator()(const string& name) const { return const_cast<Personality*>(this)->operator()(name); }

string Personality::GetFieldName(PERSONALITY_TYPE type) {
	switch (type) {
	case PERSONALITY_APPEARANCE: return "appearance";
	case PERSONALITY_FITNESS: return "fitness";
	case PERSONALITY_ENERGY: return "energy";
	case PERSONALITY_INTELLIGENCE: return "intelligence";
	case PERSONALITY_ELOQUENCE: return "eloquence";
	case PERSONALITY_CONFIDENCE: return "confidence";
	case PERSONALITY_MORALITY: return "morality";
	case PERSONALITY_MENTALITY: return "mentality";
	case PERSONALITY_IMAGINATION: return "imagination";
	case PERSONALITY_KNOWLEDGE: return "knowledge";
	case PERSONALITY_ART: return "art";
	case PERSONALITY_REASONING: return "reasoning";
	case PERSONALITY_PERCEPTION: default: return "perception";
	}
}

Relation::Relation(RELATIONSHIP_CATEGORY category) :
	category(category),
	familiarity(0.0f), respect(0.0f), favour(0.0f), trust(0.0f), competing(0.0f), reliability(0.0f) {
}

float& Relation::operator[](RELATION_TYPE type) {
	switch (type) {
	case RELATION_FAMILIARITY: return familiarity;
	case RELATION_RESPECT: return respect;
	case RELATION_FAVOUR: return favour;
	case RELATION_TRUST: return trust;
	case RELATION_COMPETING: return competing;
	case RELATION_RELIABILITY: default: return reliability;
	}
}

float Relation::operator[](RELATION_TYPE type) const { return const_cast<Relation*>(this)->operator[](type); }

float& Relation::operator()(const string& name) {
	if (name == "familiarity") return familiarity;
	if (name == "respect") return respect;
	if (name == "favour") return favour;
	if (name == "trust") return trust;
	if (name == "competing") return competing;
	if (name == "reliability") return reliability;
	THROW_EXCEPTION(DataException, "Unknown relation field " + name + ".\n");
}

float Relation::operator()(const string& name) const { return const_cast<Relation*>(this)->operator()(name); }

string Relation::GetFieldName(RELATION_TYPE type) {
	switch (type) {
	case RELATION_FAMILIARITY: return "familiarity";
	case RELATION_RESPECT: return "respect";
	case RELATION_FAVOUR: return "favour";
	case RELATION_TRUST: return "trust";
	case RELATION_COMPETING: return "competing";
	case RELATION_RELIABILITY: default: return "reliability";
	}
}

Citizen::Citizen(const string& name, GENDER_TYPE gender, int birthYear, int birthMonth, int birthDay) :
	name(name),
	gender(gender),
	birthYear(birthYear),
	birthMonth(birthMonth),
	birthDay(birthDay),
	avatarIndex(PopulaceRandom(kAvatarIndexRange)) {
	walkSpeedJitter = 0.8f + PopulaceRandom(4001) / 10000.f; // [0.8, 1.2]
}

Citizen::~Citizen() {
	delete scheduler;
	for (Experience* experience : experiences) {
		delete experience;
	}
}

const string& Citizen::GetName() const { return name; }
GENDER_TYPE Citizen::GetGender() const { return gender; }
int Citizen::GetBirthYear() const { return birthYear; }
int Citizen::GetBirthMonth() const { return birthMonth; }
int Citizen::GetBirthDay() const { return birthDay; }

const string& Citizen::GetAvatar() const { return avatar; }
void Citizen::SetAvatar(const string& avatar) { this->avatar = avatar; }
int Citizen::GetAvatarIndex() const { return avatarIndex; }

namespace {
	// 0~15岁每一整岁的标准身高(厘米)，中间按月线性插值，15岁以后不变。头两年长得最快，女孩10~12岁略高于男孩，见citizen.md"身高体重"。
	constexpr float kGrowthMale[16] = { 50, 76, 88, 97, 104, 111, 118, 124, 130, 136, 141, 147, 154, 162, 169, 175 };
	constexpr float kGrowthFemale[16] = { 49, 74, 86, 95, 103, 110, 116, 122, 128, 134, 141, 148, 154, 159, 163, 165 };
	// 体重按身高比的这个次方缩：成年70公斤的男性，出生约2.4公斤、5岁约20公斤、10岁约39公斤。
	constexpr float kWeightExponent = 2.7f;
}

float Citizen::GetAdultHeight() const { return adultHeight; }
float Citizen::GetAdultWeight() const { return adultWeight; }
void Citizen::SetAdultBody(float height, float weight) { adultHeight = height; adultWeight = weight; }
float Citizen::StandardAdultHeight(GENDER_TYPE gender) { return gender == GENDER_FEMALE ? kGrowthFemale[15] : kGrowthMale[15]; }
void Citizen::SetGender(GENDER_TYPE value) { gender = value; }
void Citizen::SetBirthday(int year, int month, int day) { birthYear = year; birthMonth = month; birthDay = day; }

float Citizen::GetHeight(const Time& now) const {
	// 按月算的年龄：没过这个月的生日就少一个月。
	int months = (now.GetYear() - birthYear) * 12 + (now.GetMonth() - birthMonth) - (now.GetDay() < birthDay ? 1 : 0);
	if (months < 0) months = 0;
	if (months >= 15 * 12) return adultHeight;
	const float* curve = gender == GENDER_FEMALE ? kGrowthFemale : kGrowthMale;
	const int year = months / 12;
	const float standard = curve[year] + (curve[year + 1] - curve[year]) * static_cast<float>(months % 12) / 12.f;
	return adultHeight * standard / curve[15];
}

float Citizen::GetWeight(const Time& now) const {
	if (adultHeight <= 0.f) return adultWeight;
	return adultWeight * powf(GetHeight(now) / adultHeight, kWeightExponent);
}

int Citizen::GetAge(int currentYear) const { return currentYear - birthYear; }
int Citizen::GetAge(const Time& now) const {
	int age = now.GetYear() - birthYear;
	if (now.GetMonth() < birthMonth || (now.GetMonth() == birthMonth && now.GetDay() < birthDay)) age--;
	return age;
}

Citizen* Citizen::GetSpouse() const { return spouse; }
void Citizen::SetSpouse(Citizen* value) { spouse = value; }
const vector<Citizen*>& Citizen::GetChildren() const { return children; }
void Citizen::AddChild(Citizen* child) { if (child) children.push_back(child); }
bool Citizen::HasLivingSpouse() const { return spouse && spouse->IsActive(); }

bool Citizen::IsPregnant() const { return pregnancyDue.IsValid(); }
const Time& Citizen::GetPregnancyDue() const { return pregnancyDue; }
void Citizen::SetPregnancyDue(const Time& due) { pregnancyDue = due; }
void Citizen::ClearPregnancy() { pregnancyDue = Time(); }
const Time& Citizen::GetLastBirth() const { return lastBirth; }
void Citizen::SetLastBirth(const Time& date) { lastBirth = date; }
bool Citizen::IsPendingMoveOut() const { return pendingMoveOut; }
void Citizen::SetPendingMoveOut(bool value) { pendingMoveOut = value; }

const Personality& Citizen::GetPersonality() const { return personality; }
void Citizen::SetPersonalityValue(PERSONALITY_TYPE type, float value) { personality[type] = value; }
void Citizen::AdjustPersonalityValue(PERSONALITY_TYPE type, float delta) { personality[type] = clamp(personality[type] + delta, -1.0f, 1.0f); }

void Citizen::AddAcquaintance(const string& name, RELATIONSHIP_CATEGORY category) {
	// 不能用operator[]：Relation没有无参默认构造。
	acquaintances.insert_or_assign(name, Relation(category));
}

const Relation& Citizen::GetAcquaintance(const string& name) const {
	auto it = acquaintances.find(name);
	if (it == acquaintances.end()) {
		THROW_EXCEPTION(InternalException, "Acquaintance " + name + " not found.\n");
	}
	return it->second;
}

void Citizen::SetAcquaintanceValue(const string& name, RELATION_TYPE type, float value) {
	auto it = acquaintances.find(name);
	if (it == acquaintances.end()) {
		THROW_EXCEPTION(InternalException, "Acquaintance " + name + " not found.\n");
	}
	it->second[type] = value;
}

void Citizen::AdjustAcquaintanceValue(const string& name, RELATION_TYPE type, float delta) {
	auto it = acquaintances.find(name);
	if (it == acquaintances.end()) {
		THROW_EXCEPTION(InternalException, "Acquaintance " + name + " not found.\n");
	}
	float value = clamp(it->second[type] + delta, 0.0f, 1.0f);
	it->second[type] = value;
}

const unordered_map<string, Relation>& Citizen::GetAcquaintances() const { return acquaintances; }

const vector<Experience*>& Citizen::GetExperiences() const { return experiences; }
void Citizen::AddExperience(Experience* experience) { if (experience) experiences.push_back(experience); }

vector<Citizen*> Citizen::GetCurrentLovers() const {
	vector<Citizen*> lovers;
	for (Experience* experience : experiences) {
		if (experience->GetCategory() != RELATIONSHIP_ROMANTIC || !experience->IsOngoing()) continue;
		EmotionExperience* emotion = static_cast<EmotionExperience*>(experience);
		if (emotion->GetOther() != spouse) lovers.push_back(emotion->GetOther());
	}
	return lovers;
}

int Citizen::GetLastGraduationYear() const { return lastGraduationYear; }
void Citizen::SetLastGraduationYear(int year) { lastGraduationYear = year; }

Lot* Citizen::GetLot() const { return lot; }
void Citizen::SetLot(Lot* value) { lot = value; }
Zone* Citizen::GetZone() const { return zone; }
void Citizen::SetZone(Zone* value) { zone = value; }
Building* Citizen::GetBuilding() const { return building; }
void Citizen::SetBuilding(Building* value) { building = value; }
bool Citizen::AddAsset(Asset* asset) {
	if (!asset) return false;
	if (asset->GetMobility() != AssetMobility::Estate && asset->GetMobility() != AssetMobility::Vehicle) return false;
	if (find(assets.begin(), assets.end(), asset) != assets.end()) return true;
	assets.push_back(asset);
	return true;
}

void Citizen::RemoveAsset(const Asset* asset) {
	assets.erase(remove(assets.begin(), assets.end(), asset), assets.end());
}

const vector<Asset*>& Citizen::GetAssets() const { return assets; }

Room* Citizen::GetRoom() const { return room; }
Household* Citizen::GetHousehold() const { return household; }
void Citizen::SetHousehold(Household* value) { household = value; }
void Citizen::SetRoom(Room* value) { room = value; }
Room* Citizen::GetCurrentRoom() const { return currentRoom; }
Green* Citizen::GetCurrentGreen() const { return currentGreen; }
int Citizen::GetCurrentGreenCircle() const { return currentGreenCircle; }
void Citizen::SetCurrentGreen(Green* green, int circleIndex) {
	currentGreen = green;
	currentGreenCircle = green ? circleIndex : -1;
	if (green) SetCurrentRoom(nullptr); // 站在绿化里就不在任何房间里
}

void Citizen::SetCurrentRoom(Room* value) {
	if (value) { currentGreen = nullptr; currentGreenCircle = -1; } // 走进房间=离开绿化
	// 房间的occupants跟着currentRoom走(旧房间移出、新房间加入)。读档直接赋值字段，不经过这里。
	if (currentRoom == value) return;
	if (currentRoom) currentRoom->RemoveOccupant(this);
	currentRoom = value;
	if (currentRoom && !isDead) currentRoom->AddOccupant(this);
}

bool Citizen::HasPosition() const { return hasPosition; }

void Citizen::GetPosition(float& outX, float& outY, float& outZ) const {
	outX = posX;
	outY = posY;
	outZ = posZ;
}

void Citizen::SetPosition(float x, float y, float z) {
	posX = x;
	posY = y;
	posZ = z;
	hasPosition = true;
}

void Citizen::ClearPosition() { hasPosition = false; }

bool Citizen::FindServiceDemand(const string& category, float& demand) const {
	auto it = serviceDemand.find(category);
	if (it == serviceDemand.end()) return false;
	demand = it->second;
	return true;
}
void Citizen::SetServiceDemand(const string& category, float demand) { serviceDemand[category] = std::max(0.f, demand); }
const std::map<string, float>& Citizen::GetServiceDemands() const { return serviceDemand; }

double Citizen::SleepinessDrop(const Time& from, double seconds) {
	if (seconds <= 0.0) return 0.0;
	// 按一天里的钟点分段走：[0,6)是夜里，[6,24)是白天。
	double hour = from.GetHour() + from.GetMinute() / 60.0 + from.GetSecond() / 3600.0;
	double remaining = seconds / 3600.0, drop = 0.0;
	while (remaining > 1e-9) {
		const bool night = hour < 6.0;
		const double span = std::min(remaining, (night ? 6.0 : 24.0) - hour);
		drop += span * (night ? kSleepDropNight : kSleepDropDay);
		remaining -= span;
		hour += span;
		if (hour >= 24.0 - 1e-9) hour = 0.0;
	}
	return drop;
}

double Citizen::SleepHoursFor(float sleepiness) {
	// x=离100%差的百分点。20-1/(0.0025x)：x<=20(清醒度>=80%)时不到0小时=还不困；x=100时正好16小时。
	const double x = (1.0 - static_cast<double>(sleepiness)) * 100.0;
	if (x <= 20.0) return 0.0;
	return std::min(static_cast<double>(kForcedSleepHours), std::max(0.0, 20.0 - 1.0 / (0.0025 * x)));
}

float Citizen::GetSleepiness() const { return sleepiness; }
void Citizen::DropSleepiness(double amount) { if (amount > 0) sleepiness = std::max(0.f, sleepiness - static_cast<float>(amount)); }
double Citizen::GetSleepHoursNeeded() const { return SleepHoursFor(sleepiness); }

void Citizen::RecoverSleepiness(const Time& now) {
	if (sleeping && now >= sleepUntil) WakeUp();
	if (!sleeping && sleepinessTime < now) {
		const double hours = sleepinessTime.DifferenceInSeconds(now) / 3600.0;
		sleepiness = static_cast<float>(std::min(1.0, sleepiness + hours * kSleepRecoverPerHour));
	}
	sleepinessTime = now;
}

void Citizen::SettleSleepiness(const Time& now) { sleepinessTime = now; }
bool Citizen::IsSleeping() const { return sleeping; }
const Time& Citizen::GetSleepUntil() const { return sleepUntil; }

void Citizen::BeginSleep(const Time& now, double hours) {
	if (hours <= 0.0) return;
	sleeping = true;
	sleepUntil = now;
	sleepUntil.AddSeconds(static_cast<int>(std::lround(hours * 3600.0)));
}

void Citizen::WakeUp() {
	sleeping = false;
	sleepiness = 1.f; // 睡醒回满
}

bool Citizen::IsInSimulation() const { return inSimulation; }
void Citizen::SetInSimulation(bool value) { inSimulation = value; }

bool Citizen::IsWalking() const { return walkDestination != nullptr || walkGreen != nullptr; }
Room* Citizen::GetWalkDestination() const { return walkDestination; }
Green* Citizen::GetWalkGreen() const { return walkGreen; }
int Citizen::GetWalkGreenCircle() const { return walkGreenCircle; }

void Citizen::BeginWalk(const std::vector<WalkPoint>& path, Room* destination, double nowSeconds, float speed) {
	EndWalk();
	if (path.empty() || !destination || speed <= 0.f) return;
	walkPath = path;
	walkDistances.assign(path.size(), 0.f);
	for (size_t i = 1; i < path.size(); i++) {
		float dx = path[i].x - path[i - 1].x, dy = path[i].y - path[i - 1].y, dz = path[i].z - path[i - 1].z;
		walkDistances[i] = walkDistances[i - 1] + std::sqrt(dx * dx + dy * dy + dz * dz);
	}
	walkDestination = destination;
	currentGreen = nullptr; // 出发=离开绿化(在路上不属于任何房间/绿化)
	currentGreenCircle = -1;
	walkStartTime = nowSeconds;
	walkSpeed = speed;
	SetPosition(path[0].x, path[0].y, path[0].z);
}

void Citizen::BeginWalkToGreen(const std::vector<WalkPoint>& path, Green* destination, int circleIndex, double nowSeconds, float speed) {
	EndWalk();
	if (path.empty() || !destination || speed <= 0.f) return;
	walkPath = path;
	walkDistances.assign(path.size(), 0.f);
	for (size_t i = 1; i < path.size(); i++) {
		float dx = path[i].x - path[i - 1].x, dy = path[i].y - path[i - 1].y, dz = path[i].z - path[i - 1].z;
		walkDistances[i] = walkDistances[i - 1] + std::sqrt(dx * dx + dy * dy + dz * dz);
	}
	walkGreen = destination;
	walkGreenCircle = circleIndex;
	currentGreen = nullptr;
	currentGreenCircle = -1;
	walkStartTime = nowSeconds;
	walkSpeed = speed;
	SetPosition(path[0].x, path[0].y, path[0].z);
}

void Citizen::SampleWalk(double nowSeconds, WalkPoint& outPoint, size_t& outSegment, bool& outFinished) const {
	float travelled = static_cast<float>(std::max(0.0, nowSeconds - walkStartTime)) * walkSpeed;
	if (travelled >= walkDistances.back()) {
		outPoint = walkPath.back();
		outSegment = walkPath.size() - 1;
		outFinished = true;
		return;
	}
	outFinished = false;
	size_t i = 1;
	while (walkDistances[i] < travelled) i++; // travelled < 总弧长，必然在末点之前停下
	float span = walkDistances[i] - walkDistances[i - 1];
	float t = span > 0.f ? (travelled - walkDistances[i - 1]) / span : 0.f;
	outPoint = { walkPath[i - 1].x + (walkPath[i].x - walkPath[i - 1].x) * t,
		walkPath[i - 1].y + (walkPath[i].y - walkPath[i - 1].y) * t,
		walkPath[i - 1].z + (walkPath[i].z - walkPath[i - 1].z) * t };
	outSegment = i;
}

bool Citizen::AdvanceWalk(double nowSeconds) {
	if (!IsWalking()) return false;
	WalkPoint point;
	size_t segment;
	bool finished;
	SampleWalk(nowSeconds, point, segment, finished);
	if (finished) {
		Room* destination = walkDestination;
		Green* green = walkGreen;
		int circle = walkGreenCircle;
		EndWalk();
		if (green) {
			// 到了绿化区：不在任何房间，位置留在路径终点(圆内的点)。
			SetCurrentGreen(green, circle);
			SetPosition(point.x, point.y, point.z);
			return true;
		}
		SetCurrentRoom(destination);
		ClearPosition();
		return true;
	}
	SetPosition(point.x, point.y, point.z);
	return false;
}

void Citizen::GetRemainingWalk(double nowSeconds, std::vector<WalkPoint>& outPath) const {
	outPath.clear();
	if (!IsWalking()) return;
	WalkPoint point;
	size_t segment;
	bool finished;
	SampleWalk(nowSeconds, point, segment, finished);
	outPath.push_back(point);
	for (size_t i = segment; i < walkPath.size() && !finished; i++) outPath.push_back(walkPath[i]);
}

float Citizen::GetWalkInstantiateProbability() const { return walkInstantiateProbability; }
void Citizen::SetWalkInstantiateProbability(float value) { walkInstantiateProbability = std::min(1.f, std::max(0.f, value)); }
void Citizen::RollWalkInstantiable(float globalProbability) {
	CORE_RANDOM_SCOPE("core.populace");
	float probability = walkInstantiateProbability >= 0.f ? walkInstantiateProbability : std::min(1.f, std::max(0.f, globalProbability));
	walkInstantiable = probability >= 1.f || GetRandom(10000) < static_cast<int>(probability * 10000.f);
}
bool Citizen::IsWalkInstantiable() const { return walkInstantiable; }
void Citizen::SetWalkInstantiable(bool value) { walkInstantiable = value; }

void Citizen::EndWalk() {
	walkDestination = nullptr;
	walkGreen = nullptr;
	walkGreenCircle = -1;
	walkPath.clear();
	walkDistances.clear();
}

float Citizen::GetWalkSpeed() const { return walkSpeed; }
float Citizen::GetWalkSpeedScale() const { return walkSpeedScale; }
void Citizen::SetWalkSpeedScale(float scale) { walkSpeedScale = std::max(0.f, scale); }
float Citizen::GetWalkSpeedJitter() const { return walkSpeedJitter; }
float Citizen::GetWalkSpeedFactor() const { return walkSpeedScale * walkSpeedJitter; }
const string& Citizen::GetFleeFrom() const { return fleeFrom; }
void Citizen::SetFleeFrom(const string& from) { fleeFrom = from; }
bool Citizen::IsFleeing() const { return !fleeFrom.empty(); }

void Citizen::RebaseWalk(double nowSeconds) {
	if (!IsWalking()) return;
	std::vector<WalkPoint> remaining;
	GetRemainingWalk(nowSeconds, remaining);
	Room* destination = walkDestination;
	Green* green = walkGreen;
	int circle = walkGreenCircle;
	float speed = walkSpeed;
	if (green) BeginWalkToGreen(remaining, green, circle, nowSeconds, speed);
	else BeginWalk(remaining, destination, nowSeconds, speed);
}

void Citizen::RestartWalk(double nowSeconds) {
	if (IsWalking()) walkStartTime = nowSeconds;
}

bool Citizen::WasSpawned() const { return wasSpawned; }
void Citizen::SetWasSpawned(bool value) { wasSpawned = value; }

Job* Citizen::GetJob() const { return job; }
void Citizen::SetJob(Job* value) { job = value; }

Scheduler* Citizen::GetScheduler() const { return scheduler; }
void Citizen::SetScheduler(Scheduler* value) { scheduler = value; }

const vector<string>& Citizen::GetOptions() const { return options; }
void Citizen::AddOption(const string& option) { options.push_back(option); }
void Citizen::RemoveOption(const string& option) { options.erase(remove(options.begin(), options.end(), option), options.end()); }

float Citizen::GetHealth() const { return health; }
float Citizen::GetMaxHealth() const { return maxHealth; }

float Citizen::TakeDamage(float amount) {
	if (isDead) return 0.f;
	health = max(0.f, health - amount);
	if (health <= 0.f) Die();
	return health;
}

float Citizen::Heal(float amount) {
	if (isDead) return 0.f;
	health = min(maxHealth, health + amount);
	return health;
}

bool Citizen::IsDead() const { return isDead; }

void Citizen::Die() {
	if (isDead) return;
	isDead = true;
	health = 0.f;
	EndWalk();
	SetCurrentRoom(nullptr);
	SetCurrentGreen(nullptr, -1);
	ClearPosition();
}

bool Citizen::IsDeparted() const { return departed; }

void Citizen::Depart() {
	if (departed) return;
	departed = true;
	if (job) {
		job->SetOccupant(nullptr);
		job = nullptr;
	}
	EndWalk();
	SetCurrentRoom(nullptr);
	SetCurrentGreen(nullptr, -1);
	ClearPosition();
}

bool Citizen::IsRemoved() const { return removed; }

void Citizen::Remove() {
	if (removed) return;
	removed = true;
	if (job) {
		job->SetOccupant(nullptr);
		job = nullptr;
	}
	EndWalk();
	SetCurrentRoom(nullptr);
	SetCurrentGreen(nullptr, -1);
	ClearPosition();
}

bool Citizen::IsActive() const { return !isDead && !departed && !removed; }

bool Citizen::HasCorpse() const { return corpse; }
float Citizen::GetCorpseYaw() const { return corpseYaw; }

void Citizen::LeaveCorpse(float x, float y, float z, float yaw) {
	if (!isDead) return;
	corpse = true;
	corpseYaw = yaw;
	SetPosition(x, y, z);
}

void Citizen::ClearCorpse() {
	if (!corpse) return;
	corpse = false;
	corpseYaw = 0.f;
	ClearPosition();
}

void Citizen::Revive(float newHealth) {
	ClearCorpse();
	isDead = false;
	health = (newHealth <= 0.f || newHealth > maxHealth) ? maxHealth : newHealth;
}
