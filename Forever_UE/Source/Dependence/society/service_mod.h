#pragma once

#include "common/mod.h"
#include "common/utility.h"

#include <cstdint>
#include <string>


// 设计见service_mod.md。一个ServiceMod声明一类市民需求(属于哪个大类、每天涨多少、预算怎么定、
// 需求值和玩家状态百分数怎么互相换算)。纯数据+无状态函数，不保存运行时状态；Core每个启用的id开局建一个实例，一局里不增删。
class ServiceMod {
public:
	ServiceMod() = default;
	virtual ~ServiceMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字，默认退回GetName()，见Dependence/README.md。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;

	// 子类在这里填下面的字段(不在构造函数里)，ServiceFactory::CreateService创建实例后立刻调一次。
	virtual void SetProperty() {}

	// 这个大类在暂停面板状态栏里的显示名(比如"饱食度")。同一大类多个mod显示名不同时Core只用一个并警告。
	std::string statusName;
	// 线上服务(比如看视频)不需要市民出门；线下服务以后会产生实际出行。现在只存着，没有用到。
	bool online = false;

	// 每天需求的波动幅度[0,1]，0=不波动：未被操控的市民每天涨的需求=DailyDemand×个人系数×全城系数，系数在[1−幅度, 1+幅度]里均匀随机(期望1)。
	// 个人系数每人每天各抽一次，让每个人两次购买的间隔不规则；全城系数这种服务每天抽一次、大家共用，让全城总需求有旺淡。
	float personalFluctuation = 0.f;
	float cityFluctuation = 0.f;

	// 这个市民每天增加多少需求。wealth是市民自己的财富(账户余额+存款+国债本金，分)，age是周岁。
	// Core每人每天只调一次(玩家跨天或换操控时调一次)，结果必须有限且不为负。
	virtual float DailyDemand(int64_t wealth, int age) const { (void)wealth; (void)age; return 0.f; }

	// 预算=f(整户财富)，单位分。wealth是整户全体成员的账户余额+存款+国债本金之和(同DailyDemand的财富口径，2026-12-12起；
	// 之前只看活期余额)，可以为负。Core用"预算÷整户今天这个大类要买的份数"当单位预算挑质量档，见Core/society/economy.md。
	virtual int64_t Budget(int64_t wealth) const { return wealth; }

	// 需求值(份)和状态百分数([0,100])互相换算，以及玩家的百分数按游戏秒数扣减。dailyDemand是这个市民当前的每天需求。
	// 约定：DemandToPercent(0, daily)=100；PercentToDemand(0, daily)是需求上限(有限，daily为0时可以为0)；
	// 需求值->百分数->需求值不变；百分数扣减一天(86400秒)再换回需求值=需求值+daily(超过上限按上限)。ModTest逐条检查。
	virtual float DemandToPercent(float demand, float dailyDemand) const { (void)demand; (void)dailyDemand; return 100.f; }
	virtual float PercentToDemand(float percent, float dailyDemand) const { (void)percent; (void)dailyDemand; return 0.f; }
	virtual float DecayPercent(float percent, double seconds, float dailyDemand) const { (void)seconds; (void)dailyDemand; return percent; }

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
