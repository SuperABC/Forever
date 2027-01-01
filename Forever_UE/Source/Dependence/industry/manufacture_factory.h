#pragma once

#include "industry/manufacture_mod.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class ManufactureFactory {
public:
	using CreateFunc = ManufactureMod*(*)(const std::string&);
	using DestroyFunc = void(*)(ManufactureMod*);

	ManufactureFactory() = default;
	virtual ~ManufactureFactory() = default;

	virtual void RegisterManufacture(const std::string& id, CreateFunc creator, DestroyFunc deleter);

	virtual ManufactureMod* CreateManufacture(const std::string& id);

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyManufacture(ManufactureMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, ManufactureMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"manufacture_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModManufactures导出函数之前调用,否则CreateManufacture
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

private:
	// 启用=已注册且id在configuredArgs里,详见配对md。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<ManufactureMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, ManufactureMod*>> liveInstancesCache;
};
