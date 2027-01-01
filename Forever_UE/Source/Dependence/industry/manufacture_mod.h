#pragma once

#include "common/mod.h"

#include <string>
#include <unordered_map>


// 设计见manufacture_mod.md。
class ManufactureMod {
public:
	ManufactureMod() = default;
	virtual ~ManufactureMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}
	// 子类在这里填targets(不在构造函数里)。
	virtual void SetTargets() = 0;

	std::unordered_map<std::string, int> targets; // 产品type -> 每天目标产几批(正整数)
	// 每天产能的波动：Core每天给这一种工坊(同mod id的全部工坊共用)抽一个期望1的指数随机系数乘到产能上，这里填封顶倍数。
	// 1=不波动。工坊自带的原料仓和产出仓按最大倍数等比放大。见manufacture_mod.md。
	float outputFluctuation = 1.f;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
