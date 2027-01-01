#pragma once

#include "map/room_mod.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>


class RoomFactory {
public:
	using CreateFunc = RoomMod*(*)(const std::string&);
	using DestroyFunc = void(*)(RoomMod*);
	// 房间声明的tag->权重(建筑按tag加权随机挑房间用)。返回mod内部static变量的const引用(调用方只读)，不跨DLL传递容器所有权。
	using TagsFunc = const std::unordered_map<std::string, float>&(*)();
	// 房间自带的component id(建筑分配这个房间时没给component就用它)；nullptr/空串=没声明。
	using ComponentFunc = const char*(*)();

	RoomFactory() = default;
	virtual ~RoomFactory() = default;

	// tags/component是可选的static函数(不需要实例)，见room_factory.md"tag与自带component"。
	virtual void RegisterRoom(const std::string& id, CreateFunc creator, DestroyFunc deleter,
		TagsFunc tags = nullptr, ComponentFunc component = nullptr);

	virtual RoomMod* CreateRoom(const std::string& id);

	// 房间自带的component id，未注册/未启用/没声明返回空串。
	virtual const std::string& GetComponent(const std::string& id) const;
	// 房间声明的tag->权重(mod的static表，只读)，未注册/未启用/没声明返回空表。
	virtual const std::unordered_map<std::string, float>& GetTags(const std::string& id) const;
	// 已启用、带这个tag且权重>0的房间(id, 权重)，按id排序(调用方按这个顺序加权随机，必须稳定)。
	virtual const std::vector<std::pair<std::string, float>>& GetTagCandidates(const std::string& tag) const;

	// 必须走注册时mod提供的deleter释放,不能Factory直接delete——跨DLL new/delete安全,
	// 通过liveInstances反查实例对应的注册id、再取出对应deleter调用。
	virtual void DestroyRoom(RoomMod* instance);

	virtual bool CheckRegistered(const std::string& id) const;
	virtual const std::vector<std::string>& GetRegisteredIds() const;

	// 当前存活的实例和它们的注册id——存档收集各mod的命名计数器/状态版本用。
	virtual const std::vector<std::pair<std::string, RoomMod*>>& GetLiveInstances() const;

	// 设置这个concept从config.json"room_mods"数组解析出的(id, 参数字符串)表,
	// 必须在调用方触发mod的RegisterModRooms导出函数之前调用,否则CreateRoom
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
		TagsFunc tags;
		ComponentFunc component;
	};

	std::unordered_map<std::string, Entry> registries;
	std::unordered_map<RoomMod*, std::string> liveInstances;
	std::unordered_map<std::string, std::string> configuredArgs;
	mutable std::vector<std::string> registeredIdsCache;
	mutable std::vector<std::pair<std::string, RoomMod*>> liveInstancesCache;
	mutable std::string componentCache;
	mutable std::vector<std::pair<std::string, float>> tagCandidatesCache;
};
