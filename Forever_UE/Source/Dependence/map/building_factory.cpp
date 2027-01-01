#include "building_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/mod_factory.h"

#include "../common/mod.h"
#include "common/random.h"


using namespace std;

void BuildingFactory::RegisterBuilding(const string& id, CreateFunc creator, DestroyFunc deleter,
	RandomAcreageFunc randomAcreage, AcreageBoundFunc acreageMin, AcreageBoundFunc acreageMax,
	PowerFunc power, AssignFunc assign) {
	if (!ModFactorySupport::BeginRegister(registries, id, "BuildingFactory")) return;
	registries[id] = { creator, deleter, randomAcreage, acreageMin, acreageMax, power, assign };
}

BuildingMod* BuildingFactory::CreateBuilding(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void BuildingFactory::DestroyBuilding(BuildingMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "BuildingFactory");
}

bool BuildingFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& BuildingFactory::GetRegisteredIds() const {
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

void BuildingFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int BuildingFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool BuildingFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

float BuildingFactory::RandomAcreage(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.randomAcreage) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.randomAcreage());
}

float BuildingFactory::GetAcreageMin(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.acreageMin) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.acreageMin());
}

float BuildingFactory::GetAcreageMax(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.acreageMax) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.acreageMax());
}

float BuildingFactory::GetPower(const string& id, AREA_TYPE area) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.power || area == AREA_PLACEHOLDER) return 0.f;   // 占位分区永远没有权重
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.power(area));
}

void BuildingFactory::Assign(const string& id, const vector<const Lot*>& lots,
	PlacementEmitFunc emit, void* context) const {
	auto it = registries.find(id);
	if (it != registries.end() && IsEnabled(id) && it->second.assign) {
		// --skip：只跳过Assign(显式占位)，mod仍启用——按权重分布(GetPower/FillRemainder)和路网预设落地都不受影响。
		if (ModArgs(configuredArgs.at(id)).GetBool("skip")) return;
		RandomScope scope(RandomRegistry::GetModStream(id));
		MOD_ID_CALL(it->first, it->second.assign(lots, emit, context));
	}
}

const vector<pair<string, BuildingMod*>>& BuildingFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
