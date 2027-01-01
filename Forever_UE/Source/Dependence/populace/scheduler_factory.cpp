#include "scheduler_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"


using namespace std;

void SchedulerFactory::RegisterScheduler(const string& id, CreateFunc creator, DestroyFunc deleter, PowerFunc power,
	CountFunc count, AcceptFunc accept) {
	if (!ModFactorySupport::BeginRegister(registries, id, "SchedulerFactory")) return;
	registries[id] = { creator, deleter, power, count, accept };
}

SchedulerMod* SchedulerFactory::CreateScheduler(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void SchedulerFactory::DestroyScheduler(SchedulerMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "SchedulerFactory");
}

bool SchedulerFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& SchedulerFactory::GetRegisteredIds() const {
	vector<string>& ids = registeredIdsCache;
	ids.clear();
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		ids.push_back(id);
	}
	// 按id排序：registries是无序表，遍历顺序随桶数/插入历史变(卸载重载mod后会变)，调用方按这个顺序加权随机、依次占位，必须稳定。
	sort(ids.begin(), ids.end());
	return ids;
}

void SchedulerFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int SchedulerFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
	// 仍有存活实例的id必须保留原deleter，不能因为调用方漏传就丢掉。
	auto keep = keepIds;
	for (const auto& [instance, id] : liveInstances) keep.insert(id);
	int removed = 0;
	for (auto it = registries.begin(); it != registries.end();) {
		if (keep.count(it->first)) {
			++it;
			continue;
		}
		it = registries.erase(it);
		removed++;
	}
	return removed;
}

bool SchedulerFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

float SchedulerFactory::GetPower(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.power) return 0.f;
	return MOD_ID_CALL(it->first, it->second.power());
}

int SchedulerFactory::GetCount(const string& id) const {
	auto it = registries.find(id);
	return IsEnabled(id) && it->second.count ? MOD_ID_CALL(it->first, it->second.count()) : 0;
}

bool SchedulerFactory::AcceptCitizen(const string& id, int age, bool female) const {
	auto it = registries.find(id);
	return IsEnabled(id) && it->second.accept ? MOD_ID_CALL(it->first, it->second.accept(age, female)) : true;
}

const vector<pair<string, SchedulerMod*>>& SchedulerFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
