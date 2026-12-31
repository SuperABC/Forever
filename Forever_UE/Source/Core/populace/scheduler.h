#pragma once

#include "class.h"

#include "populace/scheduler_mod.h"
#include "populace/scheduler_factory.h"

#include "common/utility.h"

#include <string>
#include <unordered_map>
#include <vector>


// Scheduler：每个市民独占持有一个，构造时就绑定Citizen，详见scheduler.md。
class Scheduler {
	// 存档：PopulaceSaveCodec直接读写私有字段(populace.md)。
	friend class PopulaceSaveCodec;
public:
	Scheduler() = delete;
	Scheduler(SchedulerFactory* factory, ScriptFactory* scriptFactory, const std::string& id, Citizen* citizen);
	~Scheduler(); // factory->DestroyScheduler(mod)；delete script

	std::string GetType() const;
	Script* GetScript() const;

	void DailyPlan(const Time& currentTime, RequestHandle* request);
	const std::unordered_map<std::string, Time>& GetPlans() const;

	std::vector<Change*> ExecNode(const std::string& node, RequestHandle* request);

	// 市民的性别、生日已定：调mod的SetCitizen(female, birthday)让它填按性别年龄决定的属性。只在新建市民时调一次，读档不调。
	void SetCitizen();
	// mod声明的基础属性，空/0=没指定，见SchedulerMod。
	std::string GetGender() const;
	std::string GetBirthday() const;
	float GetHeight() const;
	float GetWeight() const;
	std::string GetAvatar() const;

	// 问mod今天去哪一档买(SchedulerMod::SelectService)，返回options的下标；mod返回越界时打警告、按assigned。
	int SelectService(const std::string& category, const std::vector<ServiceOption>& options, int64_t wealth, int assigned);

private:
	void SyncOccupant();

	SchedulerMod* mod;
	SchedulerFactory* factory;
	Script* script;
	Citizen* citizen; // 不持有所有权，只用于调用mod前同步occupantName
};
