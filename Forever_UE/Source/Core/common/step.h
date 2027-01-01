#pragma once

#include "class.h"

#include "common/implement.h"
#include "populace/demography.h"
#include "society/economy.h"

#include <functional>
#include <vector>


// 一局世界里的全部Core域(没生成的域为空指针，对应步骤跳过)。
struct WorldDomains {
	Map* map = nullptr;
	Populace* populace = nullptr;
	Society* society = nullptr;
	Industry* industry = nullptr;
	Traffic* traffic = nullptr;
	Story* story = nullptr;
	Player* player = nullptr;
	Polit* polit = nullptr;
};

// 可选的分段计时(墙钟秒，累加)：跳时间慢在哪里用。hooks.profile为空时不计时。
// populace/society含onCitizenChanges/onOrganizationChanges里调用方应用Change的时间。
struct WorldStepProfile {
	double map = 0, populace = 0, society = 0, industry = 0, economy = 0, demography = 0, immigration = 0, polit = 0, traffic = 0, story = 0;
	int steps = 0;     // Step调用次数
	int days = 0;      // 其中跑了每日经济链的次数
	int populaceTicks = 0, societyTicks = 0; // TickPopulace/TickSociety调用次数(含跳时间排空到期项的额外调用)
	double Total() const { return map + populace + society + industry + economy + demography + immigration + polit + traffic + story; }
};

// 调用方(UE层/测试程序)注入的、Core看不到的那部分：怎么应用脚本产出的Change、离城/迁入的市民怎么处理。
struct WorldStepHooks {
	std::function<void(Citizen*, const std::vector<Change*>&)> onCitizenChanges;
	std::function<void(Organization*, const std::vector<Change*>&)> onOrganizationChanges;
	// 玩家当前操控的市民(开车/坐公交时也算)：只有他扣清醒度，见Populace::Tick。
	const Citizen* controlledCitizen = nullptr;
	// 玩家所扮演的市民(同上，另外死亡后等复活期间也算)：他所在的户不会被判离城，他不会自然死亡、不配对、不搬家；他的服务需求不按天涨、
	// 不自动购买，而是按百分数实时扣(Society::TickPlayerServices)。空=取controlledCitizen。
	const Citizen* protectedCitizen = nullptr;
	// 本月整户离城的市民(Economy::Daily产出)。
	std::function<void(Citizen*)> onDeparted;
	// 城外迁入的新市民(Immigration::Daily产出)。
	std::function<void(Citizen*)> onImmigrated;
	// 当天的人口推进(Demography::Daily：自然死亡/出生/结婚/搬家)，在离城之后、迁入之前。UE层据此销毁死者的Actor、
	// 登记新生儿、把搬家的人的Actor瞬移到新家，并写日志。
	std::function<void(const DemographyReport&)> onDemography;
	// Traffic::Tick之后、Story::Tick之前：UE层在这里消费公交停站事件，转发给载具脚本。
	std::function<void()> onTrafficTicked;
	// Polit::Step之后：UE层在这里取党代会开始/结束通知(Polit::ConsumeMeetingNotices)，转发给党员的脚本。
	std::function<void()> onPoliticsTicked;
	// 非空就把各域耗时累加进去，见WorldStepProfile。
	WorldStepProfile* profile = nullptr;
};

// 世界按时间推进一步的唯一实现，UE的AForeverFrameworkActor::StepWorld和测试程序共用，见step.md。
class WorldStep {
public:
	// 玩家时钟(domains.player)必须已经推进到本步的时间。crossedDay=本步是否跨过0点。
	// 返回当天的经济日报；没跑经济链(没跨天或缺域)时返回的日报是默认值，economyRan为false。
	// demographyOut非空时拿到当天的人口推进报告(测试用；没跨天时是空的)。
	// deltaSeconds是本步经过的时长，供Core里的电梯积分；默认0保留给只验证日结逻辑的旧测试。
	static DailyReport Step(const WorldDomains& domains, bool crossedDay, const WorldStepHooks& hooks, bool* economyRan = nullptr,
		DemographyReport* demographyOut = nullptr, double deltaSeconds = 0.0);

	// 单独Tick人口/社会域，跳时间排空到期计时器时反复调用。
	static void TickPopulace(const WorldDomains& domains, bool crossedDay, RequestImplement& request, const WorldStepHooks& hooks);
	static void TickSociety(const WorldDomains& domains, bool crossedDay, RequestImplement& request, const WorldStepHooks& hooks);

	// 跳时间单步最长的游戏时间(小时)：必须小于任何循环计时器的间隔，见jump_time的文档。
	static constexpr int kTimeSkipMaxStepHours = 1;
	// 同一时刻反复TickPopulace/TickSociety排空到期计时器的批数上限(防死循环)。
	static constexpr int kTimeSkipMaxDrainRounds = 256;
	// 跳时间的下一站：kTimeSkipMaxStepHours小时后、下一个0点、target，取最早的。0点单独成站保证
	// 每个日子的"每日体"恰好跑一次。UE的跳时间和测试的按小时步进共用这一份。
	static Time NextTimeSkipStop(const Time& now, const Time& target);
};
