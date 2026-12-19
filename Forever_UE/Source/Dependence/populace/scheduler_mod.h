#pragma once

#include "common/mod.h"
#include "common/utility.h"
#include "common/handle.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class Change;

// 今天能去买的一档服务(同一大类、同一质量的各家合成一档)，见SchedulerMod::SelectService。
struct ServiceOption {
	int64_t price = 0;   // 这一档今天的最低单价，分
	float quality = 0.f;
};

// 设计见scheduler_mod.md。
class SchedulerMod {
public:
	SchedulerMod() = default;
	virtual ~SchedulerMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前只有党派用到(Party::GetDisplayName)，其余concept还没用上，见TODO.md。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填scriptModName/milestoneNames(不在构造函数里),Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// Script配置,同JobMod,见scheduler_mod.md。
	std::string scriptModName; // 空=无自定义ScriptMod;和milestoneNames都空则实例没有Script(GetScript()==nullptr),见MakeScript
	std::vector<std::string> milestoneNames;

	// 生成今天的调度表,写进this->plans(node名->触发时间)。负责下班之后的行为。post同JobMod::DailyPlan。
	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) = 0;

	// 执行一个到期节点:new Change*写进this->changes(所有权留在mod实例上),调用前已清空残留。
	virtual void ExecNode(const std::string& node, RequestHandle* request) {}

	// 这个市民今天要在category大类里买东西时(每天最多一次)，Core问去哪一档。options是今天全城有供应的各档，按质量从低到高；
	// wealth是他自己的资产(账户余额+存款+国债本金，分，可以为负)；assigned是Core已经替他选好的下标。
	// 返回要去的下标，原样返回assigned就是不改，越界按assigned。可以选买不起的(账户会变负)。选的档卖完了Core会换别的档。
	// 排在当天的DailyPlan之后。玩家正在操控的市民不自动买东西，不会问。见scheduler_mod.md。
	virtual int SelectService(const std::string& category, const std::vector<ServiceOption>& options, int64_t wealth, int assigned) {
		(void)category; (void)options; (void)wealth;
		return assigned;
	}

	// 当前绑定的市民姓名,由Scheduler在调用DailyPlan/ExecNode/SelectService前经SetOccupantName同步,同JobMod::occupantName。mod只读。
	std::string occupantName;
	// 同JobMod::SetOccupantName:虚函数、头文件实现,string在mod堆上分配释放。mod不要重写。
	virtual void SetOccupantName(const char* name) { occupantName = name ? name : ""; }

	std::unordered_map<std::string, Time> plans;
	std::vector<Change*> changes;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
