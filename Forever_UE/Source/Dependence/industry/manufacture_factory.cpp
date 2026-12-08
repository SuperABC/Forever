#include "manufacture_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/random.h"


using namespace std;

void ManufactureFactory::RegisterManufacture(const string& id, CreateFunc creator, DestroyFunc deleter) {
	registries[id] = { creator, deleter };
}

ManufactureMod* ManufactureFactory::CreateManufacture(const string& id) {
	auto it = registries.find(id);
	if (it == registries.end())
		return nullptr;

	if (!IsEnabled(id)) return nullptr;

	auto argsIt = configuredArgs.find(id);
	ManufactureMod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
	if (instance) {
		liveInstances[instance] = id;
		RandomRegistry::BindInstance(instance, id);
	}
	return instance;
}

void ManufactureFactory::DestroyManufacture(ManufactureMod* instance) {
	if (!instance)
		return;

	auto liveIt = liveInstances.find(instance);
	if (liveIt == liveInstances.end())
		return;

	auto regIt = registries.find(liveIt->second);
	if (regIt != registries.end())
		regIt->second.deleter(instance);

	RandomRegistry::UnbindInstance(instance);
	liveInstances.erase(liveIt);
}

bool ManufactureFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

vector<string> ManufactureFactory::GetRegisteredIds() const {
	vector<string> ids;
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		ids.push_back(id);
	}
	// 按id排序：registries是无序表，遍历顺序随桶数/插入历史变(卸载重载mod后会变)，调用方按这个顺序加权随机、依次占位，必须稳定。
	sort(ids.begin(), ids.end());
	return ids;
}

void ManufactureFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int ManufactureFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
	int removed = 0;
	for (auto it = registries.begin(); it != registries.end();) {
		if (keepIds.count(it->first)) {
			++it;
			continue;
		}
		it = registries.erase(it);
		removed++;
	}
	return removed;
}

bool ManufactureFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

vector<pair<string, ManufactureMod*>> ManufactureFactory::GetLiveInstances() const {
	vector<pair<string, ManufactureMod*>> result;
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
