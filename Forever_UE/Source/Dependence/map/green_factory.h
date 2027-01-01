#pragma once

#include "map/green_mod.h"
#include "map/geometry.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class GreenFactory {
public:
	using CreateFunc = GreenMod*(*)(const std::string&);
	using DestroyFunc = void(*)(GreenMod*);
	using PowerFunc = float(*)();

	GreenFactory() = default;
	virtual ~GreenFactory() = default;

	virtual void RegisterGreen(const std::string& id, CreateFunc creator, DestroyFunc deleter,
		PowerFunc powerFree, PowerFunc powerLinked);

	virtual GreenMod* CreateGreen(const std::string& id);

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyGreen(GreenMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, GreenMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"green_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModGreens导出函数之前调用,否则CreateGreen
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

	// 转发调用注册时提供的static权重函数，不需要任何GreenMod实例存在。id未注册/未启用返回0.f。
	// Free=没连路网的绿化区，Linked=连了路网的绿化区。
	virtual float GetPowerFree(const std::string& id) const;
	virtual float GetPowerLinked(const std::string& id) const;

private:
	// 启用=已注册且id在configuredArgs里,详见配对md。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
		PowerFunc powerFree;
		PowerFunc powerLinked;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<GreenMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, GreenMod*>> liveInstancesCache;
};
