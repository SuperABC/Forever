#pragma once

#include "class.h"
#include "common/utility.h"

#include <vector>


// 运行时人口推进的参数。默认值就是游戏里用的数(先写死在这里，不进Config)；测试把概率拉到1来确定性地覆盖每个分支。
struct DemographyConfig {
	int deathStartAge = 60;
	double deathRatePerYear = 0.00001;  // 每天自然死亡概率 = (年龄-deathStartAge) × 它
	int fertileMinAge = 20;
	int fertileMaxAge = 45;
	double pregnancyChancePerDay = 0.0004;
	int pregnancyDays = 280;
	int birthSpacingDays = 365;          // 距上次生育至少这么多天才会再怀孕
	int adultAge = 18;
	double datingScale = 1.0 / 365.0;    // 每天配对概率 = DatingHazardForAge(年龄) × 它(年概率摊到每天)
	int pairingAttempts = 10;
};

// 一天里发生的人口变化，WorldStep据此调UE层的回调(onDied/onBorn/onRelocated)并写日志。
struct DemographyReport {
	struct Death {
		Citizen* citizen = nullptr;
		int age = 0;
		std::vector<Citizen*> heirs; // 遗产给了谁(空=归政府)
	};
	struct Birth {
		Citizen* child = nullptr;
		Citizen* mother = nullptr;
		Citizen* father = nullptr; // 可能已经不在世
	};
	enum class MoveReason { MoveOut, Marriage };
	struct Move {
		Citizen* citizen = nullptr;
		Room* from = nullptr;
		Room* to = nullptr;
		MoveReason reason = MoveReason::MoveOut;
	};
	std::vector<Death> deaths;
	std::vector<Birth> births;
	std::vector<std::pair<Citizen*, Citizen*>> marriages;
	std::vector<Move> moves;
};

// 每日跨天时的人口推进：自然死亡、出生、怀孕、配对结婚同居、成年搬出。纯Core计算，不发脚本事件，见demography.md。
class Demography {
public:
	// controlled=玩家正在操控的市民(没有传nullptr)：他不会自然死亡、不配对、不搬家。
	static DemographyReport Daily(Populace& populace, Map& map, Society& society, const Time& now,
		const Citizen* controlled, const DemographyConfig& config = DemographyConfig());

	// 财产继承：现金、存款、国债、股票原样过户给在世配偶，没有就平分给在世子女；都没有则现金归政府、存款和国债销账、
	// 股票变回公司的库存股。欠款由城市外核销。名下房产和载具给第一个继承人(没有继承人房产清空、载具不动)。
	// 之后这个市民名下什么都不剩。返回继承人。自然死亡和remove_npc的inherit共用。
	static std::vector<Citizen*> Bequeath(Map& map, Society& society, Citizen* citizen);
	// 自然死亡的善后：Bequeath、释放工作、Die()、移出住户。返回继承人。
	static std::vector<Citizen*> Kill(Map& map, Society& society, Citizen* citizen);
	// 被打死的善后(2026-12-23)：市民已经被Citizen::TakeDamage标成死亡(UE层的武器伤害)，这里补上和自然死亡同一套结算——
	// 遗产过户、释放工作、清怀孕和待搬出、移出住户。实时做，所以之后再复活的人名下什么都没有。
	// 不参与模拟的剧情角色(!IsInSimulation)不结算，他们的钱、工作、家只由脚本安排。返回继承人。
	static std::vector<Citizen*> SettleKilled(Map& map, Society& society, Citizen* citizen);
	// 复活(npc_revive、玩家死亡后继续游戏)：Citizen::Revive，然后
	//   - 死的这段时间配偶已经再婚的，自己变回单身；
	//   - 被结算过的人(有家但已经不在任何户里)重新入户：原来的家里还住着家人、或者房子空着，就回原来的家；
	//     被别人住了就随机找一间空房；没有空房就回原来的家合住(另算一户)。
	// 和Citizen::Revive一样不设当前房间和位置，要等npc_teleport。钱和工作不恢复，工作走Society::MatchUnemployed重新找。
	static void Revive(Map& map, Citizen* citizen, float health = -1.f);
};
