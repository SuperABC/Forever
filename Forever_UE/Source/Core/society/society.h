#pragma once

#include "class.h"

#include "society/organization_factory.h"
#include "society/job_factory.h"
#include "society/service_factory.h"
#include "story/script_factory.h"

#include "society/ledger.h"
#include "polit/policy.h"
#include "society/treasury.h"
#include "society/market.h"

#include "common/utility.h"
#include "common/handle.h"

#include <functional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
#include "common/archive.h"
#include <utility>


// Society：Job+Organization域的聚合入口，同时持有账本和财政参数。见society.md。
class Society {
	// 存档：SocietySaveCodec直接读写私有字段(society.md)。
	friend class SocietySaveCodec;
public:
	Society(); // 绑定Registry::Get()对应的三个Factory引用成员，mod注册不在这里做
	~Society(); // delete organizations

	// 阶段1：按地图里所有Component加权随机分配Organization，算法见organization.md。
	void Init(const std::vector<Component*>& components);

	// 新开局为每个组织选股东：mod的shareholders占股比例归一化后，随机选对应数量个不同的成年市民。
	void AssignShareholders(const std::vector<Citizen*>& citizens, const Time& now);

	// 阶段2：把成年且未到退休年龄、还没有job的市民随机匹配到空缺的Job上。
	void RecruitCitizens(const std::vector<Citizen*>& citizens, const Time& now);
	// 再就业：和RecruitCitizens同一套随机配对，只招在场的人、只填开放的岗位；每天调一次，
	// 让被裁员/企业倒闭的人和扩招/重启空出的岗位尽快对上。返回新就业人数。
	int MatchUnemployed(const std::vector<Citizen*>& citizens, const Time& now);

	// 给一个开局之后才参与模拟的市民(spawn_npc simulation:true)单独求职：已有工作/不在工作年龄/没有
	// 空缺岗位都返回false，否则随机挑一个空缺岗位安排上并返回true。
	bool RecruitCitizen(Citizen* citizen, const Time& now);
	// 指定入职(hire_npc)：让citizen到organization上班，原来有工作就先离职。先看preferred这间房的岗位(可空，或者那里没有岗位)，再看整个
	// 组织；每一步有空岗就用空岗，没有就随机顶替一名普通员工(不顶替不参与模拟的人和controlled，被顶替的人变成失业者)。
	// 已经在符合要求的岗位上就原样返回。倒闭的组织、没有可安排的岗位返回nullptr，什么都不改。不限年龄。
	Job* HireCitizen(Citizen* citizen, Organization* organization, const Room* preferred, const Citizen* controlled);

	// 按Job脚本反查岗位及其所属组织(脚本里的change以context.self为Job脚本时用，如pay_wage/open_shop)。
	// 找不到返回nullptr。
	Job* FindJobByScript(const Container* script) const;
	Organization* FindOrganizationOfJob(const Job* job) const;
	// 由组织脚本反查组织(assign_task等组织发起的Change用)。
	Organization* FindOrganizationByScript(const Container* script) const;
	// 岗位脚本所属的组织(open_shop/pay_wage用)：脚本带所有者信息时直接取，不遍历全部组织的全部岗位；
	// 不是岗位脚本返回nullptr。
	Organization* FindOrganizationOfJobScript(const Container* script) const;

	// 阶段3：RecruitCitizens()之后调用，反推入职历史(JobExperience)并派生同事关系，见society.md。
	void GenerateEmploymentHistory(const std::vector<Citizen*>& citizens, int currentYear);

	// 每帧：Organization自己的DailyPlan/ExecNode调度(和Populace::Tick驱动Job那一份独立的timer)。
	// @post透传给Organization::DailyPlan/ExecNode。
	// 是否还有已到时(<=currentTime)但没处理的组织timer(每次Tick有条数上限)，用法同Populace::HasDueTimers。
	bool HasDueTimers(const Time& currentTime) const;

	void Tick(const Time& currentTime, bool crossedDay,
		const std::function<void(Organization*, const std::vector<Change*>&)>& onActions, RequestHandle* request);

	// 占位：Society域目前没有自己认识的Change子类，恒返回false。
	bool ApplyChange(const Change* change, const ScriptContext& context);

	const std::vector<Organization*>& GetOrganizations() const;

	// 账本与财政参数，见ledger.h/policy.h。
	Ledger& GetLedger() { return ledger; }
	const Ledger& GetLedger() const { return ledger; }
	// 政策值由政治域(Polit)持有，开局/读档后用BindPolicy绑定；没绑定时用Society自带的默认实例(不建Polit的测试照常)。
	const GovernmentPolicy& GetPolicy() const { return boundPolicy ? *boundPolicy : ownPolicy; }
	GovernmentPolicy& GetPolicy() { return boundPolicy ? *boundPolicy : ownPolicy; } // 负反馈系数由Economy每天写入
	void BindPolicy(GovernmentPolicy* value) { boundPolicy = value; }
	// 政府的存款/国债负债簿和股市，见treasury.h/market.h。
	Treasury& GetTreasury() { return treasury; }
	const Treasury& GetTreasury() const { return treasury; }
	Market& GetMarket() { return market; }
	const Market& GetMarket() const { return market; }
	// 政府净头寸与开局注资之比，符号和净头寸相同；没记过开局注资时返回0。负反馈用它，借款不会抬高它，印钞会。
	double GovernmentNetRatio() const;
	// 上一次月结（分红）所处的月份（年*12+月），0=还没有开始计月。状态，随社会段存档。
	int GetLastMonthKey() const { return lastMonthKey; }
	void SetLastMonthKey(int value) { lastMonthKey = value; }

	// 政府资产列表：只存不动产(Estate)和载具(Vehicle)，不拥有所有权，不存档。目前只有stated的不动产，
	// 由Map::BuildEstateAssets产出、框架调用SetGovernmentAssets整体替换。
	bool AddGovernmentAsset(Asset* asset);
	void SetGovernmentAssets(const std::vector<Asset*>& assets);
	const std::vector<Asset*>& GetGovernmentAssets() const { return governmentAssets; }

	// 占用这个房间的组织（房间所在Component被哪个组织claim）；没有组织占用（或room为空）归政府。
	Holder OwnerOf(const Room* room) const;

	// ---- 服务需求(service mod，2026-12-11)，见service.md ----
	// 一个大类：显示名和参与按姓名分配的service(权重>0，按id排序)。构造时按启用的service mod建好(新开局和读档都走构造)，一局里不变。
	struct ServiceCategory {
		std::string id;
		std::string statusName;
		std::vector<Service*> services;
		float totalPower = 0.f;
	};
	// 按大类id排序；没有任何权重>0的service的大类不在里面。
	const std::vector<ServiceCategory>& GetServiceCategories() const { return serviceCategories; }
	// 大类在GetServiceCategories里的下标，没有返回-1。
	int FindServiceCategory(const std::string& category) const;
	// 这个市民在第index个大类里分到的service：按"姓名|大类"的哈希在[0,1)上落点，按权重累积分布挑，同一个人永远落到同一个。
	Service* AssignedService(const Citizen* citizen, size_t index) const;
	// 需求值：Citizen上有记录就用；没有就用"姓名#大类"的哈希小数[0,1)当初始值(大家不在同一天集体去买，也不用随机数)。
	float GetServiceDemand(const Citizen* citizen, size_t index) const;
	// 本人财富=账户余额+存款+国债本金(分)，ServiceMod::DailyDemand的wealth参数。
	int64_t WealthOf(const Citizen* citizen) const;
	// 随时能花的钱=现金+存款(分)，判断"付不付得起"都用它。
	int64_t SpendableOf(const Citizen* citizen) const { return treasury.SpendableOf(ledger, citizen); }
	// 持有的全部股票按当前股价的市值(分)，倒闭的组织按0算。
	int64_t StockValueOf(const Citizen* citizen) const;
	// 一个账户的全部资产(分)。市民四项都有；组织和城外只有cash；政府的deposit/bond是它欠市民的存款和国债，记成负数，
	// 所以合计就是政府净头寸。
	struct Account {
		int64_t cash = 0;    // 现金=账本余额，可以为负
		int64_t deposit = 0; // 存款
		int64_t bond = 0;    // 国债本金
		int64_t stock = 0;   // 股票市值
		int64_t Total() const { return cash + deposit + bond + stock; }
	};
	Account AccountOf(const Holder& holder) const;
	// 付款：市民现金不够先取存款，还不够记成负数，见Treasury::Pay。
	void Pay(const Holder& from, const Holder& to, int64_t amount, Flow kind) { treasury.Pay(ledger, from, to, amount, kind); }
	// 一户的开销按各付款人的WealthOf(负数按0)等比例分摊：钱多的多出、钱少的少出，和选档预算用同一个财富口径；
	// 所有人都<=0时均摊。每份向下取整到分，余数从财富最多的人开始逐分补，总额不变。
	std::vector<int64_t> SplitByWealth(int64_t amount, const std::vector<Citizen*>& payers) const;
	// 玩家扮演的市民(开车坐车也算)的服务状态，每个世界步推进一次(WorldStep::Step)：百分数按经过的游戏秒数扣减，
	// 写回需求值。换了人或跨天时重算每天需求。player为空=没有玩家(死亡、测试)。
	void TickPlayerServices(Citizen* player, const Time& now);
	// 玩家第index个大类的当前百分数；player不是正在推进的那个人返回false。暂停面板用。
	bool GetPlayerServicePercent(const Citizen* player, size_t index, float& percent) const;
	// satisfy_service：这个市民在category大类的需求减少count份(不低于0)；是玩家时百分数跟着更新。大类不存在返回false。
	bool SatisfyService(Citizen* citizen, const std::string& category, float count);

private:
	OrganizationFactory& organizationFactory;
	JobFactory& jobFactory;
	ScriptFactory& scriptFactory;
	ServiceFactory& serviceFactory;

	std::vector<Organization*> organizations; // 持有所有权

	// 每个启用的service mod一个实例(持有所有权，按id排序)和按大类的分组，构造时建好。
	void InitServices();
	std::vector<Service*> services;
	std::vector<ServiceCategory> serviceCategories;
	// 正在推进的玩家的服务状态：每天需求和百分数按大类下标存(百分数缓存在这里，避免每帧来回换算产生误差)。不存档，
	// 读档后第一步从需求值重新算。
	struct PlayerServiceState {
		const Citizen* citizen = nullptr;
		int dayKey = 0;
		std::vector<float> daily;
		std::vector<float> percent;
		Time lastTime;
		bool hasLastTime = false;
	} playerServices;

	Ledger ledger;
	GovernmentPolicy ownPolicy;
	GovernmentPolicy* boundPolicy = nullptr;
	Treasury treasury;
	Market market;
	int lastMonthKey = 0;
	std::vector<Asset*> governmentAssets; // 不持有

	// 房间 -> 占用它的组织，按organizations惰性重建（Init/读档后置脏）。
	mutable std::unordered_map<const Room*, Organization*> roomOwners;
	mutable bool roomOwnersDirty = true;

	std::set<std::tuple<Time, Organization*, std::string>> organizationTimerSet;
	static constexpr int kMaxOrganizationTimersPerTick = 16;
};


class Map;
class Populace;
class Society;
class JobExperience;

#define SAVE_SECTION_SOCIETY "world.society"

// 社会域的存档读写，见society.md。
class SocietySaveCodec {
public:
	static void Save(const Society& society, const Map& map, const Populace& populace, SaveArchive& archive);

	// 按存档重建Society，并把市民的Job连回去、给人口段留下的JobExperience连上组织
	// (pendingOrganizations见PopulaceSaveCodec::Load)。map/populace必须已经按同一份存档恢复。
	// 没有社会段或段损坏时返回nullptr并给出error。
	static Society* Load(const SaveArchive& archive, Map& map, Populace& populace,
		const std::vector<std::pair<JobExperience*, int>>& pendingOrganizations, std::string& error);
};
