#include "event.h"

#include <cstdio>
#include <unordered_map>


using namespace std;

namespace {
	// vec3 local：name="(x, y, z)"字符串 + name.x/name.y/name.z浮点分量。
	void StoreVec3(map<string, ValueType>& fields, const string& name, double x, double y, double z) {
		char text[128];
		snprintf(text, sizeof(text), "(%g, %g, %g)", x, y, z);
		fields[name] = ValueType(string(text));
		fields[name + ".x"] = ValueType(x);
		fields[name + ".y"] = ValueType(y);
		fields[name + ".z"] = ValueType(z);
	}

	// 纯字符串字段的匹配（位置/站点/载具/资产事件共用，名字沿用最初的位置类事件）：触发条件里的字段是表达式，留空表示不限。
	bool MatchLocationField(const string& expr, const string& actual, const ScriptContext& context) {
		return expr.empty() || ToString(EvaluateExpression(expr, context)) == actual;
	}

	// 下标就是EventKind的数值，顺序必须和event.h里的FOREVER_EVENT_LIST一致。
	const string kEventKindNames[] = {
#define X(kind, name) #name,
		FOREVER_EVENT_LIST(X)
#undef X
	};
	constexpr int kEventKindCount = static_cast<int>(sizeof(kEventKindNames) / sizeof(kEventKindNames[0]));
	static_assert(kEventKindCount == static_cast<int>(EventKind::PartyLeader) + 1, "kEventKindNames must list every EventKind");
}

const string& EventKindName(EventKind kind) {
	static const string unknown;
	const int index = static_cast<int>(kind);
	return index >= 0 && index < kEventKindCount ? kEventKindNames[index] : unknown;
}

bool FindEventKind(const string& name, EventKind& outKind) {
	static const unordered_map<string, EventKind> kinds = [] {
		unordered_map<string, EventKind> map;
		for (int i = 0; i < kEventKindCount; i++) map.emplace(kEventKindNames[i], static_cast<EventKind>(i));
		return map;
	}();
	auto it = kinds.find(name);
	if (it == kinds.end()) return false;
	outKind = it->second;
	return true;
}

Event::Event(EventKind kind) :
	kind(kind), condition() {

}

Event::~Event() {

}

bool Event::Match(Event* e, const ScriptContext& context) {
	if (!e) return false;
	return GetKind() == e->GetKind();
}

EventKind Event::GetKind() const {
	return kind;
}

const string& Event::GetType() const {
	return EventKindName(kind);
}

Event* Event::ParseJson(EventKind kind, const JsonValue& obj) {
	switch (kind) {
#define X(kind, name) case EventKind::kind: return kind##Event::ParseJson(obj);
		FOREVER_EVENT_LIST(X)
#undef X
	default:
		THROW_EXCEPTION(InternalException, "Event kind has no parser.\n");
	}
}

const std::string& Event::GetCondition() const {
	return condition;
}

void Event::SetCondition(const std::string& condition) {
	this->condition = condition;
}

bool Event::GetLocalValue(const string& name, const ValueReceiver& receive) const {
	return false;
}

GameStartEvent::GameStartEvent() :
	Event(EventKind::GameStart) {

}

GameStartEvent::~GameStartEvent() {

}

Event* GameStartEvent::ParseJson(const JsonValue& obj) {
	return new GameStartEvent();
}

GlobalMessageEvent::GlobalMessageEvent(std::string message) :
	Event(EventKind::GlobalMessage),
	message(move(message)) {

}

GlobalMessageEvent::~GlobalMessageEvent() {

}

Event* GlobalMessageEvent::ParseJson(const JsonValue& obj) {
	// message可以省略(留空=收到任何全局消息都触发)，见GlobalMessageEvent::Match。
	return new GlobalMessageEvent(obj["message"].AsString());
}

bool GlobalMessageEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<GlobalMessageEvent*>(e);
	if (!message.empty() && ToString(EvaluateExpression(message, context)) != other->message) return false;
	return true;
}

bool GlobalMessageEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "message") { receive(ValueType(message)); return true; }
	return false;
}

void GlobalMessageEvent::SetMessage(std::string message) {
	this->message = move(message);
}

const std::string& GlobalMessageEvent::GetMessage() const {
	return message;
}

OptionDialogEvent::OptionDialogEvent(std::string name, std::string option) :
	Event(EventKind::OptionDialog),
	name(move(name)), option(move(option)) {

}

OptionDialogEvent::~OptionDialogEvent() {

}

Event* OptionDialogEvent::ParseJson(const JsonValue& obj) {
	return new OptionDialogEvent(obj["name"].AsString(), obj["option"].AsString());
}

bool OptionDialogEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<OptionDialogEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!option.empty() && ToString(EvaluateExpression(option, context)) != other->option) return false;
	return true;
}

bool OptionDialogEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "option") { receive(ValueType(option)); return true; }
	return false;
}

void OptionDialogEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& OptionDialogEvent::GetName() const {
	return name;
}

void OptionDialogEvent::SetOption(std::string option) {
	this->option = move(option);
}

const std::string& OptionDialogEvent::GetOption() const {
	return option;
}

SpeakingFinishEvent::SpeakingFinishEvent(std::string label) :
	Event(EventKind::SpeakingFinish),
	label(move(label)) {

}

SpeakingFinishEvent::~SpeakingFinishEvent() {

}

Event* SpeakingFinishEvent::ParseJson(const JsonValue& obj) {
	// label可以省略(留空=任何带label的台词播完都触发)，见SpeakingFinishEvent::Match。
	return new SpeakingFinishEvent(obj["label"].AsString());
}

bool SpeakingFinishEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<SpeakingFinishEvent*>(e);
	if (!label.empty() && ToString(EvaluateExpression(label, context)) != other->label) return false;
	return true;
}

bool SpeakingFinishEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "label") { receive(ValueType(label)); return true; }
	return false;
}

void SpeakingFinishEvent::SetLabel(std::string label) {
	this->label = move(label);
}

const std::string& SpeakingFinishEvent::GetLabel() const {
	return label;
}

EnterZoneEvent::EnterZoneEvent(std::string zone) :
	Event(EventKind::EnterZone),
	zone(move(zone)) {

}

EnterZoneEvent::~EnterZoneEvent() {

}

Event* EnterZoneEvent::ParseJson(const JsonValue& obj) {
	// 位置类事件的字段都可以省略(留空=不限)，见MatchLocationField。
	return new EnterZoneEvent(obj["zone"].AsString());
}

bool EnterZoneEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<EnterZoneEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	return true;
}

bool EnterZoneEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	return false;
}

void EnterZoneEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& EnterZoneEvent::GetZone() const {
	return zone;
}

LeaveZoneEvent::LeaveZoneEvent(std::string zone) :
	Event(EventKind::LeaveZone),
	zone(move(zone)) {

}

LeaveZoneEvent::~LeaveZoneEvent() {

}

Event* LeaveZoneEvent::ParseJson(const JsonValue& obj) {
	return new LeaveZoneEvent(obj["zone"].AsString());
}

bool LeaveZoneEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<LeaveZoneEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	return true;
}

bool LeaveZoneEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	return false;
}

void LeaveZoneEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& LeaveZoneEvent::GetZone() const {
	return zone;
}

EnterBuildingEvent::EnterBuildingEvent(std::string zone, std::string building) :
	Event(EventKind::EnterBuilding),
	zone(move(zone)), building(move(building)) {

}

EnterBuildingEvent::~EnterBuildingEvent() {

}

Event* EnterBuildingEvent::ParseJson(const JsonValue& obj) {
	return new EnterBuildingEvent(obj["zone"].AsString(), obj["building"].AsString());
}

bool EnterBuildingEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<EnterBuildingEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	if (!MatchLocationField(building, other->building, context)) return false;
	return true;
}

bool EnterBuildingEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	if (key == "building") { receive(ValueType(building)); return true; }
	return false;
}

void EnterBuildingEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& EnterBuildingEvent::GetZone() const {
	return zone;
}

void EnterBuildingEvent::SetBuilding(std::string building) {
	this->building = move(building);
}

const std::string& EnterBuildingEvent::GetBuilding() const {
	return building;
}

LeaveBuildingEvent::LeaveBuildingEvent(std::string zone, std::string building) :
	Event(EventKind::LeaveBuilding),
	zone(move(zone)), building(move(building)) {

}

LeaveBuildingEvent::~LeaveBuildingEvent() {

}

Event* LeaveBuildingEvent::ParseJson(const JsonValue& obj) {
	return new LeaveBuildingEvent(obj["zone"].AsString(), obj["building"].AsString());
}

bool LeaveBuildingEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<LeaveBuildingEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	if (!MatchLocationField(building, other->building, context)) return false;
	return true;
}

bool LeaveBuildingEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	if (key == "building") { receive(ValueType(building)); return true; }
	return false;
}

void LeaveBuildingEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& LeaveBuildingEvent::GetZone() const {
	return zone;
}

void LeaveBuildingEvent::SetBuilding(std::string building) {
	this->building = move(building);
}

const std::string& LeaveBuildingEvent::GetBuilding() const {
	return building;
}

EnterRoomEvent::EnterRoomEvent(std::string zone, std::string building, std::string room) :
	Event(EventKind::EnterRoom),
	zone(move(zone)), building(move(building)), room(move(room)) {

}

EnterRoomEvent::~EnterRoomEvent() {

}

Event* EnterRoomEvent::ParseJson(const JsonValue& obj) {
	return new EnterRoomEvent(obj["zone"].AsString(), obj["building"].AsString(), obj["room"].AsString());
}

bool EnterRoomEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<EnterRoomEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	if (!MatchLocationField(building, other->building, context)) return false;
	if (!MatchLocationField(room, other->room, context)) return false;
	return true;
}

bool EnterRoomEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	if (key == "building") { receive(ValueType(building)); return true; }
	if (key == "room") { receive(ValueType(room)); return true; }
	return false;
}

void EnterRoomEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& EnterRoomEvent::GetZone() const {
	return zone;
}

void EnterRoomEvent::SetBuilding(std::string building) {
	this->building = move(building);
}

const std::string& EnterRoomEvent::GetBuilding() const {
	return building;
}

void EnterRoomEvent::SetRoom(std::string room) {
	this->room = move(room);
}

const std::string& EnterRoomEvent::GetRoom() const {
	return room;
}

LeaveRoomEvent::LeaveRoomEvent(std::string zone, std::string building, std::string room) :
	Event(EventKind::LeaveRoom),
	zone(move(zone)), building(move(building)), room(move(room)) {

}

LeaveRoomEvent::~LeaveRoomEvent() {

}

Event* LeaveRoomEvent::ParseJson(const JsonValue& obj) {
	return new LeaveRoomEvent(obj["zone"].AsString(), obj["building"].AsString(), obj["room"].AsString());
}

bool LeaveRoomEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<LeaveRoomEvent*>(e);
	if (!MatchLocationField(zone, other->zone, context)) return false;
	if (!MatchLocationField(building, other->building, context)) return false;
	if (!MatchLocationField(room, other->room, context)) return false;
	return true;
}

bool LeaveRoomEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "zone") { receive(ValueType(zone)); return true; }
	if (key == "building") { receive(ValueType(building)); return true; }
	if (key == "room") { receive(ValueType(room)); return true; }
	return false;
}

void LeaveRoomEvent::SetZone(std::string zone) {
	this->zone = move(zone);
}

const std::string& LeaveRoomEvent::GetZone() const {
	return zone;
}

void LeaveRoomEvent::SetBuilding(std::string building) {
	this->building = move(building);
}

const std::string& LeaveRoomEvent::GetBuilding() const {
	return building;
}

void LeaveRoomEvent::SetRoom(std::string room) {
	this->room = move(room);
}

const std::string& LeaveRoomEvent::GetRoom() const {
	return room;
}

PuzzleResultEvent::PuzzleResultEvent() :
	Event(EventKind::PuzzleResult) {

}

PuzzleResultEvent::~PuzzleResultEvent() {

}

Event* PuzzleResultEvent::ParseJson(const JsonValue& obj) {
	// 没有任何过滤字段，小游戏的结果字段在脚本里用local.<展平名>读，见PuzzleResultEvent::SetFromJson。
	return new PuzzleResultEvent();
}

bool PuzzleResultEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	return true;
}

bool PuzzleResultEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	auto it = fields.find(key);
	if (it == fields.end()) return false;
	{ receive(it->second); return true; }
}

bool PuzzleResultEvent::SetFromJson(const JsonValue& root) {
	fields.clear();
	if (!root.IsObject()) return false;
	FlattenJson("", root, [this](const string& name, const ValueType& value) { fields[name] = value; });
	return true;
}

const std::map<std::string, ValueType>& PuzzleResultEvent::GetFields() const {
	return fields;
}

TimeUpEvent::TimeUpEvent(std::string name) :
	Event(EventKind::TimeUp),
	name(move(name)) {

}

TimeUpEvent::~TimeUpEvent() {

}

Event* TimeUpEvent::ParseJson(const JsonValue& obj) {
	// name可以省略(留空=这个脚本的任何计时器到时都触发)，见TimeUpEvent::Match。
	return new TimeUpEvent(obj["name"].AsString());
}

bool TimeUpEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<TimeUpEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	return true;
}

bool TimeUpEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	return false;
}

void TimeUpEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& TimeUpEvent::GetName() const {
	return name;
}

NpcArriveEvent::NpcArriveEvent(std::string name, std::string address) :
	Event(EventKind::NpcArrive),
	name(move(name)), address(move(address)) {

}

NpcArriveEvent::~NpcArriveEvent() {

}

Event* NpcArriveEvent::ParseJson(const JsonValue& obj) {
	// name/address都可以省略(留空=不限)，address是房间地址(Room::GetAddress())。
	return new NpcArriveEvent(obj["name"].AsString(), obj["address"].AsString());
}

bool NpcArriveEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<NpcArriveEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!address.empty() && ToString(EvaluateExpression(address, context)) != other->address) return false;
	return true;
}

bool NpcArriveEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "address") { receive(ValueType(address)); return true; }
	return false;
}

void NpcArriveEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& NpcArriveEvent::GetName() const {
	return name;
}

void NpcArriveEvent::SetAddress(std::string address) {
	this->address = move(address);
}

const std::string& NpcArriveEvent::GetAddress() const {
	return address;
}

ExecuteTaskEvent::ExecuteTaskEvent(std::string task, std::string destination) :
	Event(EventKind::ExecuteTask),
	task(move(task)), destination(move(destination)) {

}

ExecuteTaskEvent::~ExecuteTaskEvent() {

}

Event* ExecuteTaskEvent::ParseJson(const JsonValue& obj) {
	// task/destination都可以省略(留空=不限)；事件只发给被派任务的员工的Job脚本。
	return new ExecuteTaskEvent(obj["task"].AsString(), obj["destination"].AsString());
}

bool ExecuteTaskEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<ExecuteTaskEvent*>(e);
	if (!task.empty() && ToString(EvaluateExpression(task, context)) != other->task) return false;
	if (!destination.empty() && ToString(EvaluateExpression(destination, context)) != other->destination) return false;
	return true;
}

bool ExecuteTaskEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "task") { receive(ValueType(task)); return true; }
	if (key == "destination") { receive(ValueType(destination)); return true; }
	return false;
}

TaskCompleteEvent::TaskCompleteEvent(std::string task, std::string destination, std::string worker, std::string origin) :
	Event(EventKind::TaskComplete),
	task(move(task)), destination(move(destination)), worker(move(worker)), origin(move(origin)) {

}

TaskCompleteEvent::~TaskCompleteEvent() {

}

Event* TaskCompleteEvent::ParseJson(const JsonValue& obj) {
	// task/destination都可以省略(留空=不限)，见TaskCompleteEvent::Match；事件只发给派任务的组织的脚本。
	return new TaskCompleteEvent(obj["task"].AsString(), obj["destination"].AsString());
}

bool TaskCompleteEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<TaskCompleteEvent*>(e);
	if (!task.empty() && ToString(EvaluateExpression(task, context)) != other->task) return false;
	if (!destination.empty() && ToString(EvaluateExpression(destination, context)) != other->destination) return false;
	return true;
}

bool TaskCompleteEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "task") { receive(ValueType(task)); return true; }
	if (key == "destination") { receive(ValueType(destination)); return true; }
	if (key == "worker") { receive(ValueType(worker)); return true; }
	if (key == "origin") { receive(ValueType(origin)); return true; }
	return false;
}

TaskFailedEvent::TaskFailedEvent(std::string task, std::string destination, std::string worker, std::string origin, std::string reason) :
	Event(EventKind::TaskFailed),
	task(move(task)), destination(move(destination)), worker(move(worker)), origin(move(origin)), reason(move(reason)) {

}

TaskFailedEvent::~TaskFailedEvent() {

}

Event* TaskFailedEvent::ParseJson(const JsonValue& obj) {
	return new TaskFailedEvent(obj["task"].AsString(), obj["destination"].AsString());
}

bool TaskFailedEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<TaskFailedEvent*>(e);
	if (!task.empty() && ToString(EvaluateExpression(task, context)) != other->task) return false;
	if (!destination.empty() && ToString(EvaluateExpression(destination, context)) != other->destination) return false;
	return true;
}

bool TaskFailedEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "task") { receive(ValueType(task)); return true; }
	if (key == "destination") { receive(ValueType(destination)); return true; }
	if (key == "worker") { receive(ValueType(worker)); return true; }
	if (key == "origin") { receive(ValueType(origin)); return true; }
	if (key == "reason") { receive(ValueType(reason)); return true; }
	return false;
}

VehicleArriveEvent::VehicleArriveEvent(std::string vehicle, std::string address) :
	Event(EventKind::VehicleArrive),
	vehicle(move(vehicle)), address(move(address)) {

}

VehicleArriveEvent::~VehicleArriveEvent() {

}

Event* VehicleArriveEvent::ParseJson(const JsonValue& obj) {
	// vehicle/address都可以省略(留空=不限)，见VehicleArriveEvent::Match；事件只发给这辆车自己的script。
	return new VehicleArriveEvent(obj["vehicle"].AsString(), obj["address"].AsString());
}

bool VehicleArriveEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<VehicleArriveEvent*>(e);
	if (!vehicle.empty() && ToString(EvaluateExpression(vehicle, context)) != other->vehicle) return false;
	if (!address.empty() && ToString(EvaluateExpression(address, context)) != other->address) return false;
	return true;
}

bool VehicleArriveEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "vehicle") { receive(ValueType(vehicle)); return true; }
	if (key == "address") { receive(ValueType(address)); return true; }
	return false;
}

void VehicleArriveEvent::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& VehicleArriveEvent::GetVehicle() const {
	return vehicle;
}

void VehicleArriveEvent::SetAddress(std::string address) {
	this->address = move(address);
}

const std::string& VehicleArriveEvent::GetAddress() const {
	return address;
}

CitizenDeceaseEvent::CitizenDeceaseEvent(std::string name, std::string reason) :
	Event(EventKind::CitizenDecease),
	name(move(name)), reason(move(reason)) {

}

CitizenDeceaseEvent::CitizenDeceaseEvent(std::string name, std::string reason, std::string killer, std::string weapon,
	std::string part, double damage, bool visible, std::string location) :
	Event(EventKind::CitizenDecease),
	name(move(name)), reason(move(reason)), killer(move(killer)), weapon(move(weapon)), part(move(part)),
	damage(damage), visible(visible), location(move(location)) {

}

CitizenDeceaseEvent::~CitizenDeceaseEvent() {

}

Event* CitizenDeceaseEvent::ParseJson(const JsonValue& obj) {
	// name/reason都可以省略(留空=不限)，见CitizenDeceaseEvent::Match。
	// killer/weapon/part同样可省略(留空=不限)；damage/visible/location只在运行时事件里有，不能做过滤。
	return new CitizenDeceaseEvent(obj["name"].AsString(), obj["reason"].AsString(), obj["killer"].AsString(),
		obj["weapon"].AsString(), obj["part"].AsString(), 0.0, false, std::string());
}

bool CitizenDeceaseEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<CitizenDeceaseEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!reason.empty() && ToString(EvaluateExpression(reason, context)) != other->reason) return false;
	if (!killer.empty() && ToString(EvaluateExpression(killer, context)) != other->killer) return false;
	if (!weapon.empty() && ToString(EvaluateExpression(weapon, context)) != other->weapon) return false;
	if (!part.empty() && ToString(EvaluateExpression(part, context)) != other->part) return false;
	return true;
}

bool CitizenDeceaseEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "reason") { receive(ValueType(reason)); return true; }
	if (key == "killer") { receive(ValueType(killer)); return true; }
	if (key == "weapon") { receive(ValueType(weapon)); return true; }
	if (key == "part") { receive(ValueType(part)); return true; }
	if (key == "damage") { receive(ValueType(damage)); return true; }
	if (key == "visible") { receive(ValueType(visible)); return true; }
	if (key == "location") { receive(ValueType(location)); return true; }
	return false;
}

void CitizenDeceaseEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& CitizenDeceaseEvent::GetName() const {
	return name;
}

void CitizenDeceaseEvent::SetReason(std::string reason) {
	this->reason = move(reason);
}

const std::string& CitizenDeceaseEvent::GetReason() const {
	return reason;
}

void CitizenDeceaseEvent::SetKiller(std::string killer) {
	this->killer = move(killer);
}

const std::string& CitizenDeceaseEvent::GetKiller() const {
	return killer;
}

void CitizenDeceaseEvent::SetWeapon(std::string weapon) {
	this->weapon = move(weapon);
}

const std::string& CitizenDeceaseEvent::GetWeapon() const {
	return weapon;
}

void CitizenDeceaseEvent::SetPart(std::string part) {
	this->part = move(part);
}

const std::string& CitizenDeceaseEvent::GetPart() const {
	return part;
}

void CitizenDeceaseEvent::SetDamage(double damage) {
	this->damage = damage;
}

double CitizenDeceaseEvent::GetDamage() const {
	return damage;
}

void CitizenDeceaseEvent::SetVisible(bool visible) {
	this->visible = visible;
}

bool CitizenDeceaseEvent::GetVisible() const {
	return visible;
}

void CitizenDeceaseEvent::SetLocation(std::string location) {
	this->location = move(location);
}

const std::string& CitizenDeceaseEvent::GetLocation() const {
	return location;
}

PlayerSleepEvent::PlayerSleepEvent(std::string name) :
	Event(EventKind::PlayerSleep),
	name(move(name)) {

}

PlayerSleepEvent::PlayerSleepEvent(std::string name, double hour, std::string wake) :
	Event(EventKind::PlayerSleep),
	name(move(name)), hour(hour), wake(move(wake)) {

}

PlayerSleepEvent::~PlayerSleepEvent() {

}

Event* PlayerSleepEvent::ParseJson(const JsonValue& obj) {
	// name可省略(留空=不限)；hour/wake只在运行时事件里有。
	return new PlayerSleepEvent(obj["name"].AsString());
}

bool PlayerSleepEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<PlayerSleepEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	return true;
}

bool PlayerSleepEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "hour") { receive(ValueType(hour)); return true; }
	if (key == "wake") { receive(ValueType(wake)); return true; }
	return false;
}

const std::string& PlayerSleepEvent::GetName() const { return name; }
double PlayerSleepEvent::GetHour() const { return hour; }
const std::string& PlayerSleepEvent::GetWake() const { return wake; }

WeatherChangeEvent::WeatherChangeEvent(std::string weather) :
	Event(EventKind::WeatherChange),
	weather(move(weather)) {

}

WeatherChangeEvent::WeatherChangeEvent(std::string weather, double intensity) :
	Event(EventKind::WeatherChange),
	weather(move(weather)), intensity(intensity) {

}

WeatherChangeEvent::~WeatherChangeEvent() {

}

Event* WeatherChangeEvent::ParseJson(const JsonValue& obj) {
	// weather可以省略(留空=任何天气变化都触发)，见WeatherChangeEvent::Match。
	return new WeatherChangeEvent(obj["weather"].AsString());
}

bool WeatherChangeEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<WeatherChangeEvent*>(e);
	if (!weather.empty() && ToString(EvaluateExpression(weather, context)) != other->weather) return false;
	return true;
}

bool WeatherChangeEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "weather") { receive(ValueType(weather)); return true; }
	if (key == "intensity") { receive(ValueType(intensity)); return true; }
	return false;
}

double WeatherChangeEvent::GetIntensity() const {
	return intensity;
}

void WeatherChangeEvent::SetWeather(std::string weather) {
	this->weather = move(weather);
}

const std::string& WeatherChangeEvent::GetWeather() const {
	return weather;
}

UseAssetEvent::UseAssetEvent(std::string asset, std::string type, std::string user) :
	Event(EventKind::UseAsset),
	asset(move(asset)), type(move(type)), user(move(user)) {

}

UseAssetEvent::~UseAssetEvent() {

}

Event* UseAssetEvent::ParseJson(const JsonValue& obj) {
	// 没有过滤字段(只发给资产自己的脚本)，脚本里读$$local.asset/type/user。
	return new UseAssetEvent(std::string());
}

void UseAssetEvent::SetAsset(std::string asset) {
	this->asset = move(asset);
}

const std::string& UseAssetEvent::GetAsset() const {
	return asset;
}

bool UseAssetEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "asset") { receive(ValueType(asset)); return true; }
	if (key == "type") { receive(ValueType(type)); return true; }
	if (key == "user") { receive(ValueType(user)); return true; }
	return false;
}

void UseAssetEvent::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& UseAssetEvent::GetAssetType() const {
	return type;
}

void UseAssetEvent::SetUser(std::string user) {
	this->user = move(user);
}

const std::string& UseAssetEvent::GetUser() const {
	return user;
}

EnterStopEvent::EnterStopEvent(std::string stop) :
	Event(EventKind::EnterStop),
	stop(move(stop)) {

}

EnterStopEvent::~EnterStopEvent() {

}

Event* EnterStopEvent::ParseJson(const JsonValue& obj) {
	// stop可以省略(留空=不限站点)，见EnterStopEvent::Match。
	return new EnterStopEvent(obj["stop"].AsString());
}

bool EnterStopEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;
	return MatchLocationField(stop, static_cast<EnterStopEvent*>(e)->stop, context);
}

bool EnterStopEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "stop") { receive(ValueType(stop)); return true; }
	return false;
}

void EnterStopEvent::SetStop(std::string stop) {
	this->stop = move(stop);
}

const std::string& EnterStopEvent::GetStop() const {
	return stop;
}

LeaveStopEvent::LeaveStopEvent(std::string stop) :
	Event(EventKind::LeaveStop),
	stop(move(stop)) {

}

LeaveStopEvent::~LeaveStopEvent() {

}

Event* LeaveStopEvent::ParseJson(const JsonValue& obj) {
	return new LeaveStopEvent(obj["stop"].AsString());
}

bool LeaveStopEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;
	return MatchLocationField(stop, static_cast<LeaveStopEvent*>(e)->stop, context);
}

bool LeaveStopEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "stop") { receive(ValueType(stop)); return true; }
	return false;
}

void LeaveStopEvent::SetStop(std::string stop) {
	this->stop = move(stop);
}

const std::string& LeaveStopEvent::GetStop() const {
	return stop;
}

EnterVehicleEvent::EnterVehicleEvent(std::string vehicle, std::string mode) :
	Event(EventKind::EnterVehicle),
	vehicle(move(vehicle)), mode(move(mode)) {

}

EnterVehicleEvent::~EnterVehicleEvent() {

}

Event* EnterVehicleEvent::ParseJson(const JsonValue& obj) {
	// vehicle/mode都可以省略(留空=不限)，见EnterVehicleEvent::Match。mode是"drive"/"ride"。
	return new EnterVehicleEvent(obj["vehicle"].AsString(), obj["mode"].AsString());
}

bool EnterVehicleEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<EnterVehicleEvent*>(e);
	if (!MatchLocationField(vehicle, other->vehicle, context)) return false;
	if (!MatchLocationField(mode, other->mode, context)) return false;
	return true;
}

bool EnterVehicleEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "vehicle") { receive(ValueType(vehicle)); return true; }
	if (key == "mode") { receive(ValueType(mode)); return true; }
	return false;
}

void EnterVehicleEvent::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& EnterVehicleEvent::GetVehicle() const {
	return vehicle;
}

void EnterVehicleEvent::SetMode(std::string mode) {
	this->mode = move(mode);
}

const std::string& EnterVehicleEvent::GetMode() const {
	return mode;
}

LeaveVehicleEvent::LeaveVehicleEvent(std::string vehicle, std::string mode) :
	Event(EventKind::LeaveVehicle),
	vehicle(move(vehicle)), mode(move(mode)) {

}

LeaveVehicleEvent::~LeaveVehicleEvent() {

}

Event* LeaveVehicleEvent::ParseJson(const JsonValue& obj) {
	return new LeaveVehicleEvent(obj["vehicle"].AsString(), obj["mode"].AsString());
}

bool LeaveVehicleEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<LeaveVehicleEvent*>(e);
	if (!MatchLocationField(vehicle, other->vehicle, context)) return false;
	if (!MatchLocationField(mode, other->mode, context)) return false;
	return true;
}

bool LeaveVehicleEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "vehicle") { receive(ValueType(vehicle)); return true; }
	if (key == "mode") { receive(ValueType(mode)); return true; }
	return false;
}

void LeaveVehicleEvent::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& LeaveVehicleEvent::GetVehicle() const {
	return vehicle;
}

void LeaveVehicleEvent::SetMode(std::string mode) {
	this->mode = move(mode);
}

const std::string& LeaveVehicleEvent::GetMode() const {
	return mode;
}

GetAssetEvent::GetAssetEvent(std::string type, std::string result) :
	Event(EventKind::GetAsset),
	type(move(type)), result(move(result)) {

}

GetAssetEvent::~GetAssetEvent() {

}

Event* GetAssetEvent::ParseJson(const JsonValue& obj) {
	// JSON里的"type"已经是事件类型本身，资产类型的过滤字段叫asset_type；asset_type/result都可以省略
	// (留空=不限)，见GetAssetEvent::Match。脚本里读事件字段仍然是$$local.type/$$local.result。
	return new GetAssetEvent(obj["asset_type"].AsString(), obj["result"].AsString());
}

bool GetAssetEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<GetAssetEvent*>(e);
	if (!MatchLocationField(type, other->type, context)) return false;
	if (!MatchLocationField(result, other->result, context)) return false;
	return true;
}

bool GetAssetEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "type") { receive(ValueType(type)); return true; }
	if (key == "result") { receive(ValueType(result)); return true; }
	return false;
}

void GetAssetEvent::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& GetAssetEvent::GetAssetType() const {
	return type;
}

void GetAssetEvent::SetResult(std::string result) {
	this->result = move(result);
}

const std::string& GetAssetEvent::GetResult() const {
	return result;
}

LoseAssetEvent::LoseAssetEvent(std::string type, std::string result) :
	Event(EventKind::LoseAsset),
	type(move(type)), result(move(result)) {

}

LoseAssetEvent::~LoseAssetEvent() {

}

Event* LoseAssetEvent::ParseJson(const JsonValue& obj) {
	return new LoseAssetEvent(obj["asset_type"].AsString(), obj["result"].AsString());
}

bool LoseAssetEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<LoseAssetEvent*>(e);
	if (!MatchLocationField(type, other->type, context)) return false;
	if (!MatchLocationField(result, other->result, context)) return false;
	return true;
}

bool LoseAssetEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "type") { receive(ValueType(type)); return true; }
	if (key == "result") { receive(ValueType(result)); return true; }
	return false;
}

void LoseAssetEvent::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& LoseAssetEvent::GetAssetType() const {
	return type;
}

void LoseAssetEvent::SetResult(std::string result) {
	this->result = move(result);
}

const std::string& LoseAssetEvent::GetResult() const {
	return result;
}

ThrowAssetEvent::ThrowAssetEvent(std::string type, std::string thrower) :
	Event(EventKind::ThrowAsset),
	type(move(type)), thrower(move(thrower)) {

}

ThrowAssetEvent::~ThrowAssetEvent() {

}

Event* ThrowAssetEvent::ParseJson(const JsonValue& obj) {
	// asset_type可以省略(留空=不限)，见ThrowAssetEvent::Match。脚本里读$$local.type。
	return new ThrowAssetEvent(obj["asset_type"].AsString());
}

bool ThrowAssetEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<ThrowAssetEvent*>(e);
	return MatchLocationField(type, other->type, context);
}

bool ThrowAssetEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "type") { receive(ValueType(type)); return true; }
	if (key == "thrower") { receive(ValueType(thrower)); return true; }
	return false;
}

void ThrowAssetEvent::SetThrower(std::string thrower) {
	this->thrower = move(thrower);
}

const std::string& ThrowAssetEvent::GetThrower() const {
	return thrower;
}

void ThrowAssetEvent::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& ThrowAssetEvent::GetAssetType() const {
	return type;
}

WeaponFireEvent::WeaponFireEvent(std::string weapon) :
	Event(EventKind::WeaponFire),
	weapon(move(weapon)) {

}

WeaponFireEvent::~WeaponFireEvent() {

}

Event* WeaponFireEvent::ParseJson(const JsonValue& obj) {
	// weapon_type可以省略(留空=不限)，见WeaponFireEvent::Match。脚本里读$$local.hit等，字段见event.h。
	return new WeaponFireEvent(obj["weapon_type"].AsString());
}

bool WeaponFireEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<WeaponFireEvent*>(e);
	return MatchLocationField(weapon, other->weapon, context);
}

bool WeaponFireEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "weapon") { receive(ValueType(weapon)); return true; }
	auto it = fields.find(key);
	if (it == fields.end()) return false;
	{ receive(it->second); return true; }
}

void WeaponFireEvent::SetWeapon(std::string weapon) {
	this->weapon = move(weapon);
}

const std::string& WeaponFireEvent::GetWeapon() const {
	return weapon;
}

void WeaponFireEvent::SetField(const std::string& name, ValueType value) {
	fields[name] = move(value);
}

void WeaponFireEvent::SetVec3(const std::string& name, double x, double y, double z) {
	StoreVec3(fields, name, x, y, z);
}

ActorEvent::ActorEvent(std::string name) :
	Event(EventKind::Actor),
	name(move(name)) {

}

ActorEvent::~ActorEvent() {

}

Event* ActorEvent::ParseJson(const JsonValue& obj) {
	// name可以省略(留空=不限)，见ActorEvent::Match。脚本里读$$local.name和发出方给的字段，见event.h。
	return new ActorEvent(obj["name"].AsString());
}

bool ActorEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<ActorEvent*>(e);
	return MatchLocationField(name, other->name, context);
}

bool ActorEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	auto it = fields.find(key);
	if (it == fields.end()) return false;
	{ receive(it->second); return true; }
}

void ActorEvent::SetField(const std::string& name, ValueType value) {
	fields[name] = move(value);
}

void ActorEvent::SetVec3(const std::string& name, double x, double y, double z) {
	StoreVec3(fields, name, x, y, z);
}

CitizenInjuredEvent::CitizenInjuredEvent(std::string name, std::string attacker, std::string weapon, std::string part,
	double damage, double health) :
	Event(EventKind::CitizenInjured),
	name(move(name)), attacker(move(attacker)), weapon(move(weapon)), part(move(part)),
	damage(damage), health(health) {

}

CitizenInjuredEvent::~CitizenInjuredEvent() {

}

Event* CitizenInjuredEvent::ParseJson(const JsonValue& obj) {
	// name/attacker/weapon/part都可以省略(留空=不限)；damage/health/destination只在运行时事件里有，不能做过滤。
	return new CitizenInjuredEvent(obj["name"].AsString(), obj["attacker"].AsString(), obj["weapon"].AsString(),
		obj["part"].AsString());
}

bool CitizenInjuredEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<CitizenInjuredEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!attacker.empty() && ToString(EvaluateExpression(attacker, context)) != other->attacker) return false;
	if (!weapon.empty() && ToString(EvaluateExpression(weapon, context)) != other->weapon) return false;
	if (!part.empty() && ToString(EvaluateExpression(part, context)) != other->part) return false;
	return true;
}

bool CitizenInjuredEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "attacker") { receive(ValueType(attacker)); return true; }
	if (key == "weapon") { receive(ValueType(weapon)); return true; }
	if (key == "part") { receive(ValueType(part)); return true; }
	if (key == "damage") { receive(ValueType(damage)); return true; }
	if (key == "health") { receive(ValueType(health)); return true; }
	return false;
}

const std::string& CitizenInjuredEvent::GetName() const { return name; }
const std::string& CitizenInjuredEvent::GetAttacker() const { return attacker; }
const std::string& CitizenInjuredEvent::GetWeapon() const { return weapon; }
const std::string& CitizenInjuredEvent::GetPart() const { return part; }
double CitizenInjuredEvent::GetDamage() const { return damage; }
double CitizenInjuredEvent::GetHealth() const { return health; }

FleeStartEvent::FleeStartEvent(std::string name, std::string from, std::string destination) :
	Event(EventKind::FleeStart),
	name(move(name)), from(move(from)), destination(move(destination)) {

}

FleeStartEvent::~FleeStartEvent() {

}

Event* FleeStartEvent::ParseJson(const JsonValue& obj) {
	return new FleeStartEvent(obj["name"].AsString(), obj["from"].AsString());
}

bool FleeStartEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<FleeStartEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!from.empty() && ToString(EvaluateExpression(from, context)) != other->from) return false;
	return true;
}

bool FleeStartEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "from") { receive(ValueType(from)); return true; }
	if (key == "destination") { receive(ValueType(destination)); return true; }
	return false;
}

const std::string& FleeStartEvent::GetName() const { return name; }
const std::string& FleeStartEvent::GetFrom() const { return from; }
const std::string& FleeStartEvent::GetDestination() const { return destination; }

FleeEndEvent::FleeEndEvent(std::string name, std::string from, std::string reason) :
	Event(EventKind::FleeEnd),
	name(move(name)), from(move(from)), reason(move(reason)) {

}

FleeEndEvent::~FleeEndEvent() {

}

Event* FleeEndEvent::ParseJson(const JsonValue& obj) {
	return new FleeEndEvent(obj["name"].AsString(), obj["from"].AsString(), obj["reason"].AsString());
}

bool FleeEndEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<FleeEndEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	if (!from.empty() && ToString(EvaluateExpression(from, context)) != other->from) return false;
	if (!reason.empty() && ToString(EvaluateExpression(reason, context)) != other->reason) return false;
	return true;
}

bool FleeEndEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "from") { receive(ValueType(from)); return true; }
	if (key == "reason") { receive(ValueType(reason)); return true; }
	return false;
}

const std::string& FleeEndEvent::GetName() const { return name; }
const std::string& FleeEndEvent::GetFrom() const { return from; }
const std::string& FleeEndEvent::GetReason() const { return reason; }

MeetingStartEvent::MeetingStartEvent(std::string party, std::string address, std::string home) :
	Event(EventKind::MeetingStart),
	party(move(party)), address(move(address)), home(move(home)) {

}

MeetingStartEvent::~MeetingStartEvent() {

}

Event* MeetingStartEvent::ParseJson(const JsonValue& obj) {
	// party/address都可以省略(留空=不限)，见MeetingStartEvent::Match；事件只发给该党党员自己的Scheduler脚本。
	return new MeetingStartEvent(obj["party"].AsString(), obj["address"].AsString());
}

bool MeetingStartEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<MeetingStartEvent*>(e);
	if (!party.empty() && ToString(EvaluateExpression(party, context)) != other->party) return false;
	if (!address.empty() && ToString(EvaluateExpression(address, context)) != other->address) return false;
	return true;
}

bool MeetingStartEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "party") { receive(ValueType(party)); return true; }
	if (key == "address") { receive(ValueType(address)); return true; }
	if (key == "home") { receive(ValueType(home)); return true; }
	return false;
}

const std::string& MeetingStartEvent::GetParty() const { return party; }
const std::string& MeetingStartEvent::GetAddress() const { return address; }
const std::string& MeetingStartEvent::GetHome() const { return home; }

MeetingEndEvent::MeetingEndEvent(std::string party, std::string address, std::string home) :
	Event(EventKind::MeetingEnd),
	party(move(party)), address(move(address)), home(move(home)) {

}

MeetingEndEvent::~MeetingEndEvent() {

}

Event* MeetingEndEvent::ParseJson(const JsonValue& obj) {
	return new MeetingEndEvent(obj["party"].AsString(), obj["address"].AsString());
}

bool MeetingEndEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<MeetingEndEvent*>(e);
	if (!party.empty() && ToString(EvaluateExpression(party, context)) != other->party) return false;
	if (!address.empty() && ToString(EvaluateExpression(address, context)) != other->address) return false;
	return true;
}

bool MeetingEndEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "party") { receive(ValueType(party)); return true; }
	if (key == "address") { receive(ValueType(address)); return true; }
	if (key == "home") { receive(ValueType(home)); return true; }
	return false;
}

const std::string& MeetingEndEvent::GetParty() const { return party; }
const std::string& MeetingEndEvent::GetAddress() const { return address; }
const std::string& MeetingEndEvent::GetHome() const { return home; }

PlayerDeceaseEvent::PlayerDeceaseEvent(std::string name, std::string killer, std::string weapon, std::string part, std::string location) :
	Event(EventKind::PlayerDecease),
	name(move(name)), killer(move(killer)), weapon(move(weapon)), part(move(part)), location(move(location)) {

}

PlayerDeceaseEvent::~PlayerDeceaseEvent() {

}

Event* PlayerDeceaseEvent::ParseJson(const JsonValue& obj) {
	// name可以省略(留空=不限)；killer/weapon/part/location只在运行时事件里有，不能做过滤。
	return new PlayerDeceaseEvent(obj["name"].AsString());
}

bool PlayerDeceaseEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<PlayerDeceaseEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	return true;
}

bool PlayerDeceaseEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "killer") { receive(ValueType(killer)); return true; }
	if (key == "weapon") { receive(ValueType(weapon)); return true; }
	if (key == "part") { receive(ValueType(part)); return true; }
	if (key == "location") { receive(ValueType(location)); return true; }
	return false;
}

const std::string& PlayerDeceaseEvent::GetName() const { return name; }
const std::string& PlayerDeceaseEvent::GetKiller() const { return killer; }
const std::string& PlayerDeceaseEvent::GetWeapon() const { return weapon; }
const std::string& PlayerDeceaseEvent::GetPart() const { return part; }
const std::string& PlayerDeceaseEvent::GetLocation() const { return location; }

PlayerReviveEvent::PlayerReviveEvent(std::string name, std::string location) :
	Event(EventKind::PlayerRevive),
	name(move(name)), location(move(location)) {

}

PlayerReviveEvent::~PlayerReviveEvent() {

}

Event* PlayerReviveEvent::ParseJson(const JsonValue& obj) {
	return new PlayerReviveEvent(obj["name"].AsString());
}

bool PlayerReviveEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<PlayerReviveEvent*>(e);
	if (!name.empty() && ToString(EvaluateExpression(name, context)) != other->name) return false;
	return true;
}

bool PlayerReviveEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "location") { receive(ValueType(location)); return true; }
	return false;
}

const std::string& PlayerReviveEvent::GetName() const { return name; }
const std::string& PlayerReviveEvent::GetLocation() const { return location; }

ReceiveSmsEvent::ReceiveSmsEvent(string from, string to, string label) :
	Event(EventKind::ReceiveSms),
	from(move(from)), to(move(to)), label(move(label)) {

}

ReceiveSmsEvent::ReceiveSmsEvent(string from, string to, string label, string content, int id, int option, int replyTo, string original) :
	Event(EventKind::ReceiveSms),
	from(move(from)), to(move(to)), label(move(label)), content(move(content)), id(id), option(option), replyTo(replyTo), original(move(original)) {

}

ReceiveSmsEvent::~ReceiveSmsEvent() {

}

Event* ReceiveSmsEvent::ParseJson(const JsonValue& obj) {
	// from/to/label都可省略(留空=不限)；content/id/option/reply_to/original只在运行时事件里有。
	return new ReceiveSmsEvent(obj["from"].AsString(), obj["to"].AsString(), obj["label"].AsString());
}

bool ReceiveSmsEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<ReceiveSmsEvent*>(e);
	return MatchLocationField(from, other->from, context) &&
		MatchLocationField(to, other->to, context) &&
		MatchLocationField(label, other->label, context);
}

bool ReceiveSmsEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "from") { receive(ValueType(from)); return true; }
	if (key == "to") { receive(ValueType(to)); return true; }
	if (key == "label") { receive(ValueType(label)); return true; }
	if (key == "content") { receive(ValueType(content)); return true; }
	if (key == "id") { receive(ValueType(id)); return true; }
	if (key == "option") { receive(ValueType(option)); return true; }
	if (key == "reply_to") { receive(ValueType(replyTo)); return true; }
	if (key == "original") { receive(ValueType(original)); return true; }
	return false;
}

const std::string& ReceiveSmsEvent::GetFrom() const { return from; }
const std::string& ReceiveSmsEvent::GetTo() const { return to; }
const std::string& ReceiveSmsEvent::GetLabel() const { return label; }
const std::string& ReceiveSmsEvent::GetContent() const { return content; }
int ReceiveSmsEvent::GetId() const { return id; }
int ReceiveSmsEvent::GetOption() const { return option; }
int ReceiveSmsEvent::GetReplyTo() const { return replyTo; }
const std::string& ReceiveSmsEvent::GetOriginal() const { return original; }

PartyLeaderEvent::PartyLeaderEvent(bool elected, string party, string name, string partyName, string reason, string other) :
	Event(EventKind::PartyLeader),
	elected(elected), party(move(party)), name(move(name)), partyName(move(partyName)), reason(move(reason)), other(move(other)) {

}

PartyLeaderEvent::~PartyLeaderEvent() {

}

Event* PartyLeaderEvent::ParseJson(const JsonValue& obj) {
	const string action = obj["action"].AsString();
	if (!action.empty() && action != "elected" && action != "ended") {
		THROW_EXCEPTION(DataException, "Unknown action for party_leader event (elected/ended).\n");
	}
	// party/name可省略(留空=不限)；action为空=当选和卸任都匹配，否则只匹配对应的一种。
	auto* event = new PartyLeaderEvent(action == "elected", obj["party"].AsString(), obj["name"].AsString());
	event->actionFilter = action;
	return event;
}

bool PartyLeaderEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<PartyLeaderEvent*>(e);
	if (!actionFilter.empty() && actionFilter != (other->elected ? "elected" : "ended")) return false;
	return MatchLocationField(party, other->party, context) && MatchLocationField(name, other->name, context);
}

bool PartyLeaderEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "action") { receive(ValueType(elected ? string("elected") : string("ended"))); return true; }
	if (key == "party") { receive(ValueType(party)); return true; }
	if (key == "party_name") { receive(ValueType(partyName)); return true; }
	if (key == "name") { receive(ValueType(name)); return true; }
	if (key == "reason") { receive(ValueType(reason)); return true; }
	if (key == "other") { receive(ValueType(other)); return true; }
	return false;
}

bool PartyLeaderEvent::IsElected() const { return elected; }
const std::string& PartyLeaderEvent::GetParty() const { return party; }
const std::string& PartyLeaderEvent::GetName() const { return name; }
const std::string& PartyLeaderEvent::GetPartyName() const { return partyName; }
const std::string& PartyLeaderEvent::GetReason() const { return reason; }
const std::string& PartyLeaderEvent::GetOther() const { return other; }
