#include "service_factory.h"

#include "common/utility.h"

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"

#include <algorithm>


using namespace std;

void ServiceFactory::RegisterService(const string& id, CreateFunc creator, DestroyFunc deleter, CategoryFunc category, PowerFunc power) {
	if (!ModFactorySupport::BeginRegister(registries, id, "ServiceFactory")) return;
	registries[id] = { creator, deleter, category ? string(MOD_ID_CALL(id, category())) : string(), power };
	// 大类是需求和组织供给(ServiceOffer::type)对上的唯一依据；空着的话这个service不会生成任何需求。
	if (registries[id].category.empty()) {
		debugf(DebugLevel::Warning, "Service mod %s declares no category: it never generates any demand.\n", id.c_str());
	}
}

ServiceMod* ServiceFactory::CreateService(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

const string& ServiceFactory::GetCategory(const string& id) const {
	categoryCache = IsEnabled(id) ? registries.find(id)->second.category : string();
	return categoryCache;
}

float ServiceFactory::GetPower(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.power) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.power());
}

void ServiceFactory::DestroyService(ServiceMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "ServiceFactory");
}

bool ServiceFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& ServiceFactory::GetRegisteredIds() const {
	vector<string>& ids = registeredIdsCache;
	ids.clear();
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		ids.push_back(id);
	}
	sort(ids.begin(), ids.end());
	return ids;
}

void ServiceFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int ServiceFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool ServiceFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

const vector<pair<string, ServiceMod*>>& ServiceFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
