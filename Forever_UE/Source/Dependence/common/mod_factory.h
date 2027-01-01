#pragma once

#include <string>
#include <unordered_map>

#include "common/random.h"
#include "common/utility.h"

// 24个concept工厂共用的注册/实例生命周期规则。具体工厂保留自己的公开虚接口和Entry的额外回调字段，
// 只在实现里转到这里，避免每种concept各抄一份安全细节。
namespace ModFactorySupport {
	template<typename EntryMap>
	bool BeginRegister(EntryMap& registries, const std::string& id, const char* factoryName) {
		if (registries.find(id) != registries.end()) {
			debugf(DebugLevel::Warning, "%s: id '%s' already registered, ignored.\n", factoryName, id.c_str());
			return false;
		}
		return true;
	}

	template<typename Mod, typename EntryMap>
	Mod* CreateInstance(EntryMap& registries, std::unordered_map<Mod*, std::string>& liveInstances,
		const std::unordered_map<std::string, std::string>& configuredArgs, const std::string& id) {
		auto it = registries.find(id);
		if (it == registries.end()) return nullptr;
		auto argsIt = configuredArgs.find(id);
		if (argsIt == configuredArgs.end()) return nullptr;
		Mod* instance = MOD_ID_CALL(it->first, it->second.creator(argsIt->second));
		if (!instance) return nullptr;
		try {
			liveInstances[instance] = id;
			RandomRegistry::BindInstance(instance, id);
			// 所有Mod基类都有SetProperty()，默认空实现；创建后统一在工厂里调一次。
			MOD_CALL(instance, instance->SetProperty());
			return instance;
		}
		catch (...) {
			// 半初始化实例不能留在工厂里；先解绑，再用注册时的deleter(在另一个DLL里)释放，最后把原异常交回CoreGuard。
			RandomRegistry::UnbindInstance(instance);
			liveInstances.erase(instance);
			it->second.deleter(instance);
			throw;
		}
	}

	template<typename Mod, typename EntryMap>
	void DestroyInstance(EntryMap& registries, std::unordered_map<Mod*, std::string>& liveInstances,
		Mod* instance, const char* factoryName) {
		if (!instance) return;
		auto liveIt = liveInstances.find(instance);
		if (liveIt == liveInstances.end()) return;
		auto regIt = registries.find(liveIt->second);
		if (regIt == registries.end() || !regIt->second.deleter) {
			debugf(DebugLevel::Warning, "%s: no deleter for id '%s', instance kept alive.\n",
				factoryName, liveIt->second.c_str());
			return;
		}
		regIt->second.deleter(instance);
		RandomRegistry::UnbindInstance(instance);
		liveInstances.erase(liveIt);
	}
}
