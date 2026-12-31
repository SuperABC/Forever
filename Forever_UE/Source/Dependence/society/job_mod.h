#pragma once

#include "common/mod.h"
#include "common/utility.h"
#include "common/handle.h"

#include <string>
#include <unordered_map>
#include <vector>

class Change;

// 设计见job_mod.md。
class JobMod {
public:
	JobMod() = default;
	// 在mod DLL自己的析构里释放最后一次ExecNode产出的Change(下一次ExecNode开头也会先清上一批)。
	virtual ~JobMod();

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填scriptModName/milestoneNames(不在构造函数里),Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	// Script配置:两个成员字段(mod声明意图,Core只读),见job_mod.md。
	std::string scriptModName; // 空=无自定义ScriptMod；和milestoneNames都空则实例没有Script(GetScript()==nullptr)，见MakeScript
	std::vector<std::string> milestoneNames;

	// 生成今天的调度表,写进this->plans(node名->触发时间)。
	// request:向Core发请求的句柄(见common/handle.h),查occupant家/工位的具体房间地址(Get "citizen home"/"citizen workplace")
	// (Core端实现见Core/populace/populace.cpp)。
	virtual void DailyPlan(const Time& currentTime, RequestHandle* request) = 0;

	// 执行一个到期节点:new Change*写进this->changes(所有权留在mod实例上),调用前已清空残留。post同DailyPlan。
	virtual void ExecNode(const std::string& node, RequestHandle* request) {}

	// 当前持有这份工作的市民姓名,由Job在调用ExecNode前经SetOccupantName同步(Dependence层看不到Citizen,只能传字符串)。mod只读。
	std::string occupantName;
	// Core写occupantName只能走这里:必须是虚函数、实现在头文件里,虚调用落到mod DLL里编译的那份,string在mod堆上分配释放
	// (Core直接赋值是跨DLL堆,见common/mod.md"跨DLL的内存")。mod不要重写。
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
