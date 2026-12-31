#include "vehicle_factory.h"

#include <algorithm>

#include "common/utility.h"

#include "common/error.h"

#include "common/random.h"


using namespace std;

void VehicleFactory::RegisterVehicle(const string& id, CreateFunc creator, DestroyFunc deleter, CategoryFunc category) {
	registries[id] = { creator, deleter, category ? string(category()) : string() };
	// 种类决定这辆车能停进哪些车位、能被哪些逻辑挑中；空着的话它哪儿都停不了。这是mod漏写了GetCategory()，报出来。
	if (registries[id].category.empty()) {
		debugf(DebugLevel::Warning, "Vehicle mod %s declares no category: its vehicles fit no parking slot and are never picked by category.\n", id.c_str());
	}
}

string VehicleFactory::GetCategory(const string& id) const {
	if (!IsEnabled(id)) return string();
	return registries.find(id)->second.category;
}

vector<string> VehicleFactory::GetIdsByCategory(const string& category) const {
	vector<string> ids;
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
	auto it = registries.find(id);
	if (it == registries.end())
		return nullptr;

	if (!IsEnabled(id)) return nullptr;

	auto argsIt = configuredArgs.find(id);
	VehicleMod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
	if (instance) {
		liveInstances[instance] = id;
		RandomRegistry::BindInstance(instance, id);
	}
	return instance;
}

void VehicleFactory::DestroyVehicle(VehicleMod* instance) {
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

bool VehicleFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

vector<string> VehicleFactory::GetRegisteredIds() const {
	vector<string> ids;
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

bool VehicleFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

vector<pair<string, VehicleMod*>> VehicleFactory::GetLiveInstances() const {
	vector<pair<string, VehicleMod*>> result;
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
