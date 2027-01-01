#pragma once

#include "map/roadnet_mod.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class RoadnetFactory {
public:
	using CreateFunc = RoadnetMod*(*)(const std::string&);
	using DestroyFunc = void(*)(RoadnetMod*);

	RoadnetFactory() = default;
	virtual ~RoadnetFactory() = default;

	virtual void RegisterRoadnet(const std::string& id, CreateFunc creator, DestroyFunc deleter);

	virtual RoadnetMod* CreateRoadnet(const std::string& id);

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyRoadnet(RoadnetMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, RoadnetMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"roadnet_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModRoadnets导出函数之前调用,否则CreateRoadnet
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

private:
	// 启用=已注册且id在configuredArgs里,和其它Factory一样。这个concept是单选的(config里只应该启用一个),
	// "用哪一个"由Core从Config::GetUniqueConceptMod取,Factory不管。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<RoadnetMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, RoadnetMod*>> liveInstancesCache;
};
