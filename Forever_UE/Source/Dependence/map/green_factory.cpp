#include "green_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"


using namespace std;

void GreenFactory::RegisterGreen(const string& id, CreateFunc creator, DestroyFunc deleter,
	PowerFunc powerFree, PowerFunc powerLinked) {
	if (!ModFactorySupport::BeginRegister(registries, id, "GreenFactory")) return;
	registries[id] = { creator, deleter, powerFree, powerLinked };
}

GreenMod* GreenFactory::CreateGreen(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void GreenFactory::DestroyGreen(GreenMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "GreenFactory");
}

bool GreenFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& GreenFactory::GetRegisteredIds() const {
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

void GreenFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int GreenFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool GreenFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

float GreenFactory::GetPowerFree(const string& id) const {
	auto it = registries.find(id);
	if (it == registries.end() || !IsEnabled(id) || !it->second.powerFree) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.powerFree());
}

float GreenFactory::GetPowerLinked(const string& id) const {
	auto it = registries.find(id);
	if (it == registries.end() || !IsEnabled(id) || !it->second.powerLinked) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.powerLinked());
}

const vector<pair<string, GreenMod*>>& GreenFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
