#pragma once

#include "class.h"

#include "common/handle.h"
#include "common/utility.h"
#include "polit/party.h"
#include "polit/policy.h"
#include "polit/power.h"

#include <string>
#include <vector>
#include <functional>
#include "common/archive.h"
#include "polit/party_factory.h"


// 党代会开始/结束的通知：Core不发脚本事件，调用方(UE层)用ConsumeMeetingNotices取走后转发给党员的脚本。
struct MeetingNotice {
	std::string party;               // 党派注册id
	bool start = true;               // true=开始，false=结束
	std::string address;             // 会议室地址；空=这个党没有会议室，党代会线上召开，收到通知的人不用去任何地方
	std::vector<Citizen*> members;   // 发出通知那一刻的全体在城党员
};

// 党首当选/卸任的通知：同MeetingNotice，Core不发脚本事件，UE层用ConsumeLeaderNotices取走后发
// party_leader_elected/party_leader_ended给主线剧情脚本和这个人自己的Scheduler脚本。
// 当选只在党代会选出的人和原党首不是同一个人时发(连任、到场不足2人沿用都不发)；换人时先发前任的卸任再发新人的当选。
struct LeaderNotice {
	std::string party;               // 党派注册id
	std::string partyName;           // 给玩家看的党名(Party::GetDisplayName)
	Citizen* citizen = nullptr;      // 当选/卸任的人
	bool elected = true;             // true=当选，false=卸任
	std::string reason;              // 卸任原因：replaced(被换下)/dead/departed/removed；当选为空
	Citizen* other = nullptr;        // 当选时=前任(可空)，卸任时=继任(dead/departed/removed时为空)
};

// 最近一次选举的结果(测试/日志用)。
struct ElectionSummary {
	int monthKey = 0;                // 选举发生时的月份(year*12+month)
	int voters = 0;
	std::vector<std::string> partyIds;
	std::vector<int> votes;          // 和partyIds同序
	int winner = -1;                 // partyIds下标，-1=没有选出(没有选民/没有党派)
	bool tied = false;               // 平票随机裁决
};

// 政治域：党派、政策值、选举、党代会、权力。和Map/Populace/Society平级，设计见polit.md。
// 没有启用任何党派时只持有一份默认的GovernmentPolicy，什么都不做，经济结果和没有政治域时完全一致。
class Polit {
	// 存档：PolitSaveCodec直接读写私有字段(polit.md)。
	friend class PolitSaveCodec;
public:
	Polit(); // 党派工厂取自Registry
	~Polit();

	Polit(const Polit&) = delete;
	Polit& operator=(const Polit&) = delete;

	// 接上其它域并把自己持有的政策绑给Society(Society::BindPolicy)。Init和读档后都要调用；
	// Polit必须比Society活得久(析构时不碰Society)。
	void Bind(Map& map, Populace& populace, Society& society);

	// 只在新开局调用：每个启用的党派建一个实例，抽党员，选会议室。post给mod挑房间用。
	void Init(RequestHandle& request, const Time& now);

	// 每个WorldStep调一次(不受crossedDay限制)：月份变化时选举，推进党代会，清理离城/死亡党员。
	void Step(const Time& now);

	// 取走并清空待发的党代会通知(同Traffic::ConsumeStopEvents)。
	std::vector<MeetingNotice> ConsumeMeetingNotices();
	// 取走并清空待发的党首当选/卸任通知。
	std::vector<LeaderNotice> ConsumeLeaderNotices();

	// 月初选举(Step发现进入新月份时)：全体在城成年人投票，胜者成为执政党并调整政策基础值。测试也可直接调。
	void HoldElection(const Time& now);

	GovernmentPolicy& GetPolicy() { return policy; }
	const GovernmentPolicy& GetPolicy() const { return policy; }
	const PowerCatalog& GetPowers() const { return powers; }
	PowerCatalog& GetPowers() { return powers; }

	const std::vector<Party*>& GetParties() const { return parties; }
	Party* FindParty(const std::string& id) const;
	Party* GetRulingParty() const;
	const ElectionSummary& GetLastElection() const { return lastElection; }
	int GetLastMonthKey() const { return lastMonthKey; }

	// 查询：这个市民当前担任的权力id / 某项权力的担任者(只有执政党的权力)。
	std::vector<std::string> PowersOf(const Citizen* citizen) const;
	std::vector<Citizen*> HoldersOf(const std::string& powerId) const;

	static int MonthKeyOf(const Time& now) { return now.GetYear() * 12 + now.GetMonth(); }

private:
	// polit.cpp
	void RemoveGoneMembers(Party& party, const Time& now);
	void AssignPowers(Party& party, const Time& now);

	// polit.cpp：对每项政策把党派提议换算成相对当前值的比例(夹到[0.9,1.1])。
	std::vector<double> ComputeRatios(Party& party, const Time& now);
	void ApplyRatios(const std::vector<double>& ratios, const Time& now);

	// polit.cpp
	void UpdateCongress(Party& party, const Time& now);
	void ElectLeader(Party& party, const Time& now);
	void PushNotice(const Party& party, bool start);
	void PushLeaderNotice(const Party& party, Citizen* citizen, bool elected, const std::string& reason, Citizen* other, const Time& now);

	PartyFactory& factory;
	Map* map = nullptr;
	Populace* populace = nullptr;
	Society* society = nullptr;

	GovernmentPolicy policy;
	PowerCatalog powers;
	std::vector<Party*> parties;
	int lastMonthKey = 0;            // 0=还没记录过(第一次Step只记录不选举)
	std::vector<MeetingNotice> notices;
	std::vector<LeaderNotice> leaderNotices;
	ElectionSummary lastElection;
};


// 政治域日志：Core里所有政治事件只调PolitLog，由调用方决定落点(CoreTest写stdout/polit.log，UE接UE_LOG)。
// 每行格式 "[polit] <游戏时间> <类别> key=value ..."，机器可grep。没设sink时丢弃。见polit.md。
using PolitLogSink = std::function<void(const std::string&)>;

void SetPolitLogSink(PolitLogSink sink);
bool HasPolitLogSink();

void PolitLog(const Time& now, const std::string& category, const std::string& body);

// 日志里的小数统一格式(保留3位)。
std::string PolitNum(double value);


#define SAVE_SECTION_POLIT "world.polit"

// 政治域的存档读写，见polit.md。
class PolitSaveCodec {
public:
	static void Save(const Polit& polit, const Populace& populace, SaveArchive& archive);

	// 按存档重建Polit：政策值、各党(mod按id重建+状态)、党员/党首/会议室/执政期数/党代会进度/权力。
	// map/populace/society必须已按同一份存档恢复；成功时已经Bind好。
	// 没有该段或段损坏时返回nullptr并给出error。
	static Polit* Load(const SaveArchive& archive, Map& map, Populace& populace, Society& society, std::string& error);
};
