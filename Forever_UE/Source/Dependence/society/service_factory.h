#pragma once

#include "society/service_mod.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>


class ServiceFactory {
public:
	using CreateFunc = ServiceMod*(*)(const std::string&);
	using DestroyFunc = void(*)(ServiceMod*);
	// 大类("food"/"video"...)：每个具体ServiceMod子类的static const char* GetCategory()，不需要实例——和
	// VehicleFactory::CategoryFunc同一个模式(返回字面量指针，工厂在宿主侧拷成自己的string)。多个service可以共用一个大类。
	using CategoryFunc = const char*(*)();
	// 同一大类里按姓名分配市民时的权重：static float GetPower()，和OrganizationFactory::PowerFunc同一个模式。
	using PowerFunc = float(*)();

	ServiceFactory() = default;
	virtual ~ServiceFactory() = default;

	virtual void RegisterService(const std::string& id, CreateFunc creator, DestroyFunc deleter, CategoryFunc category, PowerFunc power);

	virtual ServiceMod* CreateService(const std::string& id);

	// 注册时拷下来的大类，id未注册/未启用返回空串。
	virtual const std::string& GetCategory(const std::string& id) const;
	// 转发调用注册时提供的static权重函数，不需要实例。id未注册/未启用返回0.f。返回mod的原值，夹紧在Core(ClampModWeight)。
	virtual float GetPower(const std::string& id) const;

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyService(ServiceMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	// 已启用的id，按字典序排序(Core按这个顺序建实例、按权重分配市民，必须稳定)。
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, ServiceMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"service_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModServices导出函数之前调用,否则CreateService
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

private:
	// 启用=已注册且id在configuredArgs里。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
		std::string category; // 注册时在宿主侧从CategoryFunc拷出来
		PowerFunc power;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<ServiceMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, ServiceMod*>> liveInstancesCache;
	mutable std::string categoryCache;
};
