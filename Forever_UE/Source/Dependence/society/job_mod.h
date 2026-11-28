#pragma once

#include "common/mod_test.h"
#include "common/mod_state.h"
#include "common/utility.h"
#include "common/request_handle.h"

#include <string>
#include <unordered_map>
#include <vector>

class Change;

// 设计见job_mod.md。
class JobMod {
public:
	JobMod() = default;
	virtual ~JobMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前只有党派用到(Party::GetDisplayName)，其余concept还没用上，见TODO.md。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod_test.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填scriptModName/milestoneNames(不在构造函数里),Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// Script配置:两个成员字段(mod声明意图,Core只读),见job_mod.md。
	std::string scriptModName; // 空=无自定义ScriptMod；和milestoneNames都空则实例没有Script(GetScript()==nullptr)，见MakeScript
	std::vector<std::string> milestoneNames;

	// 生成今天的调度表,写进this->plans(node名->触发时间)。
	// request:向Core发请求的句柄(见common/request_handle.h),查occupant家/工位的具体房间地址(Get "citizen home"/"citizen workplace")
	// (Core端实现见Core/populace/populace_requests.cpp)。
	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) = 0;

	// 执行一个到期节点:new Change*写进this->changes(所有权留在mod实例上),调用前已清空残留。post同DailyPlan。
	virtual void ExecNode(const std::string& node, RequestHandle* request) {}

	// 当前持有这份工作的市民姓名,由Job在调用ExecNode前同步(Dependence层看不到Citizen,只能传字符串)。
	std::string occupantName;

	std::unordered_map<std::string, Time> plans;
	std::vector<Change*> changes;

	// ---- 存档(见common/mod_state.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
