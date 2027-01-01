#include "room_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/mod_factory.h"

#include "common/random.h"


using namespace std;

void RoomFactory::RegisterRoom(const string& id, CreateFunc creator, DestroyFunc deleter, TagsFunc tags, ComponentFunc component) {
	if (!ModFactorySupport::BeginRegister(registries, id, "RoomFactory")) return;
	registries[id] = { creator, deleter, tags, component };
}

const string& RoomFactory::GetComponent(const string& id) const {
	componentCache.clear();
	if (!IsEnabled(id)) return componentCache;
	const Entry& entry = registries.find(id)->second;
	if (!entry.component) return componentCache;
	const char* component = MOD_ID_CALL(id, entry.component());
	if (component) componentCache = component;
	return componentCache;
}

const unordered_map<string, float>& RoomFactory::GetTags(const string& id) const {
	static const unordered_map<string, float> empty;
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.tags) return empty;
	return MOD_ID_CALL(it->first, it->second.tags());
}

const vector<pair<string, float>>& RoomFactory::GetTagCandidates(const string& tag) const {
	vector<pair<string, float>>& candidates = tagCandidatesCache;
	candidates.clear();
	for (const string& id : GetRegisteredIds()) {
		// 只读mod的static表，字符串/数值在这一侧拷贝(跨DLL分配器)。
		const unordered_map<string, float>& tags = GetTags(id);
		auto it = tags.find(tag);
		if (it != tags.end() && it->second > 0.f) candidates.emplace_back(id, it->second);
	}
	return candidates;
}

RoomMod* RoomFactory::CreateRoom(const string& id) {
	return ModFactorySupport::CreateInstance(registries, liveInstances, configuredArgs, id);
}

void RoomFactory::DestroyRoom(RoomMod* instance) {
	ModFactorySupport::DestroyInstance(registries, liveInstances, instance, "RoomFactory");
}

bool RoomFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

const vector<string>& RoomFactory::GetRegisteredIds() const {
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

void RoomFactory::SetModArgs(const unordered_map<string, string>& argsById) {
	configuredArgs = argsById;
}

int RoomFactory::UnregisterExcept(const unordered_set<string>& keepIds) {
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

bool RoomFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

const vector<pair<string, RoomMod*>>& RoomFactory::GetLiveInstances() const {
	auto& result = liveInstancesCache;
	result.clear();
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
