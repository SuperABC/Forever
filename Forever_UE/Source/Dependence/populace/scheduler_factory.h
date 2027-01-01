#pragma once

#include "populace/scheduler_mod.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class SchedulerFactory {
public:
	using CreateFunc = SchedulerMod*(*)(const std::string&);
	using DestroyFunc = void(*)(SchedulerMod*);
	using PowerFunc = float(*)();
	// 保底人数：static int GetCount()，开局先保证这么多市民分到它。和权重互不影响：权重0=恰好这么多人，权重>0=至少这么多人。
	using CountFunc = int(*)();
	// 挑保底的人时的条件：static bool AcceptCitizen(int age, bool female)，只对GetCount()那几个人有效，按权重抽的不看。
	using AcceptFunc = bool(*)(int, bool);

	SchedulerFactory() = default;
	virtual ~SchedulerFactory() = default;

	// count、accept可以不给：没有保底人数 / 谁都可以。
	virtual void RegisterScheduler(const std::string& id, CreateFunc creator, DestroyFunc deleter, PowerFunc power,
		CountFunc count = nullptr, AcceptFunc accept = nullptr);

	virtual SchedulerMod* CreateScheduler(const std::string& id);

	// 转发调用注册时提供的static函数，不需要任何SchedulerMod实例存在。id未注册时返回0.f。
	// 供Populace::AssignSchedulers()建CDF做加权随机分配用，和OrganizationFactory::
	// GetPower同一个模式。
	virtual float GetPower(const std::string& id) const;
	// 同上，转发count/accept。id未注册或没给count返回0，没给accept一律返回true。count返回mod的原值，负数由Core按0处理。
	virtual int GetCount(const std::string& id) const;
	virtual bool AcceptCitizen(const std::string& id, int age, bool female) const;

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyScheduler(SchedulerMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, SchedulerMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"scheduler_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModSchedulers导出函数之前调用,否则CreateScheduler
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

private:
	// 启用=已注册且id在configuredArgs里,详见配对md。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
		PowerFunc power;
		CountFunc count;
		AcceptFunc accept;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<SchedulerMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, SchedulerMod*>> liveInstancesCache;
};
