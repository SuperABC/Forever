#include "event.h"

#include <cstdio>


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
}

Event::Event() :
	condition() {

}

Event::~Event() {

}

bool Event::Match(Event* e, const ScriptContext& context) {
	if (!e) return false;
	return GetType() == e->GetType();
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

GameStartEvent::GameStartEvent() {

}

GameStartEvent::~GameStartEvent() {

}

const string& GameStartEvent::GetType() const {
	static const string type = "game_start";
	return type;
}

GlobalMessageEvent::GlobalMessageEvent(std::string message) :
	message(move(message)) {

}

GlobalMessageEvent::~GlobalMessageEvent() {

}

const string& GlobalMessageEvent::GetType() const {
	static const string type = "global_message";
	return type;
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
	name(move(name)), option(move(option)) {

}

OptionDialogEvent::~OptionDialogEvent() {

}

const string& OptionDialogEvent::GetType() const {
	static const string type = "option_dialog";
	return type;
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
	label(move(label)) {

}

SpeakingFinishEvent::~SpeakingFinishEvent() {

}

const string& SpeakingFinishEvent::GetType() const {
	static const string type = "speaking_finish";
	return type;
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
	zone(move(zone)) {

}

EnterZoneEvent::~EnterZoneEvent() {

}

const string& EnterZoneEvent::GetType() const {
	static const string type = "enter_zone";
	return type;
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
	zone(move(zone)) {

}

LeaveZoneEvent::~LeaveZoneEvent() {

}

const string& LeaveZoneEvent::GetType() const {
	static const string type = "leave_zone";
	return type;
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
	zone(move(zone)), building(move(building)) {

}

EnterBuildingEvent::~EnterBuildingEvent() {

}

const string& EnterBuildingEvent::GetType() const {
	static const string type = "enter_building";
	return type;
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
	zone(move(zone)), building(move(building)) {

}

LeaveBuildingEvent::~LeaveBuildingEvent() {

}

const string& LeaveBuildingEvent::GetType() const {
	static const string type = "leave_building";
	return type;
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
	zone(move(zone)), building(move(building)), room(move(room)) {

}

EnterRoomEvent::~EnterRoomEvent() {

}

const string& EnterRoomEvent::GetType() const {
	static const string type = "enter_room";
	return type;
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
	zone(move(zone)), building(move(building)), room(move(room)) {

}

LeaveRoomEvent::~LeaveRoomEvent() {

}

const string& LeaveRoomEvent::GetType() const {
	static const string type = "leave_room";
	return type;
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

PuzzleResultEvent::PuzzleResultEvent() {

}

PuzzleResultEvent::~PuzzleResultEvent() {

}

const string& PuzzleResultEvent::GetType() const {
	static const string type = "puzzle_result";
	return type;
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
	Flatten("", root);
	return true;
}

const std::map<std::string, ValueType>& PuzzleResultEvent::GetFields() const {
	return fields;
}

void PuzzleResultEvent::Flatten(const string& name, const JsonValue& value) {
	if (value.IsObject()) {
		for (const string& member : value.GetMembers()) {
			Flatten(name.empty() ? member : name + "." + member, value[member]);
		}
	}
	else if (value.IsArray()) {
		for (unsigned int i = 0; i < value.size(); i++) {
			Flatten(name + "[" + to_string(i) + "]", value[i]);
		}
	}
	else if (name.empty()) {
		return;
	}
	else if (value.IsBool()) {
		fields[name] = ValueType(value.AsBool());
	}
	else if (value.IsIntegral()) {
		fields[name] = ValueType(value.AsInt());
	}
	else if (value.IsDouble()) {
		fields[name] = ValueType(value.AsDouble());
	}
	else if (value.IsString()) {
		fields[name] = ValueType(value.AsString());
	}
}

TransactionResultEvent::TransactionResultEvent(std::string result, std::string name) :
	result(move(result)), name(move(name)) {

}

TransactionResultEvent::~TransactionResultEvent() {

}

const string& TransactionResultEvent::GetType() const {
	static const string type = "transaction_result";
	return type;
}

void TransactionResultEvent::SetResult(std::string result) {
	this->result = move(result);
}

const std::string& TransactionResultEvent::GetResult() const {
	return result;
}

void TransactionResultEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& TransactionResultEvent::GetName() const {
	return name;
}

TimeUpEvent::TimeUpEvent(std::string name) :
	name(move(name)) {

}

TimeUpEvent::~TimeUpEvent() {

}

const string& TimeUpEvent::GetType() const {
	static const string type = "time_up";
	return type;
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
	name(move(name)), address(move(address)) {

}

NpcArriveEvent::~NpcArriveEvent() {

}

const string& NpcArriveEvent::GetType() const {
	static const string type = "npc_arrive";
	return type;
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
	task(move(task)), destination(move(destination)) {

}

ExecuteTaskEvent::~ExecuteTaskEvent() {

}

const string& ExecuteTaskEvent::GetType() const {
	static const string type = "execute_task";
	return type;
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
	task(move(task)), destination(move(destination)), worker(move(worker)), origin(move(origin)) {

}

TaskCompleteEvent::~TaskCompleteEvent() {

}

const string& TaskCompleteEvent::GetType() const {
	static const string type = "task_complete";
	return type;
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
	task(move(task)), destination(move(destination)), worker(move(worker)), origin(move(origin)), reason(move(reason)) {

}

TaskFailedEvent::~TaskFailedEvent() {

}

const string& TaskFailedEvent::GetType() const {
	static const string type = "task_failed";
	return type;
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
	vehicle(move(vehicle)), address(move(address)) {

}

VehicleArriveEvent::~VehicleArriveEvent() {

}

const string& VehicleArriveEvent::GetType() const {
	static const string type = "vehicle_arrive";
	return type;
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

NPCMeetEvent::NPCMeetEvent(std::string npc) :
	npc(move(npc)) {

}

NPCMeetEvent::~NPCMeetEvent() {

}

const string& NPCMeetEvent::GetType() const {
	static const string type = "npc_meet";
	return type;
}

void NPCMeetEvent::SetNPC(std::string npc) {
	this->npc = move(npc);
}

const std::string& NPCMeetEvent::GetNPC() const {
	return npc;
}

CitizenBornEvent::CitizenBornEvent(std::string name) :
	name(move(name)) {

}

CitizenBornEvent::~CitizenBornEvent() {

}

const string& CitizenBornEvent::GetType() const {
	static const string type = "citizen_born";
	return type;
}

void CitizenBornEvent::SetName(std::string name) {
	this->name = move(name);
}

const std::string& CitizenBornEvent::GetName() const {
	return name;
}

CitizenDeceaseEvent::CitizenDeceaseEvent(std::string name, std::string reason) :
	name(move(name)), reason(move(reason)) {

}

CitizenDeceaseEvent::CitizenDeceaseEvent(std::string name, std::string reason, std::string killer, std::string weapon,
	std::string part, double damage, bool visible, std::string location) :
	name(move(name)), reason(move(reason)), killer(move(killer)), weapon(move(weapon)), part(move(part)),
	damage(damage), visible(visible), location(move(location)) {

}

CitizenDeceaseEvent::~CitizenDeceaseEvent() {

}

const string& CitizenDeceaseEvent::GetType() const {
	static const string type = "citizen_decease";
	return type;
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

PlayerInjuredEvent::PlayerInjuredEvent(std::string wound) :
	wound(move(wound)) {

}

PlayerInjuredEvent::~PlayerInjuredEvent() {

}

const string& PlayerInjuredEvent::GetType() const {
	static const string type = "player_injured";
	return type;
}

void PlayerInjuredEvent::SetWound(std::string wound) {
	this->wound = move(wound);
}

const std::string& PlayerInjuredEvent::GetWound() const {
	return wound;
}

PlayerCuredEvent::PlayerCuredEvent(std::string wound) :
	wound(move(wound)) {

}

PlayerCuredEvent::~PlayerCuredEvent() {

}

const string& PlayerCuredEvent::GetType() const {
	static const string type = "player_cured";
	return type;
}

void PlayerCuredEvent::SetWound(std::string wound) {
	this->wound = move(wound);
}

const std::string& PlayerCuredEvent::GetWound() const {
	return wound;
}

PlayerIllEvent::PlayerIllEvent(std::string illness) :
	illness(move(illness)) {

}

PlayerIllEvent::~PlayerIllEvent() {

}

const string& PlayerIllEvent::GetType() const {
	static const string type = "player_ill";
	return type;
}

void PlayerIllEvent::SetIllness(std::string illness) {
	this->illness = move(illness);
}

const std::string& PlayerIllEvent::GetIllness() const {
	return illness;
}

PlayerRecoverEvent::PlayerRecoverEvent(std::string illness) :
	illness(move(illness)) {

}

PlayerRecoverEvent::~PlayerRecoverEvent() {

}

const string& PlayerRecoverEvent::GetType() const {
	static const string type = "player_recover";
	return type;
}

void PlayerRecoverEvent::SetIllness(std::string illness) {
	this->illness = move(illness);
}

const std::string& PlayerRecoverEvent::GetIllness() const {
	return illness;
}

PlayerRestEvent::PlayerRestEvent(std::string minute) :
	minute(move(minute)) {

}

PlayerRestEvent::~PlayerRestEvent() {

}

const string& PlayerRestEvent::GetType() const {
	static const string type = "player_rest";
	return type;
}

void PlayerRestEvent::SetMinute(std::string minute) {
	this->minute = move(minute);
}

const std::string& PlayerRestEvent::GetMinute() const {
	return minute;
}

PlayerSleepEvent::PlayerSleepEvent(std::string hour) :
	hour(move(hour)) {

}

PlayerSleepEvent::~PlayerSleepEvent() {

}

const string& PlayerSleepEvent::GetType() const {
	static const string type = "player_sleep";
	return type;
}

void PlayerSleepEvent::SetHour(std::string hour) {
	this->hour = move(hour);
}

const std::string& PlayerSleepEvent::GetHour() const {
	return hour;
}

WantedChangeEvent::WantedChangeEvent(std::string reason, std::string level) :
	reason(move(reason)), level(move(level)) {

}

WantedChangeEvent::~WantedChangeEvent() {

}

const string& WantedChangeEvent::GetType() const {
	static const string type = "wanted_change";
	return type;
}

void WantedChangeEvent::SetReason(std::string reason) {
	this->reason = move(reason);
}

const std::string& WantedChangeEvent::GetReason() const {
	return reason;
}

void WantedChangeEvent::SetLevel(std::string level) {
	this->level = move(level);
}

const std::string& WantedChangeEvent::GetLevel() const {
	return level;
}

PlayerArrestedEvent::PlayerArrestedEvent(std::string reason) :
	reason(move(reason)) {

}

PlayerArrestedEvent::~PlayerArrestedEvent() {

}

const string& PlayerArrestedEvent::GetType() const {
	static const string type = "player_arrested";
	return type;
}

void PlayerArrestedEvent::SetReason(std::string reason) {
	this->reason = move(reason);
}

const std::string& PlayerArrestedEvent::GetReason() const {
	return reason;
}

PlayerReleasedEvent::PlayerReleasedEvent(std::string reason) :
	reason(move(reason)) {

}

PlayerReleasedEvent::~PlayerReleasedEvent() {

}

const string& PlayerReleasedEvent::GetType() const {
	static const string type = "player_released";
	return type;
}

void PlayerReleasedEvent::SetReason(std::string reason) {
	this->reason = move(reason);
}

const std::string& PlayerReleasedEvent::GetReason() const {
	return reason;
}

WeatherChangeEvent::WeatherChangeEvent(std::string weather) :
	weather(move(weather)) {

}

WeatherChangeEvent::~WeatherChangeEvent() {

}

const string& WeatherChangeEvent::GetType() const {
	static const string type = "weather_change";
	return type;
}

bool WeatherChangeEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false;

	auto* other = static_cast<WeatherChangeEvent*>(e);
	if (!weather.empty() && ToString(EvaluateExpression(weather, context)) != other->weather) return false;
	return true;
}

bool WeatherChangeEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	if (key == "weather") { receive(ValueType(weather)); return true; }
	return false;
}

void WeatherChangeEvent::SetWeather(std::string weather) {
	this->weather = move(weather);
}

const std::string& WeatherChangeEvent::GetWeather() const {
	return weather;
}

UseAssetEvent::UseAssetEvent(std::string asset, std::string type, std::string user) :
	asset(move(asset)), type(move(type)), user(move(user)) {

}

UseAssetEvent::~UseAssetEvent() {

}

const string& UseAssetEvent::GetType() const {
	static const string type = "use_asset";
	return type;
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
	stop(move(stop)) {

}

EnterStopEvent::~EnterStopEvent() {

}

const string& EnterStopEvent::GetType() const {
	static const string type = "enter_stop";
	return type;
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
	stop(move(stop)) {

}

LeaveStopEvent::~LeaveStopEvent() {

}

const string& LeaveStopEvent::GetType() const {
	static const string type = "leave_stop";
	return type;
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
	vehicle(move(vehicle)), mode(move(mode)) {

}

EnterVehicleEvent::~EnterVehicleEvent() {

}

const string& EnterVehicleEvent::GetType() const {
	static const string type = "enter_vehicle";
	return type;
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
	vehicle(move(vehicle)), mode(move(mode)) {

}

LeaveVehicleEvent::~LeaveVehicleEvent() {

}

const string& LeaveVehicleEvent::GetType() const {
	static const string type = "leave_vehicle";
	return type;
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
	type(move(type)), result(move(result)) {

}

GetAssetEvent::~GetAssetEvent() {

}

const string& GetAssetEvent::GetType() const {
	static const string type = "get_asset";
	return type;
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
	type(move(type)), result(move(result)) {

}

LoseAssetEvent::~LoseAssetEvent() {

}

const string& LoseAssetEvent::GetType() const {
	static const string type = "lose_asset";
	return type;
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
	type(move(type)), thrower(move(thrower)) {

}

ThrowAssetEvent::~ThrowAssetEvent() {

}

const string& ThrowAssetEvent::GetType() const {
	static const string type = "throw_asset";
	return type;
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
	weapon(move(weapon)) {

}

WeaponFireEvent::~WeaponFireEvent() {

}

const string& WeaponFireEvent::GetType() const {
	static const string type = "weapon_fire";
	return type;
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

ProjectileHitEvent::ProjectileHitEvent() {

}

ProjectileHitEvent::~ProjectileHitEvent() {

}

const string& ProjectileHitEvent::GetType() const {
	static const string type = "projectile_hit";
	return type;
}

bool ProjectileHitEvent::Match(Event* e, const ScriptContext& context) {
	return Event::Match(e, context);
}

bool ProjectileHitEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
	auto it = fields.find(key);
	if (it == fields.end()) return false;
	{ receive(it->second); return true; }
}

void ProjectileHitEvent::SetField(const std::string& name, ValueType value) {
	fields[name] = move(value);
}

void ProjectileHitEvent::SetVec3(const std::string& name, double x, double y, double z) {
	StoreVec3(fields, name, x, y, z);
}

CitizenInjuredEvent::CitizenInjuredEvent(std::string name, std::string attacker, std::string weapon, std::string part,
	double damage, double health) :
	name(move(name)), attacker(move(attacker)), weapon(move(weapon)), part(move(part)),
	damage(damage), health(health) {

}

CitizenInjuredEvent::~CitizenInjuredEvent() {

}

const string& CitizenInjuredEvent::GetType() const {
	static const string type = "citizen_injured";
	return type;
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
	name(move(name)), from(move(from)), destination(move(destination)) {

}

FleeStartEvent::~FleeStartEvent() {

}

const string& FleeStartEvent::GetType() const {
	static const string type = "flee_start";
	return type;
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
	name(move(name)), from(move(from)), reason(move(reason)) {

}

FleeEndEvent::~FleeEndEvent() {

}

const string& FleeEndEvent::GetType() const {
	static const string type = "flee_end";
	return type;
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
	party(move(party)), address(move(address)), home(move(home)) {

}

MeetingStartEvent::~MeetingStartEvent() {

}

const string& MeetingStartEvent::GetType() const {
	static const string type = "meeting_start";
	return type;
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
	party(move(party)), address(move(address)), home(move(home)) {

}

MeetingEndEvent::~MeetingEndEvent() {

}

const string& MeetingEndEvent::GetType() const {
	static const string type = "meeting_end";
	return type;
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
	name(move(name)), killer(move(killer)), weapon(move(weapon)), part(move(part)), location(move(location)) {

}

PlayerDeceaseEvent::~PlayerDeceaseEvent() {

}

const string& PlayerDeceaseEvent::GetType() const {
	static const string type = "player_decease";
	return type;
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
	name(move(name)), location(move(location)) {

}

PlayerReviveEvent::~PlayerReviveEvent() {

}

const string& PlayerReviveEvent::GetType() const {
	static const string type = "player_revive";
	return type;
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
	from(move(from)), to(move(to)), label(move(label)) {

}

ReceiveSmsEvent::ReceiveSmsEvent(string from, string to, string label, string content, int id, int option, int replyTo, string original) :
	from(move(from)), to(move(to)), label(move(label)), content(move(content)), id(id), option(option), replyTo(replyTo), original(move(original)) {

}

ReceiveSmsEvent::~ReceiveSmsEvent() {

}

const string& ReceiveSmsEvent::GetType() const {
	static const string type = "receive_sms";
	return type;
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
	elected(elected), party(move(party)), name(move(name)), partyName(move(partyName)), reason(move(reason)), other(move(other)) {

}

PartyLeaderEvent::~PartyLeaderEvent() {

}

const string& PartyLeaderEvent::GetType() const {
	static const string electedType = "party_leader_elected";
	static const string endedType = "party_leader_ended";
	return elected ? electedType : endedType;
}

bool PartyLeaderEvent::Match(Event* e, const ScriptContext& context) {
	if (!Event::Match(e, context)) return false; // 类型名不同(当选/卸任)在这里就分开了

	auto* other = static_cast<PartyLeaderEvent*>(e);
	return MatchLocationField(party, other->party, context) && MatchLocationField(name, other->name, context);
}

bool PartyLeaderEvent::GetLocalValue(const string& key, const ValueReceiver& receive) const {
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
