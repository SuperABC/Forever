#include "station_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"


using namespace std;

void StationFactory::RegisterStation(const string& id, CreateFunc creator, DestroyFunc deleter,
	RoadAssignFunc assign) {
	if (!ModFactorySupport::BeginRegister(registries, id, "StationFactory")) return;
	registries[id] = { creator, deleter, assign };
}

StationMod* StationFactory::CreateStation(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void StationFactory::DestroyStation(StationMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "StationFactory");
}

bool StationFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& StationFactory::GetRegisteredIds() const {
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

void StationFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int StationFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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
	for (auto it = manualAssigns.begin(); it != manualAssigns.end();) {
		if (keep.count(it->first)) ++it;
		else it = manualAssigns.erase(it);
	}
	return removed;
}

bool StationFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

void StationFactory::AssignRoads(const string& id, const vector<Road*>& roads,
	RoadStationEmitFunc emit, void* context) const {
	auto it = registries.find(id);
	if (it != registries.end() && it->second.assign && IsEnabled(id)) {
		MOD_ID_CALL(it->first, it->second.assign(roads, emit, context));
	}
}

void StationFactory::RegisterManualAssign(const string& id, ManualAssignFunc assign) {
	if (manualAssigns.find(id) != manualAssigns.end()) {
		debugf(DebugLevel::Warning, "StationFactory::RegisterManualAssign: id '%s' already registered, ignored.\n", id.c_str());
		return;
	}
	manualAssigns[id] = assign;
}

bool StationFactory::HasManualAssign(const string& id) const {
	auto it = manualAssigns.find(id);
	return it != manualAssigns.end() && it->second && IsEnabled(id);
}

void StationFactory::AssignManualRoads(const string& id, const vector<Road*>& roads, const TransitData& data,
	RoadStationEmitFunc emit, void* context) const {
	if (!HasManualAssign(id)) return;
	MOD_ID_CALL(id, manualAssigns.at(id)(roads, data, emit, context));
}

const vector<pair<string, StationMod*>>& StationFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
