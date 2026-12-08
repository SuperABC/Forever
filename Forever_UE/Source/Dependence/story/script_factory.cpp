#include "script_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/random.h"


using namespace std;

void ScriptFactory::RegisterScript(const string& id, CreateFunc creator, DestroyFunc deleter) {
	// 重复注册同一id拒绝覆盖：已存活实例要用原来的deleter释放，被覆盖后会换成另一个mod的deleter
	if (registries.find(id) != registries.end()) {
		debugf(DebugLevel::Warning, "ScriptFactory::RegisterScript: id '%s' already registered, ignored.\n", id.c_str());
		return;
	}
	registries[id] = { creator, deleter };
}

ScriptMod* ScriptFactory::CreateScript(const string& id) {
	auto it = registries.find(id);
	if (it == registries.end())
		return nullptr;

	if (!IsEnabled(id)) return nullptr;

	auto argsIt = configuredArgs.find(id);
	ScriptMod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
	if (instance) {
		liveInstances[instance] = id;
		RandomRegistry::BindInstance(instance, id);
	}
	return instance;
}

void ScriptFactory::DestroyScript(ScriptMod* instance) {
	if (!instance)
		return;

	auto liveIt = liveInstances.find(instance);
	if (liveIt == liveInstances.end())
		return;

	auto regIt = registries.find(liveIt->second);
	if (regIt == registries.end()) {
		// 找不到deleter时Factory不能直接delete(实例由Mod DLL new出)，保留liveInstances记录不丢指针
		debugf(DebugLevel::Warning, "ScriptFactory::DestroyScript: no deleter for id '%s', instance kept alive.\n", liveIt->second.c_str());
		return;
	}
	regIt->second.deleter(instance);

	RandomRegistry::UnbindInstance(instance);
	liveInstances.erase(liveIt);
}

bool ScriptFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

vector<string> ScriptFactory::GetRegisteredIds() const {
	vector<string> ids;
	for (const auto& [id, entry] : registries) {
		if (configuredArgs.find(id) == configuredArgs.end()) continue;
		ids.push_back(id);
	}
	// 按id排序：registries是无序表，遍历顺序随桶数/插入历史变(卸载重载mod后会变)，调用方按这个顺序加权随机、依次占位，必须稳定。
	sort(ids.begin(), ids.end());
	return ids;
}

void ScriptFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int ScriptFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool ScriptFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

vector<pair<string, ScriptMod*>> ScriptFactory::GetLiveInstances() const {
	vector<pair<string, ScriptMod*>> result;
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
