#pragma once

#include "traffic/station_mod.h"
#include "map/transit.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class StationFactory {
public:
	using CreateFunc = StationMod*(*)(const std::string&);
	using DestroyFunc = void(*)(StationMod*);
	using RoadAssignFunc = void(*)(const std::vector<Road*>&, RoadStationEmitFunc, void*);
	// 手动站(编辑器"路网路线"画的公交站)：和RoadAssignFunc同一个static函数指针模式，多拿一份只读的TransitData。
	using ManualAssignFunc = void(*)(const std::vector<Road*>&, const TransitData&, RoadStationEmitFunc, void*);

	StationFactory() = default;
	virtual ~StationFactory() = default;

	virtual void RegisterStation(const std::string& id, CreateFunc creator, DestroyFunc deleter,
		RoadAssignFunc assign);

	virtual StationMod* CreateStation(const std::string& id);

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyStation(StationMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, StationMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"station_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModStations导出函数之前调用,否则CreateStation
	// 拿实例创建时查不到对应参数。
	virtual void SetModArgs(const std::unordered_map<std::string, std::string>& argsById);

	// 注销不在keepIds里的注册项，返回注销了几个。注册项里的函数指针指向mod dll的代码，dll卸载前必须先注销；
	// 还有存活实例的id要留在keepIds里(销毁它要用注册时的deleter)。见Core/common/registry.md"卸载"。
	virtual int UnregisterExcept(const std::unordered_set<std::string>& keepIds);

	// 转发调用注册时提供的static函数，不需要任何StationMod实例存在——和BuildingFactory::Assign
	// 同一个模式(见building_factory.h)。id未注册/未启用时直接不调用emit。
	virtual void AssignRoads(const std::string& id, const std::vector<Road*>& roads,
		RoadStationEmitFunc emit, void* context) const;

	// 可选：给id登记手动站的摆放函数(没登记=这个mod不支持手动站)。追加在类末尾，不动已有虚函数。
	virtual void RegisterManualAssign(const std::string& id, ManualAssignFunc assign);
	virtual bool HasManualAssign(const std::string& id) const;
	// 转发id登记的ManualAssignFunc；id未注册/未启用/没登记手动函数时不调用emit。
	virtual void AssignManualRoads(const std::string& id, const std::vector<Road*>& roads, const TransitData& data,
		RoadStationEmitFunc emit, void* context) const;

private:
	// 启用=已注册且id在configuredArgs里,详见配对md。
	bool IsEnabled(const std::string& id) const;

	struct Entry {
		CreateFunc creator;
		DestroyFunc deleter;
		RoadAssignFunc assign;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<StationMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	std::unordered_map<std::string, ManualAssignFunc> manualAssigns;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, StationMod*>> liveInstancesCache;
};
