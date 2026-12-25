#pragma once

#include "class.h"

#include "populace/name_factory.h"
#include "populace/scheduler_factory.h"
#include "story/script_factory.h"
#include "common/utility.h"
#include "common/handle.h"
#include "populace/citizen.h"

#include <climits>
#include <functional>
#include <set>
#include <unordered_map>
#include <string>
#include <tuple>
#include <vector>
#include "common/archive.h"
#include <utility>

// Populace：和Map平级的顶层Core类，不是挂在Map底下的工具函数集合——自己管理Citizen*的
// 生命周期，不知道Map的存在，详见Source/Core/populace/populace.md。
class Populace {
	// 存档：PopulaceSaveCodec直接读写私有字段(populace.md)。
	friend class PopulaceSaveCodec;
public:
	Populace();
	~Populace();

	// accommodation来自Map::ComputeAccommodationTarget()，workCapacity来自Map::ComputeWorkCapacity()
	// (扰动后的目标人数只封顶)。流程见populace.md。
	void Init(int accommodation, int workCapacity = INT_MAX);

	const std::vector<Citizen*>& GetCitizens() const;

	// 驱动清醒度和Job/Scheduler两套定时器，见populace.md"Tick"。onActions回调带Citizen*，
	// post原样透传给Job/Scheduler。
	// 是否还有已到时(<=currentTime)但没处理的Job/Scheduler timer(每次Tick各有条数上限)。跳时间用：
	// 反复Tick同一时刻直到它为false。
	bool HasDueTimers(const Time& currentTime) const;

	// Tick里清醒度掉到0的市民已经被强制睡下(Citizen::kForcedSleepHours小时)，这里取走名单并清空。
	// 只有玩家正在操控的市民会扣清醒度，所以名单里最多就他一个；WorldStep据此发player_sleep(世界跟着跳过这段时间)，见step.md。
	std::vector<Citizen*> ConsumeForcedSleepers();
	// controlled=玩家正在操控的市民(没有传nullptr)：只有他扣清醒度。
	void Tick(const Time& currentTime, bool crossedDay,
		const std::function<void(Citizen*, const std::vector<Change*>&)>& onActions, RequestHandle* request,
		const Citizen* controlled = nullptr);

	// 处理add_option/remove_option。返回是不是本域认识的类型(认识就true，找不到目标静默忽略)。
	bool ApplyChange(const Change* change, const ScriptContext& context);

	// 按姓名线性查找，找不到返回nullptr。
	Citizen* FindCitizenByName(const std::string& name) const;

	// 运行中新增市民(迁入、出生、测试)，见populace.md。重名返回nullptr。
	Citizen* SpawnCitizen(const std::string& name, GENDER_TYPE gender, int birthYear, int birthMonth, int birthDay,
		const std::string& schedulerId, const std::string& avatar = "");
	// spawn_npc：脚本里可以不写的基础属性用"没指定"表示，没指定的取日程mod声明的；日程mod也没指定时，性别和生日必须有
	// (缺了返回nullptr并警告)，身高体重按性别的标准值随机，avatar自动。见populace.md"基础属性"。
	struct CitizenSpec {
		std::string name;
		bool hasGender = false;
		GENDER_TYPE gender = GENDER_FEMALE;
		Time birthday;          // 无效(默认)=没指定
		float height = 0.f;     // 成年身高，厘米；0=没指定
		float weight = 0.f;     // 成年体重，公斤；0=没指定
		std::string avatar;     // 空=没指定
		std::string schedulerId; // 空=按权重随机
	};
	Citizen* SpawnCitizen(const CitizenSpec& spec);

	// 运行中迁入一位成年新市民（Immigration用）：随机性别、随机姓名（避开所有已有市民，见name.md）、20~45岁随机生日、
	// 随机日程类型，不设住处/积蓄/工作。撞名重试用完抛ModException(退出本局)；取名mod返回空串时返回nullptr。
	Citizen* SpawnImmigrant(int currentYear);

	// 运行中出生一个婴儿(Demography::Daily用)：随机性别，姓取surnameFrom(父亲，没有就母亲)的姓，名随机(避开所有已有市民)，
	// 生日=birthday，随机日程类型；不设住处/亲属，由调用方处理。孩子不能丢：撞名重试用完抛ModException(退出本局)；
	// 取名mod返回空串时返回nullptr。
	Citizen* SpawnNewborn(const Citizen* surnameFrom, const Time& birthday);

	// 模拟结束时的"当前年份"，Init()跑完之前返回默认值2000。
	int GetCurrentYear() const;
	// 跳时间跨年时由框架同步(年龄=currentYear-出生年)，随人口段存档。
	void SetCurrentYear(int year);

	// 把每个市民的周岁(Citizen::GetAge(now)，按生日)写进他Scheduler脚本的self.age，脚本按年龄判断用(如只给成年人分车)。
	// Tick每次跨天自己刷新；新建的市民(SpawnCitizen/开局分配Scheduler)当场写一次；开局广播game_start之前由框架再按开局时刻刷新一次。
	void RefreshScriptAges(const Time& now);
	// 开局（Init跑完）时的市民总数，迁入机制以它为基准。状态，随人口段存档。
	int GetInitialPopulation() const { return initialPopulation; }

private:
	// 按config选取名算法创建Name，并登记剧情占位名，见populace.md。
	void InitNames();

	// 年表模拟，末尾顺带生成亲属关系(需要模拟阶段的Human数据)，见populace.md。
	void GenerateCitizens(int target);

	// 情感关系(恋爱/婚姻/情人)历史生成，见populace.md。
	void GenerateRomanticRelations();

	// 虚拟学校/班级 + 同学关系生成，见populace.md。
	void GenerateEducations();

	// 给每个citizen分配一个Scheduler：先满足各mod声明的保底人数(SchedulerFactory::GetCount)，剩下的按权重随机，见populace.md。
	void AssignSchedulers();
	// 按SchedulerFactory::GetPower加权随机选一个Scheduler类型，没有注册任何类型时返回空串。
	std::string PickSchedulerId() const;
	// 新建的市民(性别、生日、日程都已定)定下成年身高体重和avatar：传进来的(spawn_npc写的) > 日程mod指定的 > 主程序自己定
	// (身高体重按性别的标准值随机，avatar留空=自动)。见populace.md"基础属性"。
	void ResolveAttributes(Citizen* citizen, float height, float weight, const std::string& avatar) const;
	// 写一个市民的self.age：有Tick过的时刻按它(按生日)，否则按currentYear-出生年(开局之前，开局广播前会再刷新)。
	void WriteScriptAge(Citizen* citizen) const;

	// 引用Registry里的全局Factory(见common/registry.md)，构造函数初始化列表里绑定。
	NameFactory& nameFactory;
	Name* name = nullptr; // InitNames()创建，~Populace()里delete(Name析构会调用nameFactory.DestroyName())

	// scriptFactory是每个Scheduler独占的Script需要的构造参数。
	SchedulerFactory& schedulerFactory;
	ScriptFactory& scriptFactory;

	std::vector<Citizen*> citizens;
	// 姓名->市民的索引，FindCitizenByName懒加载：citizens只增不减、姓名不改，所以只需把nameIndexedCount之后新增的补进来(同名取最先的)。
	mutable std::unordered_map<std::string, Citizen*> nameIndex;
	mutable size_t nameIndexedCount = 0;
	int currentYear = 2000;
	int initialPopulation = 0;

	// 虚拟学校/班级，GenerateEducations()生成，~Populace()统一delete。
	std::vector<SchoolClass*> schoolClasses;

	std::set<std::tuple<Time, Citizen*, std::string>> jobTimerSet;
	static constexpr int kMaxJobTimersPerTick = 16;

	// 上一次Tick的游戏时间：用来算清醒度衰减的经过时间，也用来写脚本的self.age。不存档。
	Time lastTickTime;
	bool hasLastTickTime = false;
	std::vector<Citizen*> forcedSleepers; // 本次Tick里清醒度掉到0、被强制睡下的市民，ConsumeForcedSleepers取走
	const Citizen* sleepTicked = nullptr; // 上一个Tick处理清醒度的市民(=当时被操控的)；换人时新的那个先补算恢复。不存档

	// Scheduler独立的一套timer，和jobTimerSet平行。
	std::set<std::tuple<Time, Citizen*, std::string>> schedulerTimerSet;
	static constexpr int kMaxSchedulerTimersPerTick = 16;
};


class Map;
class Populace;
class Society;
class JobExperience;

#define SAVE_SECTION_POPULACE "world.populace"

// 人口域的存档读写，见populace.md。
class PopulaceSaveCodec {
public:
	// society用来给JobExperience里的Organization*编号(可以为nullptr，这时这些引用存成空)。
	static void Save(const Populace& populace, const Map& map, const Society* society, SaveArchive& archive);

	// 按存档重建Populace，并把归属关系写回map(map必须已经按同一份存档恢复)。
	// 没有人口段或段损坏时返回nullptr并给出error。
	// JobExperience里的Organization*要等社会段读完才能连上，先留空，(经历, 组织下标)列表放进
	// outPendingOrganizations交给SocietySaveCodec::Load。
	static Populace* Load(const SaveArchive& archive, Map& map,
		std::vector<std::pair<JobExperience*, int>>& outPendingOrganizations, std::string& error);
};
