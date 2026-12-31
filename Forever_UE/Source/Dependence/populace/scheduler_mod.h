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
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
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

	// ---- 市民的基础属性和外观(2026-12-22)，见scheduler_mod.md"基础属性" ----
	// mod自己声明、Core只读的字段。都是"空/0=不指定"：不指定的由主程序自己定(性别生日按人口系统，身高体重按性别的标准值随机，
	// avatar自动挑头像)。spawn_npc里写了的字段优先于这里的。
	std::string gender;   // "male"/"female"(或"男"/"女")。只对spawn_npc创建的市民生效，见scheduler_mod.md
	std::string birthday; // 带日期的写法，如"2000-08-31"。只对spawn_npc创建的市民生效
	float height = 0.f;   // 成年身高，厘米。15岁以前的身高由主程序按成长曲线从它推算
	float weight = 0.f;   // 成年体重，公斤
	std::string avatar;   // 头像图片(Resource/Avatars下不带扩展名的相对路径，或"/"开头的UE贴图)，或"/"开头的骨骼网格(直接当角色，骨骼要和主程序的人物骨架一致)
	// 这个市民的性别和生日定下来以后调一次(只在新建市民时，读档不调)，随后Core读height/weight/avatar。
	// 要按性别、年龄决定的属性在这里填(比如男女用不同的模型)；和性别无关的可以直接在SetProperty里填。这里可以用GetRandom。
	virtual void SetCitizen(bool female, const Time& born) { (void)female; (void)born; }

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
