#include "service_factory.h"

#include "common/utility.h"

#include "common/error.h"

#include "common/random.h"

#include <algorithm>


using namespace std;

void ServiceFactory::RegisterService(const string& id, CreateFunc creator, DestroyFunc deleter, CategoryFunc category, PowerFunc power) {
	registries[id] = { creator, deleter, category ? string(category()) : string(), power };
	// 大类是需求和组织供给(ServiceOffer::type)对上的唯一依据；空着的话这个service不会生成任何需求。
	if (registries[id].category.empty()) {
		debugf(DebugLevel::Warning, "Service mod %s declares no category: it never generates any demand.\n", id.c_str());
	}
}

ServiceMod* ServiceFactory::CreateService(const string& id) {
	auto it = registries.find(id);
	if (it == registries.end())
		return nullptr;

	if (!IsEnabled(id)) return nullptr;

	auto argsIt = configuredArgs.find(id);
	ServiceMod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
	if (instance) {
		liveInstances[instance] = id;
		RandomRegistry::BindInstance(instance, id);
		instance->SetProperty();
	}
	return instance;
}

string ServiceFactory::GetCategory(const string& id) const {
	if (!IsEnabled(id)) return string();
	return registries.find(id)->second.category;
}

float ServiceFactory::GetPower(const string& id) const {
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.power) return 0.f;
	RandomScope scope(RandomRegistry::GetModStream(id));
	return MOD_ID_CALL(it->first, it->second.power());
}

void ServiceFactory::DestroyService(ServiceMod* instance) {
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

bool ServiceFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

vector<string> ServiceFactory::GetRegisteredIds() const {
	vector<string> ids;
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

bool ServiceFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

vector<pair<string, ServiceMod*>> ServiceFactory::GetLiveInstances() const {
	vector<pair<string, ServiceMod*>> result;
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
