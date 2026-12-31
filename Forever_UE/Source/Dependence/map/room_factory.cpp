#include "room_factory.h"

#include <algorithm>

#include "common/error.h"

#include "common/random.h"


using namespace std;

void RoomFactory::RegisterRoom(const string& id, CreateFunc creator, DestroyFunc deleter, TagsFunc tags, ComponentFunc component) {
	registries[id] = { creator, deleter, tags, component };
}

string RoomFactory::GetComponent(const string& id) const {
	if (!IsEnabled(id)) return "";
	const Entry& entry = registries.find(id)->second;
	if (!entry.component) return "";
	const char* component = MOD_ID_CALL(id, entry.component());
	return component ? string(component) : string();
}

const unordered_map<string, float>& RoomFactory::GetTags(const string& id) const {
	static const unordered_map<string, float> empty;
	auto it = registries.find(id);
	if (!IsEnabled(id) || !it->second.tags) return empty;
	return MOD_ID_CALL(it->first, it->second.tags());
}

vector<pair<string, float>> RoomFactory::GetTagCandidates(const string& tag) const {
	vector<pair<string, float>> candidates;
	for (const string& id : GetRegisteredIds()) {
		// 只读mod的static表，字符串/数值在这一侧拷贝(跨DLL分配器)。
		const unordered_map<string, float>& tags = GetTags(id);
		auto it = tags.find(tag);
		if (it != tags.end() && it->second > 0.f) candidates.emplace_back(id, it->second);
	}
	return candidates;
}

RoomMod* RoomFactory::CreateRoom(const string& id) {
	auto it = registries.find(id);
	if (it == registries.end())
		return nullptr;

	if (!IsEnabled(id)) return nullptr;

	auto argsIt = configuredArgs.find(id);
	RoomMod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
	if (instance) {
		liveInstances[instance] = id;
		RandomRegistry::BindInstance(instance, id);
	}
	return instance;
}

void RoomFactory::DestroyRoom(RoomMod* instance) {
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

bool RoomFactory::CheckRegistered(const string& id) const {
	return IsEnabled(id);
}

vector<string> RoomFactory::GetRegisteredIds() const {
	vector<string> ids;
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

bool RoomFactory::IsEnabled(const string& id) const {
	return registries.find(id) != registries.end() && configuredArgs.find(id) != configuredArgs.end();
}

vector<pair<string, RoomMod*>> RoomFactory::GetLiveInstances() const {
	vector<pair<string, RoomMod*>> result;
	result.reserve(liveInstances.size());
	for (auto& [instance, id] : liveInstances) result.emplace_back(id, instance);
	return result;
}
