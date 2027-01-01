#include "vehicle_factory.h"

#include <algorithm>

#include "common/utility.h"

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"


using namespace std;

void VehicleFactory::RegisterVehicle(const string& id, CreateFunc creator, DestroyFunc deleter, CategoryFunc category) {
	if (!ModFactorySupport::BeginRegister(registries, id, "VehicleFactory")) return;
	registries[id] = { creator, deleter, category ? string(MOD_ID_CALL(id, category())) : string() };
	// 种类决定这辆车能停进哪些车位、能被哪些逻辑挑中；空着的话它哪儿都停不了。这是mod漏写了GetCategory()，报出来。
	if (registries[id].category.empty()) {
		debugf(DebugLevel::Warning, "Vehicle mod %s declares no category: its vehicles fit no parking slot and are never picked by category.\n", id.c_str());
	}
}

const string& VehicleFactory::GetCategory(const string& id) const {
	categoryCache = IsEnabled(id) ? registries.find(id)->second.category : string();
	return categoryCache;
}

const vector<string>& VehicleFactory::GetIdsByCategory(const string& category) const {
	vector<string>& ids = idsByCategoryCache;
	ids.clear();
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		if (entry.category == category) ids.push_back(id);
	}
	// registries是unordered_map，遍历顺序跟着哈希表的历史走(卸载重载mod后会变)；调用方按下标随机挑车型，所以这里排好序，
	// 同一个种子挑到的车型才每次一样。
	sort(ids.begin(), ids.end());
	return ids;
}

VehicleMod* VehicleFactory::CreateVehicle(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void VehicleFactory::DestroyVehicle(VehicleMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "VehicleFactory");
}

bool VehicleFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& VehicleFactory::GetRegisteredIds() const {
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

void VehicleFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int VehicleFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool VehicleFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

const vector<pair<string, VehicleMod*>>& VehicleFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
