#include "party_factory.h"

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"

#include <algorithm>


using namespace std;

void PartyFactory::RegisterParty(const string& id, CreateFunc creator, DestroyFunc deleter) {
	if (!ModFactorySupport::BeginRegister(registries, id, "PartyFactory")) return;
	registries[id] = { creator, deleter };
}

PartyMod* PartyFactory::CreateParty(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void PartyFactory::DestroyParty(PartyMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "PartyFactory");
}

bool PartyFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& PartyFactory::GetRegisteredIds() const {
	vector<string>& ids = registeredIdsCache;
	ids.clear();
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		ids.push_back(id);
	}
	sort(ids.begin(), ids.end());
	return ids;
}

void PartyFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int PartyFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool PartyFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

const vector<pair<string, PartyMod*>>& PartyFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
