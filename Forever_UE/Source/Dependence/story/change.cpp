#include "change.h"

#include "../common/json.h"

#include <unordered_map>


using namespace std;

namespace {
	// 种类 -> 脚本里的类型名，下标就是ChangeKind的数值，顺序必须和change.h的枚举一致(下面有static_assert查个数)。
	const string kChangeKindNames[] = {
#define X(kind, name) #name,
		FOREVER_CHANGE_LIST(X)
#undef X
	};
	constexpr int kChangeKindCount = static_cast<int>(sizeof(kChangeKindNames) / sizeof(kChangeKindNames[0]));
	static_assert(kChangeKindCount == static_cast<int>(ChangeKind::HireNpc) + 1, "kChangeKindNames must list every ChangeKind");
}

const string& ChangeKindName(ChangeKind kind) {
	static const string unknown;
	const int index = static_cast<int>(kind);
	return index >= 0 && index < kChangeKindCount ? kChangeKindNames[index] : unknown;
}

bool FindChangeKind(const string& name, ChangeKind& outKind) {
	static const unordered_map<string, ChangeKind> kinds = [] {
		unordered_map<string, ChangeKind> map;
		for (int i = 0; i < kChangeKindCount; i++) map.emplace(kChangeKindNames[i], static_cast<ChangeKind>(i));
		return map;
	}();
	auto it = kinds.find(name);
	if (it == kinds.end()) return false;
	outKind = it->second;
	return true;
}

Change::Change(ChangeKind kind) :
	kind(kind), condition() {

}

Change::~Change() {

}

const std::string& Change::GetType() const {
	return ChangeKindName(kind);
}

const std::string& Change::GetCondition() const {
	return condition;
}

void Change::SetCondition(const std::string& condition) {
	this->condition = condition;
}

Change* Change::ParseJson(ChangeKind kind, const JsonValue& obj) {
	switch (kind) {
	case ChangeKind::PlaceHolder:
		return PlaceHolderChange::ParseJson(obj);
	case ChangeKind::GlobalMessage:
		return GlobalMessageChange::ParseJson(obj);
	case ChangeKind::DebugPrint:
		return DebugPrintChange::ParseJson(obj);
	case ChangeKind::SetValue:
		return SetValueChange::ParseJson(obj);
	case ChangeKind::GlobalSetting:
		return GlobalSettingChange::ParseJson(obj);
	case ChangeKind::RemoveValue:
		return RemoveValueChange::ParseJson(obj);
	case ChangeKind::DeactivateMilestone:
		return DeactivateMilestoneChange::ParseJson(obj);
	case ChangeKind::AddOption:
		return AddOptionChange::ParseJson(obj);
	case ChangeKind::RemoveOption:
		return RemoveOptionChange::ParseJson(obj);
	case ChangeKind::SpawnNpc:
		return SpawnNpcChange::ParseJson(obj);
	case ChangeKind::RemoveNpc:
		return RemoveNpcChange::ParseJson(obj);
	case ChangeKind::NPCRevive:
		return NPCReviveChange::ParseJson(obj);
	case ChangeKind::NPCTeleport:
		return NPCTeleportChange::ParseJson(obj);
	case ChangeKind::NPCNavigate:
		return NPCNavigateChange::ParseJson(obj);
	case ChangeKind::AssignTask:
		return AssignTaskChange::ParseJson(obj);
	case ChangeKind::TeleportPlayer:
		return TeleportPlayerChange::ParseJson(obj);
	case ChangeKind::OpenShop:
		return OpenShopChange::ParseJson(obj);
	case ChangeKind::StartPuzzle:
		return StartPuzzleChange::ParseJson(obj);
	case ChangeKind::PayWage:
		return PayWageChange::ParseJson(obj);
	case ChangeKind::EnterVehicle:
		return EnterVehicleChange::ParseJson(obj);
	case ChangeKind::ShowRoute:
		return ShowRouteChange::ParseJson(obj);
	case ChangeKind::VisualizeNavigation:
		return VisualizeNavigationChange::ParseJson(obj);
	case ChangeKind::VehicleCommand:
		return VehicleCommandChange::ParseJson(obj);
	case ChangeKind::VehicleNavigate:
		return VehicleNavigateChange::ParseJson(obj);
	case ChangeKind::LeaveVehicle:
		return LeaveVehicleChange::ParseJson(obj);
	case ChangeKind::BoardVehicle:
		return BoardVehicleChange::ParseJson(obj);
	case ChangeKind::ForceLeave:
		return ForceLeaveChange::ParseJson(obj);
	case ChangeKind::SetDoor:
		return SetDoorChange::ParseJson(obj);
	case ChangeKind::RecordObject:
		return RecordObjectChange::ParseJson(obj);
	case ChangeKind::RegisterDoor:
		return RegisterDoorChange::ParseJson(obj);
	case ChangeKind::JumpTime:
		return JumpTimeChange::ParseJson(obj);
	case ChangeKind::CreateTimer:
		return CreateTimerChange::ParseJson(obj);
	case ChangeKind::RemoveTimer:
		return RemoveTimerChange::ParseJson(obj);
	case ChangeKind::LaunchElevator:
		return LaunchElevatorChange::ParseJson(obj);
	case ChangeKind::Music:
		return MusicChange::ParseJson(obj);
	case ChangeKind::PlayerSleep:
		return PlayerSleepChange::ParseJson(obj);
	case ChangeKind::ChangeWeather:
		return ChangeWeatherChange::ParseJson(obj);
	case ChangeKind::ChangeWind:
		return ChangeWindChange::ParseJson(obj);
	case ChangeKind::ChangeControl:
		return ChangeControlChange::ParseJson(obj);
	case ChangeKind::PickAsset:
		return PickAssetChange::ParseJson(obj);
	case ChangeKind::GrantAsset:
		return GrantAssetChange::ParseJson(obj);
	case ChangeKind::DeductAsset:
		return DeductAssetChange::ParseJson(obj);
	case ChangeKind::DropAsset:
		return DropAssetChange::ParseJson(obj);
	case ChangeKind::SpawnEffect:
		return SpawnEffectChange::ParseJson(obj);
	case ChangeKind::SoundEffect:
		return SoundEffectChange::ParseJson(obj);
	case ChangeKind::SpawnActor:
		return SpawnActorChange::ParseJson(obj);
	case ChangeKind::DestroyAsset:
		return DestroyAssetChange::ParseJson(obj);
	case ChangeKind::SingleDamage:
		return SingleDamageChange::ParseJson(obj);
	case ChangeKind::SatisfyService:
		return SatisfyServiceChange::ParseJson(obj);
	case ChangeKind::AreaDamage:
		return AreaDamageChange::ParseJson(obj);
	case ChangeKind::CitizenFlee:
		return CitizenFleeChange::ParseJson(obj);
	case ChangeKind::SendSms:
		return SendSmsChange::ParseJson(obj);
	case ChangeKind::OpenWidget:
		return OpenWidgetChange::ParseJson(obj);
	case ChangeKind::CloseWidget:
		return CloseWidgetChange::ParseJson(obj);
	case ChangeKind::GrantVehicle:
		return GrantVehicleChange::ParseJson(obj);
	case ChangeKind::TransferMoney:
		return TransferMoneyChange::ParseJson(obj);
	case ChangeKind::HireNpc:
		return HireNpcChange::ParseJson(obj);
	default:
		THROW_EXCEPTION(InternalException, "Change type has no ordinary JSON parser.\n");
	}
}

ForRangeChange::ForRangeChange(string var, std::string from, std::string to, std::string step,
	vector<const Change*> changes) :
	Change(Kind), var(move(var)), from(move(from)), to(move(to)), step(move(step)), changes(move(changes)) {

}

ForRangeChange::~ForRangeChange() {
	// 子Change归for_range自己持有(Script::BuildChanges解析"do"时new出来的)。
	for (const Change* change : changes) delete change;
}

string ForRangeChange::GetVar() const {
	return var;
}

const std::string& ForRangeChange::GetFrom() const {
	return from;
}

const std::string& ForRangeChange::GetTo() const {
	return to;
}

const std::string& ForRangeChange::GetStep() const {
	return step;
}

const vector<const Change*>& ForRangeChange::GetChanges() const {
	return changes;
}

void ForRangeChange::SetUntil(std::string until) {
	this->until = move(until);
}

const std::string& ForRangeChange::GetUntil() const {
	return until;
}

PlaceHolderChange::PlaceHolderChange() :
	Change(Kind), label() {

}

PlaceHolderChange::PlaceHolderChange(std::string label) :
	Change(Kind), label(move(label)) {

}

PlaceHolderChange::~PlaceHolderChange() {

}

void PlaceHolderChange::SetLabel(std::string label) {
	this->label = move(label);
}

const std::string& PlaceHolderChange::GetLabel() const {
	return label;
}

GlobalMessageChange::GlobalMessageChange() :
	Change(Kind), message() {

}

GlobalMessageChange::GlobalMessageChange(std::string message, std::string category) :
	Change(Kind), message(move(message)), category(move(category)) {

}

GlobalMessageChange::~GlobalMessageChange() {

}

void GlobalMessageChange::SetMessage(std::string message) {
	this->message = move(message);
}

const std::string& GlobalMessageChange::GetMessage() const {
	return message;
}

void GlobalMessageChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& GlobalMessageChange::GetCategory() const {
	return category;
}

DebugPrintChange::DebugPrintChange() :
	Change(Kind), message() {

}

DebugPrintChange::DebugPrintChange(std::string message) :
	Change(Kind), message(move(message)) {

}

DebugPrintChange::~DebugPrintChange() {

}

void DebugPrintChange::SetMessage(std::string message) {
	this->message = move(message);
}

const std::string& DebugPrintChange::GetMessage() const {
	return message;
}

SetValueChange::SetValueChange() :
	Change(Kind), variable(), value() {

}

SetValueChange::SetValueChange(string variable, std::string value) :
	Change(Kind), variable(move(variable)), value(move(value)) {

}

SetValueChange::~SetValueChange() {

}

void SetValueChange::SetVariable(string variable) {
	this->variable = move(variable);
}

string SetValueChange::GetVariable() const {
	return variable;
}

void SetValueChange::SetValue(std::string value) {
	this->value = move(value);
}

const std::string& SetValueChange::GetValue() const {
	return value;
}

GlobalSettingChange::GlobalSettingChange() :
	Change(Kind), setting(), value() {

}

GlobalSettingChange::GlobalSettingChange(string setting, std::string value) :
	Change(Kind), setting(move(setting)), value(move(value)) {

}

GlobalSettingChange::~GlobalSettingChange() {

}

void GlobalSettingChange::SetSetting(string setting) {
	this->setting = move(setting);
}

string GlobalSettingChange::GetSetting() const {
	return setting;
}

void GlobalSettingChange::SetValue(std::string value) {
	this->value = move(value);
}

const std::string& GlobalSettingChange::GetValue() const {
	return value;
}

RemoveValueChange::RemoveValueChange() :
	Change(Kind), variable() {

}

RemoveValueChange::RemoveValueChange(string variable, string recursive) :
	Change(Kind), variable(move(variable)), recursive(move(recursive)) {

}

RemoveValueChange::~RemoveValueChange() {

}

void RemoveValueChange::SetVariable(string variable) {
	this->variable = move(variable);
}

string RemoveValueChange::GetVariable() const {
	return variable;
}

const string& RemoveValueChange::GetRecursive() const {
	return recursive;
}

DeactivateMilestoneChange::DeactivateMilestoneChange() :
	Change(Kind), milestone() {

}

DeactivateMilestoneChange::DeactivateMilestoneChange(string milestone) :
	Change(Kind), milestone(move(milestone)) {

}

DeactivateMilestoneChange::~DeactivateMilestoneChange() {

}

void DeactivateMilestoneChange::SetMilestone(string milestone) {
	this->milestone = move(milestone);
}

string DeactivateMilestoneChange::GetMilestone() const {
	return milestone;
}

AddOptionChange::AddOptionChange() :
	Change(Kind), name(), option() {

}

AddOptionChange::AddOptionChange(std::string name, std::string option, std::string category) :
	Change(Kind), name(move(name)), option(move(option)), category(move(category)) {

}

AddOptionChange::~AddOptionChange() {

}

void AddOptionChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& AddOptionChange::GetName() const {
	return name;
}

void AddOptionChange::SetOption(std::string option) {
	this->option = move(option);
}

const std::string& AddOptionChange::GetOption() const {
	return option;
}

void AddOptionChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& AddOptionChange::GetCategory() const {
	return category;
}

RemoveOptionChange::RemoveOptionChange() :
	Change(Kind), name(), option() {

}

RemoveOptionChange::RemoveOptionChange(std::string name, std::string option, std::string category) :
	Change(Kind), name(move(name)), option(move(option)), category(move(category)) {

}

RemoveOptionChange::~RemoveOptionChange() {

}

void RemoveOptionChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& RemoveOptionChange::GetName() const {
	return name;
}

void RemoveOptionChange::SetOption(std::string option) {
	this->option = move(option);
}

const std::string& RemoveOptionChange::GetOption() const {
	return option;
}

void RemoveOptionChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& RemoveOptionChange::GetCategory() const {
	return category;
}

SpawnNpcChange::SpawnNpcChange() :
	Change(Kind), avatar(), name(), gender(), birthday(), height(), weight(),
	nick(), deposit(), phone(), home(), jobs(), scheduler(), simulation(), exclusive() {

}

SpawnNpcChange::SpawnNpcChange(std::string avatar, std::string name, std::string gender, std::string birthday, std::string height, std::string weight,
	std::string nick, std::string deposit, std::string phone, std::string home, vector<std::string> jobs, std::string scheduler,
	std::string simulation, std::string exclusive) :
	Change(Kind), avatar(move(avatar)), name(move(name)), gender(move(gender)), birthday(move(birthday)), height(move(height)), weight(move(weight)),
	nick(move(nick)), deposit(move(deposit)), phone(move(phone)), home(move(home)), jobs(move(jobs)), scheduler(move(scheduler)), simulation(move(simulation)),
	exclusive(move(exclusive)) {

}

SpawnNpcChange::~SpawnNpcChange() {

}

void SpawnNpcChange::SetAvatar(std::string avatar) {
	this->avatar = move(avatar);
}

const std::string& SpawnNpcChange::GetAvatar() const {
	return avatar;
}

void SpawnNpcChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& SpawnNpcChange::GetName() const {
	return name;
}

void SpawnNpcChange::SetGender(std::string gender) {
	this->gender = move(gender);
}

const std::string& SpawnNpcChange::GetGender() const {
	return gender;
}

void SpawnNpcChange::SetBirthday(std::string birthday) {
	this->birthday = move(birthday);
}

const std::string& SpawnNpcChange::GetBirthday() const {
	return birthday;
}

void SpawnNpcChange::SetHeight(std::string height) {
	this->height = move(height);
}

const std::string& SpawnNpcChange::GetHeight() const {
	return height;
}

void SpawnNpcChange::SetWeight(std::string weight) {
	this->weight = move(weight);
}

const std::string& SpawnNpcChange::GetWeight() const {
	return weight;
}

void SpawnNpcChange::SetNick(std::string nick) {
	this->nick = move(nick);
}

const std::string& SpawnNpcChange::GetNick() const {
	return nick;
}

void SpawnNpcChange::SetDeposit(std::string deposit) {
	this->deposit = move(deposit);
}

const std::string& SpawnNpcChange::GetDeposit() const {
	return deposit;
}

void SpawnNpcChange::SetPhone(std::string phone) {
	this->phone = move(phone);
}

const std::string& SpawnNpcChange::GetPhone() const {
	return phone;
}

void SpawnNpcChange::SetHome(std::string home) {
	this->home = move(home);
}

const std::string& SpawnNpcChange::GetHome() const {
	return home;
}

void SpawnNpcChange::SetJobs(vector<std::string> jobs) {
	this->jobs = move(jobs);
}

const vector<std::string>& SpawnNpcChange::GetJobs() const {
	return jobs;
}

void SpawnNpcChange::SetScheduler(std::string scheduler) {
	this->scheduler = move(scheduler);
}

const std::string& SpawnNpcChange::GetScheduler() const {
	return scheduler;
}

void SpawnNpcChange::SetSimulation(std::string simulation) {
	this->simulation = move(simulation);
}

const std::string& SpawnNpcChange::GetSimulation() const {
	return simulation;
}

void SpawnNpcChange::SetExclusive(std::string exclusive) {
	this->exclusive = move(exclusive);
}

const std::string& SpawnNpcChange::GetExclusive() const {
	return exclusive;
}

RemoveNpcChange::RemoveNpcChange() :
	Change(Kind), name(), inherit() {

}

RemoveNpcChange::RemoveNpcChange(std::string name, std::string inherit) :
	Change(Kind), name(move(name)), inherit(move(inherit)) {

}

RemoveNpcChange::~RemoveNpcChange() {

}

void RemoveNpcChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& RemoveNpcChange::GetName() const {
	return name;
}

void RemoveNpcChange::SetInherit(std::string inherit) {
	this->inherit = move(inherit);
}

const std::string& RemoveNpcChange::GetInherit() const {
	return inherit;
}

NPCReviveChange::NPCReviveChange() :
	Change(Kind), name(), health() {

}

NPCReviveChange::NPCReviveChange(std::string name, std::string health) :
	Change(Kind), name(move(name)), health(move(health)) {

}

NPCReviveChange::~NPCReviveChange() {

}

void NPCReviveChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& NPCReviveChange::GetName() const {
	return name;
}

void NPCReviveChange::SetHealth(std::string health) {
	this->health = move(health);
}

const std::string& NPCReviveChange::GetHealth() const {
	return health;
}

NPCTeleportChange::NPCTeleportChange() :
	Change(Kind), name(), destination() {

}

NPCTeleportChange::NPCTeleportChange(std::string name, std::string destination) :
	Change(Kind), name(move(name)), destination(move(destination)) {

}

NPCTeleportChange::~NPCTeleportChange() {

}

void NPCTeleportChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& NPCTeleportChange::GetName() const {
	return name;
}

void NPCTeleportChange::SetDestination(std::string destination) {
	this->destination = move(destination);
}

const std::string& NPCTeleportChange::GetDestination() const {
	return destination;
}

NPCNavigateChange::NPCNavigateChange() :
	Change(Kind), name(), destination(), speed() {

}

NPCNavigateChange::NPCNavigateChange(string name, string destination, string speed) :
	Change(Kind), name(move(name)), destination(move(destination)), speed(move(speed)) {

}

NPCNavigateChange::~NPCNavigateChange() {

}

void NPCNavigateChange::SetName(string name) {
	this->name = move(name);
}

const string& NPCNavigateChange::GetName() const {
	return name;
}

void NPCNavigateChange::SetDestination(string destination) {
	this->destination = move(destination);
}

const string& NPCNavigateChange::GetDestination() const {
	return destination;
}

const string& NPCNavigateChange::GetSpeed() const {
	return speed;
}

AssignTaskChange::AssignTaskChange() :
	Change(Kind), task(), destination(), vehicles(), worker(), speed() {

}

AssignTaskChange::AssignTaskChange(string task, string destination, vector<string> vehicles, string worker, string speed) :
	Change(Kind), task(move(task)), destination(move(destination)), vehicles(move(vehicles)), worker(move(worker)), speed(move(speed)) {

}

AssignTaskChange::~AssignTaskChange() {

}

const string& AssignTaskChange::GetTask() const {
	return task;
}

const string& AssignTaskChange::GetDestination() const {
	return destination;
}

const vector<string>& AssignTaskChange::GetVehicles() const {
	return vehicles;
}

const string& AssignTaskChange::GetWorker() const {
	return worker;
}

const string& AssignTaskChange::GetSpeed() const {
	return speed;
}

TeleportPlayerChange::TeleportPlayerChange() :
	Change(Kind), destination() {

}

TeleportPlayerChange::TeleportPlayerChange(std::string destination) :
	Change(Kind), destination(move(destination)) {

}

TeleportPlayerChange::~TeleportPlayerChange() {

}

void TeleportPlayerChange::SetDestination(std::string destination) {
	this->destination = move(destination);
}

const std::string& TeleportPlayerChange::GetDestination() const {
	return destination;
}

OpenShopChange::OpenShopChange() :
	Change(Kind), saler() {

}

OpenShopChange::OpenShopChange(std::string saler) :
	Change(Kind), saler(move(saler)) {

}

OpenShopChange::~OpenShopChange() {

}

void OpenShopChange::SetSaler(std::string saler) {
	this->saler = move(saler);
}

const std::string& OpenShopChange::GetSaler() const {
	return saler;
}

StartPuzzleChange::StartPuzzleChange() :
	Change(Kind), puzzle(),
	param() {

}

StartPuzzleChange::StartPuzzleChange(std::string puzzle) :
	Change(Kind), puzzle(move(puzzle)),
	param() {

}

StartPuzzleChange::StartPuzzleChange(std::string puzzle, std::string param) :
	Change(Kind), puzzle(move(puzzle)),
	param(move(param)) {

}

StartPuzzleChange::~StartPuzzleChange() {

}

void StartPuzzleChange::SetPuzzle(std::string puzzle) {
	this->puzzle = move(puzzle);
}

const std::string& StartPuzzleChange::GetPuzzle() const {
	return puzzle;
}

void StartPuzzleChange::SetParam(std::string param) {
	this->param = move(param);
}

const std::string& StartPuzzleChange::GetParam() const {
	return param;
}

PayWageChange::PayWageChange() :
	Change(Kind), amount() {

}

PayWageChange::PayWageChange(std::string amount) :
	Change(Kind), amount(move(amount)) {

}

PayWageChange::~PayWageChange() {

}

void PayWageChange::SetAmount(std::string amount) {
	this->amount = move(amount);
}

const std::string& PayWageChange::GetAmount() const {
	return amount;
}

EnterVehicleChange::EnterVehicleChange() :
	Change(Kind), vehicle() {

}

EnterVehicleChange::EnterVehicleChange(std::string vehicle) :
	Change(Kind), vehicle(move(vehicle)) {

}

EnterVehicleChange::~EnterVehicleChange() {

}

void EnterVehicleChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& EnterVehicleChange::GetVehicle() const {
	return vehicle;
}

ShowRouteChange::ShowRouteChange() :
	Change(Kind), target() {

}

ShowRouteChange::ShowRouteChange(std::string target) :
	Change(Kind), target(move(target)) {

}

ShowRouteChange::~ShowRouteChange() {

}

const std::string& ShowRouteChange::GetTarget() const {
	return target;
}

VisualizeNavigationChange::VisualizeNavigationChange() :
	Change(Kind), address() {

}

VisualizeNavigationChange::VisualizeNavigationChange(std::string address) :
	Change(Kind), address(move(address)) {

}

VisualizeNavigationChange::~VisualizeNavigationChange() {

}

void VisualizeNavigationChange::SetAddress(std::string address) {
	this->address = move(address);
}

const std::string& VisualizeNavigationChange::GetAddress() const {
	return address;
}

VehicleCommandChange::VehicleCommandChange() :
	Change(Kind), vehicle(), command() {

}

VehicleCommandChange::VehicleCommandChange(std::string vehicle, std::string command) :
	Change(Kind), vehicle(move(vehicle)), command(move(command)) {

}

VehicleCommandChange::~VehicleCommandChange() {

}

void VehicleCommandChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& VehicleCommandChange::GetVehicle() const {
	return vehicle;
}

void VehicleCommandChange::SetCommand(std::string command) {
	this->command = move(command);
}

const std::string& VehicleCommandChange::GetCommand() const {
	return command;
}

VehicleNavigateChange::VehicleNavigateChange() :
	Change(Kind), vehicle(), destination() {

}

VehicleNavigateChange::VehicleNavigateChange(std::string vehicle, std::string destination) :
	Change(Kind), vehicle(move(vehicle)), destination(move(destination)) {

}

VehicleNavigateChange::~VehicleNavigateChange() {

}

void VehicleNavigateChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& VehicleNavigateChange::GetVehicle() const {
	return vehicle;
}

void VehicleNavigateChange::SetDestination(std::string destination) {
	this->destination = move(destination);
}

const std::string& VehicleNavigateChange::GetDestination() const {
	return destination;
}

LeaveVehicleChange::LeaveVehicleChange() :
	Change(Kind), vehicle() {

}

LeaveVehicleChange::LeaveVehicleChange(std::string vehicle) :
	Change(Kind), vehicle(move(vehicle)) {

}

LeaveVehicleChange::~LeaveVehicleChange() {

}

void LeaveVehicleChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& LeaveVehicleChange::GetVehicle() const {
	return vehicle;
}

BoardVehicleChange::BoardVehicleChange() :
	Change(Kind), vehicle() {

}

BoardVehicleChange::BoardVehicleChange(std::string vehicle) :
	Change(Kind), vehicle(move(vehicle)) {

}

BoardVehicleChange::~BoardVehicleChange() {

}

void BoardVehicleChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& BoardVehicleChange::GetVehicle() const {
	return vehicle;
}

ForceLeaveChange::ForceLeaveChange() :
	Change(Kind), vehicle() {

}

ForceLeaveChange::ForceLeaveChange(std::string vehicle) :
	Change(Kind), vehicle(move(vehicle)) {

}

ForceLeaveChange::~ForceLeaveChange() {

}

void ForceLeaveChange::SetVehicle(std::string vehicle) {
	this->vehicle = move(vehicle);
}

const std::string& ForceLeaveChange::GetVehicle() const {
	return vehicle;
}

SetDoorChange::SetDoorChange() :
	Change(Kind), name(), access() {

}

SetDoorChange::SetDoorChange(std::string name, std::string access) :
	Change(Kind), name(move(name)), access(move(access)) {

}

SetDoorChange::~SetDoorChange() {

}

void SetDoorChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& SetDoorChange::GetName() const {
	return name;
}

void SetDoorChange::SetAccess(std::string access) {
	this->access = move(access);
}

const std::string& SetDoorChange::GetAccess() const {
	return access;
}

RecordObjectChange::RecordObjectChange() :
	Change(Kind), object(), kind(), policy(), variable() {

}

RecordObjectChange::RecordObjectChange(std::string object, std::string kind, std::string policy, std::string variable) :
	Change(Kind), object(move(object)), kind(move(kind)), policy(move(policy)), variable(move(variable)) {

}

RecordObjectChange::~RecordObjectChange() {

}

void RecordObjectChange::SetObject(std::string object) { this->object = move(object); }
const std::string& RecordObjectChange::GetObject() const { return object; }
void RecordObjectChange::SetKind(std::string kind) { this->kind = move(kind); }
const std::string& RecordObjectChange::GetKind() const { return kind; }
void RecordObjectChange::SetPolicy(std::string policy) { this->policy = move(policy); }
const std::string& RecordObjectChange::GetPolicy() const { return policy; }
void RecordObjectChange::SetVariable(std::string variable) { this->variable = move(variable); }
const std::string& RecordObjectChange::GetVariable() const { return variable; }

RegisterDoorChange::RegisterDoorChange() :
	Change(Kind), name(), citizen(), pass() {

}

RegisterDoorChange::RegisterDoorChange(std::string name, std::string citizen, std::string pass) :
	Change(Kind), name(move(name)), citizen(move(citizen)), pass(move(pass)) {

}

RegisterDoorChange::~RegisterDoorChange() {

}

void RegisterDoorChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& RegisterDoorChange::GetName() const {
	return name;
}

void RegisterDoorChange::SetCitizen(std::string citizen) {
	this->citizen = move(citizen);
}

const std::string& RegisterDoorChange::GetCitizen() const {
	return citizen;
}

void RegisterDoorChange::SetPass(std::string pass) {
	this->pass = move(pass);
}

const std::string& RegisterDoorChange::GetPass() const {
	return pass;
}

JumpTimeChange::JumpTimeChange() :
	Change(Kind), time(), mode() {

}

JumpTimeChange::JumpTimeChange(std::string time, std::string mode) :
	Change(Kind), time(move(time)), mode(move(mode)) {

}

JumpTimeChange::~JumpTimeChange() {

}

void JumpTimeChange::SetTime(std::string time) {
	this->time = move(time);
}

const std::string& JumpTimeChange::GetTime() const {
	return time;
}

void JumpTimeChange::SetMode(std::string mode) {
	this->mode = move(mode);
}

const std::string& JumpTimeChange::GetMode() const {
	return mode;
}

CreateTimerChange::CreateTimerChange() :
	Change(Kind), name(), time(), category(), label(), mode() {

}

CreateTimerChange::CreateTimerChange(std::string name, std::string time, std::string category, std::string label,
	std::string mode) :
	Change(Kind), name(move(name)), time(move(time)), category(move(category)), label(move(label)), mode(move(mode)) {

}

CreateTimerChange::~CreateTimerChange() {

}

void CreateTimerChange::SetMode(std::string mode) {
	this->mode = move(mode);
}

const std::string& CreateTimerChange::GetMode() const {
	return mode;
}

void CreateTimerChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& CreateTimerChange::GetName() const {
	return name;
}

void CreateTimerChange::SetTime(std::string time) {
	this->time = move(time);
}

const std::string& CreateTimerChange::GetTime() const {
	return time;
}

void CreateTimerChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& CreateTimerChange::GetCategory() const {
	return category;
}

void CreateTimerChange::SetLabel(std::string label) {
	this->label = move(label);
}

const std::string& CreateTimerChange::GetLabel() const {
	return label;
}

RemoveTimerChange::RemoveTimerChange() :
	Change(Kind), name() {

}

RemoveTimerChange::RemoveTimerChange(std::string name) :
	Change(Kind), name(move(name)) {

}

RemoveTimerChange::~RemoveTimerChange() {

}

void RemoveTimerChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& RemoveTimerChange::GetName() const {
	return name;
}

LaunchElevatorChange::LaunchElevatorChange() :
	Change(Kind), building(), elevator(), command(), floor() {

}

LaunchElevatorChange::LaunchElevatorChange(std::string building, std::string elevator, std::string command, std::string floor) :
	Change(Kind), building(move(building)), elevator(move(elevator)), command(move(command)), floor(move(floor)) {

}

LaunchElevatorChange::~LaunchElevatorChange() {

}

void LaunchElevatorChange::SetBuilding(std::string building) {
	this->building = move(building);
}

const std::string& LaunchElevatorChange::GetBuilding() const {
	return building;
}

void LaunchElevatorChange::SetElevator(std::string elevator) {
	this->elevator = move(elevator);
}

const std::string& LaunchElevatorChange::GetElevator() const {
	return elevator;
}

void LaunchElevatorChange::SetCommand(std::string command) {
	this->command = move(command);
}

const std::string& LaunchElevatorChange::GetCommand() const {
	return command;
}

void LaunchElevatorChange::SetFloor(std::string floor) {
	this->floor = move(floor);
}

const std::string& LaunchElevatorChange::GetFloor() const {
	return floor;
}

MusicChange::MusicChange() :
	Change(Kind) {

}

MusicChange::MusicChange(std::string track, std::string op, std::string asset, std::string loop, std::string position) :
	Change(Kind), track(move(track)), op(move(op)), asset(move(asset)), loop(move(loop)), position(move(position)) {

}

MusicChange::~MusicChange() {

}

PlayerSleepChange::PlayerSleepChange() :
	Change(Kind), hour() {

}

PlayerSleepChange::PlayerSleepChange(std::string hour) :
	Change(Kind), hour(move(hour)) {

}

PlayerSleepChange::~PlayerSleepChange() {

}

void PlayerSleepChange::SetHour(std::string hour) {
	this->hour = move(hour);
}

const std::string& PlayerSleepChange::GetHour() const {
	return hour;
}

ChangeWeatherChange::ChangeWeatherChange() :
	Change(Kind), weather(), intensity() {

}

ChangeWeatherChange::ChangeWeatherChange(std::string weather, std::string intensity) :
	Change(Kind), weather(move(weather)), intensity(move(intensity)) {

}

ChangeWeatherChange::~ChangeWeatherChange() {

}

void ChangeWeatherChange::SetWeather(std::string weather) {
	this->weather = move(weather);
}

const std::string& ChangeWeatherChange::GetWeather() const {
	return weather;
}

void ChangeWeatherChange::SetIntensity(std::string intensity) {
	this->intensity = move(intensity);
}

const std::string& ChangeWeatherChange::GetIntensity() const {
	return intensity;
}

ChangeWindChange::ChangeWindChange() :
	Change(Kind), intensity() {

}

ChangeWindChange::ChangeWindChange(std::string intensity) :
	Change(Kind), intensity(move(intensity)) {

}

ChangeWindChange::~ChangeWindChange() {

}

void ChangeWindChange::SetIntensity(std::string intensity) {
	this->intensity = move(intensity);
}

const std::string& ChangeWindChange::GetIntensity() const {
	return intensity;
}

ChangeControlChange::ChangeControlChange() :
	Change(Kind), name() {

}

ChangeControlChange::ChangeControlChange(std::string name) :
	Change(Kind), name(move(name)) {

}

ChangeControlChange::~ChangeControlChange() {

}

void ChangeControlChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& ChangeControlChange::GetName() const {
	return name;
}

PickAssetChange::PickAssetChange() :
	Change(Kind), asset() {

}

PickAssetChange::PickAssetChange(std::string asset) :
	Change(Kind), asset(move(asset)) {

}

PickAssetChange::~PickAssetChange() {

}

void PickAssetChange::SetAsset(std::string asset) {
	this->asset = move(asset);
}

const std::string& PickAssetChange::GetAsset() const {
	return asset;
}

GrantAssetChange::GrantAssetChange() :
	Change(Kind), type(), count(), slot() {

}

GrantAssetChange::GrantAssetChange(std::string type, std::string count, std::string slot) :
	Change(Kind), type(move(type)), count(move(count)), slot(move(slot)) {

}

GrantAssetChange::~GrantAssetChange() {

}

void GrantAssetChange::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& GrantAssetChange::GetAssetType() const {
	return type;
}

void GrantAssetChange::SetCount(std::string count) {
	this->count = move(count);
}

const std::string& GrantAssetChange::GetCount() const {
	return count;
}

void GrantAssetChange::SetSlot(std::string slot) {
	this->slot = move(slot);
}

const std::string& GrantAssetChange::GetSlot() const {
	return slot;
}

DeductAssetChange::DeductAssetChange() :
	Change(Kind), type(), count() {

}

DeductAssetChange::DeductAssetChange(std::string type, std::string count) :
	Change(Kind), type(move(type)), count(move(count)) {

}

DeductAssetChange::~DeductAssetChange() {

}

void DeductAssetChange::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& DeductAssetChange::GetAssetType() const {
	return type;
}

void DeductAssetChange::SetCount(std::string count) {
	this->count = move(count);
}

const std::string& DeductAssetChange::GetCount() const {
	return count;
}

DropAssetChange::DropAssetChange() :
	Change(Kind), type(), count() {

}

DropAssetChange::DropAssetChange(std::string type, std::string count) :
	Change(Kind), type(move(type)), count(move(count)) {

}

DropAssetChange::~DropAssetChange() {

}

void DropAssetChange::SetAssetType(std::string type) {
	this->type = move(type);
}

const std::string& DropAssetChange::GetAssetType() const {
	return type;
}

void DropAssetChange::SetCount(std::string count) {
	this->count = move(count);
}

const std::string& DropAssetChange::GetCount() const {
	return count;
}


SpawnEffectChange::SpawnEffectChange() :
	Change(Kind), effect(), scale(), asset() {

}

SpawnEffectChange::SpawnEffectChange(std::string effect, std::string scale, std::string asset, std::string position,
	std::string normal) :
	Change(Kind), effect(move(effect)), scale(move(scale)), asset(move(asset)), position(move(position)), normal(move(normal)) {

}

SpawnEffectChange::~SpawnEffectChange() {

}

void SpawnEffectChange::SetEffect(std::string effect) {
	this->effect = move(effect);
}

const std::string& SpawnEffectChange::GetEffect() const {
	return effect;
}

void SpawnEffectChange::SetScale(std::string scale) {
	this->scale = move(scale);
}

const std::string& SpawnEffectChange::GetScale() const {
	return scale;
}

void SpawnEffectChange::SetAsset(std::string asset) {
	this->asset = move(asset);
}

const std::string& SpawnEffectChange::GetAsset() const {
	return asset;
}

void SpawnEffectChange::SetPosition(std::string position) {
	this->position = move(position);
}

const std::string& SpawnEffectChange::GetPosition() const {
	return position;
}

void SpawnEffectChange::SetNormal(std::string normal) {
	this->normal = move(normal);
}

const std::string& SpawnEffectChange::GetNormal() const {
	return normal;
}

SoundEffectChange::SoundEffectChange() :
	Change(Kind), sound(), position(), asset(), volume(), pitch() {

}

SoundEffectChange::SoundEffectChange(std::string sound, std::string position, std::string asset, std::string volume,
	std::string pitch) :
	Change(Kind), sound(move(sound)), position(move(position)), asset(move(asset)), volume(move(volume)), pitch(move(pitch)) {

}

SoundEffectChange::~SoundEffectChange() {

}

void SoundEffectChange::SetSound(std::string sound) {
	this->sound = move(sound);
}

const std::string& SoundEffectChange::GetSound() const {
	return sound;
}

void SoundEffectChange::SetPosition(std::string position) {
	this->position = move(position);
}

const std::string& SoundEffectChange::GetPosition() const {
	return position;
}

void SoundEffectChange::SetAsset(std::string asset) {
	this->asset = move(asset);
}

const std::string& SoundEffectChange::GetAsset() const {
	return asset;
}

void SoundEffectChange::SetVolume(std::string volume) {
	this->volume = move(volume);
}

const std::string& SoundEffectChange::GetVolume() const {
	return volume;
}

void SoundEffectChange::SetPitch(std::string pitch) {
	this->pitch = move(pitch);
}

const std::string& SoundEffectChange::GetPitch() const {
	return pitch;
}

SpawnActorChange::SpawnActorChange() :
	Change(Kind), assetPath(), animPath(), position(), direction(), scale(), speed(), lifetime() {

}

SpawnActorChange::SpawnActorChange(std::string assetPath, std::string position, std::string direction, std::string scale,
	std::string speed, std::string lifetime, std::string animPath) :
	Change(Kind), assetPath(move(assetPath)), animPath(move(animPath)), position(move(position)), direction(move(direction)), scale(move(scale)),
	speed(move(speed)), lifetime(move(lifetime)) {

}

SpawnActorChange::~SpawnActorChange() {

}

void SpawnActorChange::SetAssetPath(std::string assetPath) {
	this->assetPath = move(assetPath);
}

const std::string& SpawnActorChange::GetAssetPath() const {
	return assetPath;
}

void SpawnActorChange::SetAnimPath(std::string animPath) {
	this->animPath = move(animPath);
}

const std::string& SpawnActorChange::GetAnimPath() const {
	return animPath;
}

void SpawnActorChange::SetPosition(std::string position) {
	this->position = move(position);
}

const std::string& SpawnActorChange::GetPosition() const {
	return position;
}

void SpawnActorChange::SetDirection(std::string direction) {
	this->direction = move(direction);
}

const std::string& SpawnActorChange::GetDirection() const {
	return direction;
}

void SpawnActorChange::SetScale(std::string scale) {
	this->scale = move(scale);
}

const std::string& SpawnActorChange::GetScale() const {
	return scale;
}

void SpawnActorChange::SetSpeed(std::string speed) {
	this->speed = move(speed);
}

const std::string& SpawnActorChange::GetSpeed() const {
	return speed;
}

void SpawnActorChange::SetLifetime(std::string lifetime) {
	this->lifetime = move(lifetime);
}

const std::string& SpawnActorChange::GetLifetime() const {
	return lifetime;
}

DestroyAssetChange::DestroyAssetChange() :
	Change(Kind), asset() {

}

DestroyAssetChange::DestroyAssetChange(std::string asset) :
	Change(Kind), asset(move(asset)) {

}

DestroyAssetChange::~DestroyAssetChange() {

}

void DestroyAssetChange::SetAsset(std::string asset) {
	this->asset = move(asset);
}

const std::string& DestroyAssetChange::GetAsset() const {
	return asset;
}

SingleDamageChange::SingleDamageChange() :
	Change(Kind), target(), damage(), source(), weapon(), part() {

}

SingleDamageChange::SingleDamageChange(std::string target, std::string damage, std::string source, std::string weapon, std::string part) :
	Change(Kind), target(move(target)), damage(move(damage)), source(move(source)), weapon(move(weapon)), part(move(part)) {

}

SingleDamageChange::~SingleDamageChange() {

}

void SingleDamageChange::SetTarget(std::string target) {
	this->target = move(target);
}

const std::string& SingleDamageChange::GetTarget() const {
	return target;
}

void SingleDamageChange::SetDamage(std::string damage) {
	this->damage = move(damage);
}

const std::string& SingleDamageChange::GetDamage() const {
	return damage;
}

void SingleDamageChange::SetSource(std::string source) {
	this->source = move(source);
}

const std::string& SingleDamageChange::GetSource() const {
	return source;
}

void SingleDamageChange::SetWeapon(std::string weapon) {
	this->weapon = move(weapon);
}

const std::string& SingleDamageChange::GetWeapon() const {
	return weapon;
}

void SingleDamageChange::SetPart(std::string part) {
	this->part = move(part);
}

const std::string& SingleDamageChange::GetPart() const {
	return part;
}

AreaDamageChange::AreaDamageChange() :
	Change(Kind), position(), radius(), damage(), occlusion(), power(), source(), weapon() {

}

AreaDamageChange::AreaDamageChange(std::string position, std::string radius, std::string damage, std::string occlusion,
	std::string power, std::string source, std::string weapon) :
	Change(Kind), position(move(position)), radius(move(radius)), damage(move(damage)), occlusion(move(occlusion)), power(move(power)),
	source(move(source)), weapon(move(weapon)) {

}

AreaDamageChange::~AreaDamageChange() {

}

void AreaDamageChange::SetPosition(std::string position) {
	this->position = move(position);
}

const std::string& AreaDamageChange::GetPosition() const {
	return position;
}

void AreaDamageChange::SetRadius(std::string radius) {
	this->radius = move(radius);
}

const std::string& AreaDamageChange::GetRadius() const {
	return radius;
}

void AreaDamageChange::SetDamage(std::string damage) {
	this->damage = move(damage);
}

const std::string& AreaDamageChange::GetDamage() const {
	return damage;
}

void AreaDamageChange::SetOcclusion(std::string occlusion) {
	this->occlusion = move(occlusion);
}

const std::string& AreaDamageChange::GetOcclusion() const {
	return occlusion;
}

void AreaDamageChange::SetPower(std::string power) {
	this->power = move(power);
}

const std::string& AreaDamageChange::GetPower() const {
	return power;
}

void AreaDamageChange::SetSource(std::string source) {
	this->source = move(source);
}

const std::string& AreaDamageChange::GetSource() const {
	return source;
}

void AreaDamageChange::SetWeapon(std::string weapon) {
	this->weapon = move(weapon);
}

const std::string& AreaDamageChange::GetWeapon() const {
	return weapon;
}

SatisfyServiceChange::SatisfyServiceChange() :
	Change(Kind), target(), category(), count() {

}

SatisfyServiceChange::SatisfyServiceChange(std::string target, std::string category, std::string count) :
	Change(Kind), target(move(target)), category(move(category)), count(move(count)) {

}

SatisfyServiceChange::~SatisfyServiceChange() {

}

void SatisfyServiceChange::SetTarget(std::string target) {
	this->target = move(target);
}

const std::string& SatisfyServiceChange::GetTarget() const {
	return target;
}

void SatisfyServiceChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& SatisfyServiceChange::GetCategory() const {
	return category;
}

void SatisfyServiceChange::SetCount(std::string count) {
	this->count = move(count);
}

const std::string& SatisfyServiceChange::GetCount() const {
	return count;
}

CitizenFleeChange::CitizenFleeChange() :
	Change(Kind), name(), from() {

}

CitizenFleeChange::CitizenFleeChange(string name, string from) :
	Change(Kind), name(move(name)), from(move(from)) {

}

CitizenFleeChange::~CitizenFleeChange() {

}

const string& CitizenFleeChange::GetName() const {
	return name;
}

const string& CitizenFleeChange::GetFrom() const {
	return from;
}

SendSmsChange::SendSmsChange() :
	Change(Kind), from(), to(), content(), options(), label() {

}

SendSmsChange::SendSmsChange(string from, string to, string content, vector<string> options, string label) :
	Change(Kind), from(move(from)), to(move(to)), content(move(content)), options(move(options)), label(move(label)) {

}

SendSmsChange::~SendSmsChange() {

}

const string& SendSmsChange::GetFrom() const {
	return from;
}

const string& SendSmsChange::GetTo() const {
	return to;
}

const string& SendSmsChange::GetContent() const {
	return content;
}

const vector<string>& SendSmsChange::GetOptions() const {
	return options;
}

const string& SendSmsChange::GetLabel() const {
	return label;
}

RequestGetChange::RequestGetChange() :
	Change(Kind), request(), params(), variable() {

}

RequestGetChange::RequestGetChange(string request, string params, string variable) :
	Change(Kind), request(move(request)), params(move(params)), variable(move(variable)) {

}

RequestGetChange::~RequestGetChange() {

}

const string& RequestGetChange::GetRequest() const {
	return request;
}

const string& RequestGetChange::GetParams() const {
	return params;
}

const string& RequestGetChange::GetVariable() const {
	return variable;
}

RequestPostChange::RequestPostChange() :
	Change(Kind), request(), params(), variable() {

}

RequestPostChange::RequestPostChange(string request, string params, string variable) :
	Change(Kind), request(move(request)), params(move(params)), variable(move(variable)) {

}

RequestPostChange::~RequestPostChange() {

}

const string& RequestPostChange::GetRequest() const {
	return request;
}

const string& RequestPostChange::GetParams() const {
	return params;
}

const string& RequestPostChange::GetVariable() const {
	return variable;
}

OpenWidgetChange::OpenWidgetChange() :
	Change(Kind), widget(), modal() {

}

OpenWidgetChange::OpenWidgetChange(std::string widget, std::string modal) :
	Change(Kind), widget(move(widget)), modal(move(modal)) {

}

OpenWidgetChange::~OpenWidgetChange() {

}

void OpenWidgetChange::SetWidget(std::string widget) {
	this->widget = move(widget);
}

const std::string& OpenWidgetChange::GetWidget() const {
	return widget;
}

void OpenWidgetChange::SetModal(std::string modal) {
	this->modal = move(modal);
}

const std::string& OpenWidgetChange::GetModal() const {
	return modal;
}

CloseWidgetChange::CloseWidgetChange() :
	Change(Kind), widget() {

}

CloseWidgetChange::CloseWidgetChange(std::string widget) :
	Change(Kind), widget(move(widget)) {

}

CloseWidgetChange::~CloseWidgetChange() {

}

void CloseWidgetChange::SetWidget(std::string widget) {
	this->widget = move(widget);
}

const std::string& CloseWidgetChange::GetWidget() const {
	return widget;
}

GrantVehicleChange::GrantVehicleChange() :
	Change(Kind), category() {

}

GrantVehicleChange::GrantVehicleChange(std::string category) :
	Change(Kind), category(move(category)) {

}

GrantVehicleChange::~GrantVehicleChange() {

}

void GrantVehicleChange::SetCategory(std::string category) {
	this->category = move(category);
}

const std::string& GrantVehicleChange::GetCategory() const {
	return category;
}

TransferMoneyChange::TransferMoneyChange() :
	Change(Kind), from(), fromName(), to(), toName(), amount() {

}

TransferMoneyChange::TransferMoneyChange(std::string from, std::string fromName, std::string to, std::string toName, std::string amount) :
	Change(Kind), from(move(from)), fromName(move(fromName)), to(move(to)), toName(move(toName)), amount(move(amount)) {

}

TransferMoneyChange::~TransferMoneyChange() {

}

void TransferMoneyChange::SetFrom(std::string from) {
	this->from = move(from);
}

const std::string& TransferMoneyChange::GetFrom() const {
	return from;
}

void TransferMoneyChange::SetFromName(std::string fromName) {
	this->fromName = move(fromName);
}

const std::string& TransferMoneyChange::GetFromName() const {
	return fromName;
}

void TransferMoneyChange::SetTo(std::string to) {
	this->to = move(to);
}

const std::string& TransferMoneyChange::GetTo() const {
	return to;
}

void TransferMoneyChange::SetToName(std::string toName) {
	this->toName = move(toName);
}

const std::string& TransferMoneyChange::GetToName() const {
	return toName;
}

void TransferMoneyChange::SetAmount(std::string amount) {
	this->amount = move(amount);
}

const std::string& TransferMoneyChange::GetAmount() const {
	return amount;
}

HireNpcChange::HireNpcChange() :
	Change(Kind), name(), workplace() {

}

HireNpcChange::HireNpcChange(std::string name, std::string workplace) :
	Change(Kind), name(move(name)), workplace(move(workplace)) {

}

HireNpcChange::~HireNpcChange() {

}

void HireNpcChange::SetName(std::string name) {
	this->name = move(name);
}

const std::string& HireNpcChange::GetName() const {
	return name;
}

void HireNpcChange::SetWorkplace(std::string workplace) {
	this->workplace = move(workplace);
}

const std::string& HireNpcChange::GetWorkplace() const {
	return workplace;
}

Change* SetValueChange::ParseJson(const JsonValue& obj) {
	auto variable = obj["variable"];
	auto value = obj["value"];
	if (variable.IsNull() || value.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing variable or value for set_value change.\n");
	}
	return new SetValueChange(variable.AsString(), value.AsString());
}

Change* RemoveValueChange::ParseJson(const JsonValue& obj) {
	// variable是变量名本身(规则同set_value)，不是表达式。recursive可选，布尔表达式(JSON的true/false也行)，省略=只删它自己。
	auto variable = obj["variable"];
	if (variable.IsNull() || variable.AsString().empty()) {
		THROW_EXCEPTION(DataException, "Missing variable for remove_value change.\n");
	}
	return new RemoveValueChange(variable.AsString(), obj["recursive"].AsString());
}

Change* DeactivateMilestoneChange::ParseJson(const JsonValue& obj) {
	// milestone是里程碑名字面量(和subsequences里写的名字一样)，不是表达式。
	auto milestone = obj["milestone"];
	if (milestone.IsNull() || milestone.AsString().empty()) {
		THROW_EXCEPTION(DataException, "Missing milestone for deactivate_milestone change.\n");
	}
	return new DeactivateMilestoneChange(milestone.AsString());
}

Change* GlobalSettingChange::ParseJson(const JsonValue& obj) {
	auto setting = obj["setting"];
	auto value = obj["value"];
	if (setting.IsNull() || value.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing setting or value for global_setting change.\n");
	}
	return new GlobalSettingChange(setting.AsString(), value.AsString());
}

Change* PlaceHolderChange::ParseJson(const JsonValue& obj) {
	return new PlaceHolderChange(obj["label"].AsString());
}

Change* DebugPrintChange::ParseJson(const JsonValue& obj) {
	return new DebugPrintChange(obj["message"].AsString());
}

Change* AddOptionChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto option = obj["option"];
	if (name.IsNull() || option.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or option for add_option change.\n");
	}
	// category可选：citizen/vehicle/door/elevator/asset，指定后只有对应的域去找目标，不指定就每个域各试一遍(慢)。
	auto category = obj["category"];
	string categoryText = category.IsNull() ? string() : category.AsString();
	if (!categoryText.empty() && categoryText != "citizen" && categoryText != "vehicle" && categoryText != "door"
		&& categoryText != "elevator" && categoryText != "asset") {
		THROW_EXCEPTION(DataException, "Unknown category for add_option change (citizen/vehicle/door/elevator/asset).\n");
	}
	return new AddOptionChange(name.AsString(), option.AsString(), categoryText);
}

Change* StartPuzzleChange::ParseJson(const JsonValue& obj) {
	auto puzzle = obj["puzzle"];
	if (puzzle.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing puzzle for start_puzzle change.\n");
	}
	// param可选：剧情脚本传给小游戏的启动参数(表达式)，缺省为空串
	auto param = obj["param"];
	return new StartPuzzleChange(puzzle.AsString(), param.IsNull() ? string() : param.AsString());
}

Change* OpenShopChange::ParseJson(const JsonValue& obj) {
	return new OpenShopChange();
}

Change* PayWageChange::ParseJson(const JsonValue& obj) {
	auto amount = obj["amount"];
	if (amount.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing amount for pay_wage change.\n");
	}
	return new PayWageChange(amount.AsString());
}

Change* HireNpcChange::ParseJson(const JsonValue& obj) {
	if (obj["name"].IsNull() || obj["workplace"].IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or workplace for hire_npc change.\n");
	}
	return new HireNpcChange(obj["name"].AsString(), obj["workplace"].AsString());
}

Change* TransferMoneyChange::ParseJson(const JsonValue& obj) {
	const string from = obj["from"].AsString();
	const string to = obj["to"].AsString();
	auto isHolderKind = [](const string& value) {
		return value == "citizen" || value == "organization" || value == "government" || value == "outside";
	};
	if (!isHolderKind(from) || !isHolderKind(to)) {
		THROW_EXCEPTION(DataException, "Unknown from/to for transfer_money change (citizen/organization/government/outside).\n");
	}
	if (obj["amount"].IsNull()) {
		THROW_EXCEPTION(DataException, "Missing amount for transfer_money change.\n");
	}
	return new TransferMoneyChange(from, obj["from_name"].AsString(), to, obj["to_name"].AsString(), obj["amount"].AsString());
}

Change* EnterVehicleChange::ParseJson(const JsonValue& obj) {
	auto vehicle = obj["vehicle"];
	if (vehicle.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing vehicle for enter_vehicle change.\n");
	}
	return new EnterVehicleChange(vehicle.AsString());
}

Change* VehicleCommandChange::ParseJson(const JsonValue& obj) {
	auto vehicle = obj["vehicle"];
	auto command = obj["command"];
	if (vehicle.IsNull() || command.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing vehicle or command for vehicle_command change.\n");
	}
	return new VehicleCommandChange(vehicle.AsString(), command.AsString());
}

Change* VehicleNavigateChange::ParseJson(const JsonValue& obj) {
	auto vehicle = obj["vehicle"];
	auto destination = obj["destination"];
	if (vehicle.IsNull() || destination.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing vehicle or destination for vehicle_navigate change.\n");
	}
	return new VehicleNavigateChange(vehicle.AsString(), destination.AsString());
}

Change* ShowRouteChange::ParseJson(const JsonValue& obj) {
	auto target = obj["name"];
	if (target.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for show_route change.\n");
	}
	return new ShowRouteChange(target.AsString());
}

Change* VisualizeNavigationChange::ParseJson(const JsonValue& obj) {
	auto address = obj["address"];
	if (address.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing address for visualize_navigation change.\n");
	}
	return new VisualizeNavigationChange(address.AsString());
}

Change* BoardVehicleChange::ParseJson(const JsonValue& obj) {
	auto vehicle = obj["vehicle"];
	if (vehicle.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing vehicle for board_vehicle change.\n");
	}
	return new BoardVehicleChange(vehicle.AsString());
}

Change* LeaveVehicleChange::ParseJson(const JsonValue& obj) {
	auto vehicle = obj["vehicle"];
	if (vehicle.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing vehicle for leave_vehicle change.\n");
	}
	return new LeaveVehicleChange(vehicle.AsString());
}

Change* ForceLeaveChange::ParseJson(const JsonValue& obj) {
	// vehicle可以省略(留空=玩家当前所在的任何载具)，见ForceLeaveChange。
	auto vehicle = obj["vehicle"];
	return new ForceLeaveChange(vehicle.IsNull() ? string() : vehicle.AsString());
}

Change* SetDoorChange::ParseJson(const JsonValue& obj) {
	// access可以写JSON布尔(true/false)，也可以写字符串表达式——AsString()把JSON布尔转成
	// "true"/"false"，执行时统一按布尔表达式求值。
	auto name = obj["name"];
	auto access = obj["access"];
	if (name.IsNull() || access.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or access for set_door change.\n");
	}
	return new SetDoorChange(name.AsString(), access.AsString());
}

Change* GlobalMessageChange::ParseJson(const JsonValue& obj) {
	auto message = obj["message"];
	if (message.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing message for global_message change.\n");
	}
	// category可选：接收方的脚本类别，逗号分隔多个(main/organization/job/citizen/vehicle/door/elevator/building/room/zone/asset)，
	// 缺省=所有脚本都收。写错的类别直接报错。
	auto category = obj["category"];
	string categoryText = category.IsNull() ? string() : category.AsString();
	{
		static const char* const kCategories[] = { "main", "organization", "job", "citizen", "vehicle", "door",
			"elevator", "building", "room", "zone", "asset" };
		size_t start = 0;
		while (!categoryText.empty() && start <= categoryText.size()) {
			size_t comma = categoryText.find(',', start);
			string item = categoryText.substr(start, comma == string::npos ? string::npos : comma - start);
			bool known = false;
			for (const char* candidate : kCategories) known |= (item == candidate);
			if (!known) {
				THROW_EXCEPTION(DataException, "Unknown category for global_message change (main/organization/job/citizen/vehicle/door/elevator/building/room/zone/asset, comma separated).\n");
			}
			if (comma == string::npos) break;
			start = comma + 1;
		}
	}
	return new GlobalMessageChange(message.AsString(), categoryText);
}

Change* ChangeWeatherChange::ParseJson(const JsonValue& obj) {
	// weather是表达式，求值结果是天气名cloudy/rain/snow；intensity也是表达式，结果是0~1的强度，可以不写(按0.5)。
	auto weather = obj["weather"];
	if (weather.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing weather for change_weather change.\n");
	}
	return new ChangeWeatherChange(weather.AsString(), obj["intensity"].IsNull() ? string() : obj["intensity"].AsString());
}

Change* ChangeWindChange::ParseJson(const JsonValue& obj) {
	// intensity是表达式，求值结果是0~1的风力。
	auto intensity = obj["intensity"];
	if (intensity.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing intensity for change_wind change.\n");
	}
	return new ChangeWindChange(intensity.AsString());
}

Change* PickAssetChange::ParseJson(const JsonValue& obj) {
	// asset可以省略(=执行这个Change的脚本所属的资产)。
	return new PickAssetChange(obj["asset"].AsString());
}

Change* SpawnEffectChange::ParseJson(const JsonValue& obj) {
	// effect/scale/asset/position/normal都可以省略：不生成特效、缩放1、执行这个Change的脚本所属的资产的位置、朝上。
	return new SpawnEffectChange(obj["effect"].AsString(), obj["scale"].AsString(), obj["asset"].AsString(),
		obj["position"].AsString(), obj["normal"].AsString());
}

Change* OpenWidgetChange::ParseJson(const JsonValue& obj) {
	// modal可以省略(=独占)。
	if (obj["widget"].IsNull()) {
		THROW_EXCEPTION(DataException, "Missing widget for open_widget change.\n");
	}
	return new OpenWidgetChange(obj["widget"].AsString(), obj["modal"].AsString());
}

Change* CloseWidgetChange::ParseJson(const JsonValue& obj) {
	if (obj["widget"].IsNull()) {
		THROW_EXCEPTION(DataException, "Missing widget for close_widget change.\n");
	}
	return new CloseWidgetChange(obj["widget"].AsString());
}

Change* GrantVehicleChange::ParseJson(const JsonValue& obj) {
	if (obj["category"].IsNull()) {
		THROW_EXCEPTION(DataException, "Missing category for grant_vehicle change.\n");
	}
	return new GrantVehicleChange(obj["category"].AsString());
}

Change* SoundEffectChange::ParseJson(const JsonValue& obj) {
	// position/asset/volume/pitch都可以省略：执行脚本所属资产的位置、音量和音调倍率1。
	return new SoundEffectChange(obj["sound"].AsString(), obj["position"].AsString(), obj["asset"].AsString(),
		obj["volume"].AsString(), obj["pitch"].AsString());
}

Change* MusicChange::ParseJson(const JsonValue& obj) {
	// asset只有play要、loop默认不循环、position只有seek要，见Core/player/music.md。
	return new MusicChange(obj["track"].AsString(), obj["op"].AsString(), obj["asset"].AsString(),
		obj["loop"].AsString(), obj["position"].AsString());
}

Change* SpawnActorChange::ParseJson(const JsonValue& obj) {
	// direction/scale/speed/lifetime/animPath可以省略：不旋转、缩放1、用蓝图里的初速度、不限存活时间、静止。
	return new SpawnActorChange(obj["assetPath"].AsString(), obj["position"].AsString(), obj["direction"].AsString(),
		obj["scale"].AsString(), obj["speed"].AsString(), obj["lifetime"].AsString(), obj["animPath"].AsString());
}

Change* SingleDamageChange::ParseJson(const JsonValue& obj) {
	// source/weapon/part只用于击杀信息，可以省略。
	return new SingleDamageChange(obj["target"].AsString(), obj["damage"].AsString(), obj["source"].AsString(),
		obj["weapon"].AsString(), obj["part"].AsString());
}

Change* PlayerSleepChange::ParseJson(const JsonValue& obj) {
	// hour可选：省略=按玩家操控的市民的清醒度算要睡多久(还不困就不睡)；给了就睡那么多游戏小时(表达式)。
	return new PlayerSleepChange(obj["hour"].AsString());
}

Change* SatisfyServiceChange::ParseJson(const JsonValue& obj) {
	// target省略=玩家当前操控的市民。
	return new SatisfyServiceChange(obj["target"].AsString(), obj["category"].AsString(), obj["count"].AsString());
}

Change* AreaDamageChange::ParseJson(const JsonValue& obj) {
	// position省略=执行脚本所属资产的位置；occlusion省略=false；power省略=1。
	return new AreaDamageChange(obj["position"].AsString(), obj["radius"].AsString(), obj["damage"].AsString(),
		obj["occlusion"].AsString(), obj["power"].AsString(), obj["source"].AsString(), obj["weapon"].AsString());
}

Change* DestroyAssetChange::ParseJson(const JsonValue& obj) {
	// asset可以省略(=执行这个Change的脚本所属的资产)。
	return new DestroyAssetChange(obj["asset"].AsString());
}

Change* NPCReviveChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	if (name.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for npc_revive change.\n");
	}
	// health可以省略(=满血)。
	return new NPCReviveChange(name.AsString(), obj["health"].AsString());
}

Change* NPCTeleportChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto destination = obj["destination"];
	if (name.IsNull() || destination.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or destination for npc_teleport change.\n");
	}
	return new NPCTeleportChange(name.AsString(), destination.AsString());
}

Change* RemoveNpcChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	if (name.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for remove_npc change.\n");
	}
	return new RemoveNpcChange(name.AsString(), obj["inherit"].AsString()); // inherit省略=false
}

Change* TeleportPlayerChange::ParseJson(const JsonValue& obj) {
	auto destination = obj["destination"];
	if (destination.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing destination for teleport_player change.\n");
	}
	return new TeleportPlayerChange(destination.AsString());
}

Change* SpawnNpcChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto gender = obj["gender"];
	auto birthday = obj["birthday"];
	// gender、birthday可以不写：不写就用日程mod声明的，见story.md"spawn_npc"。
	if (name.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for spawn_npc change.\n");
	}
	vector<string> jobs;
	for (auto job : obj["jobs"]) jobs.push_back(job.AsString());
	// 其余字段都可选；哪些真正生效见story.md"spawn_npc"。
	return new SpawnNpcChange(obj["avatar"].AsString(), name.AsString(), gender.AsString(), birthday.AsString(),
		obj["height"].AsString(), obj["weight"].AsString(), obj["nick"].AsString(), obj["deposit"].AsString(),
		obj["phone"].AsString(), obj["home"].AsString(), jobs, obj["scheduler"].AsString(), obj["simulation"].AsString(),
		obj["exclusive"].AsString());
}

Change* CreateTimerChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto time = obj["time"];
	if (name.IsNull() || time.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or time for create_timer change.\n");
	}
	// category/label可以省略：省略时计时器归创建它的脚本自己，见story.md"计时器"一节。
	// mode省略=absolute，可选absolute/relative/real/next，见CreateTimerChange::SetMode。
	return new CreateTimerChange(name.AsString(), time.AsString(), obj["category"].AsString(), obj["label"].AsString(),
		obj["mode"].AsString());
}

Change* JumpTimeChange::ParseJson(const JsonValue& obj) {
	auto time = obj["time"];
	if (time.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing time for jump_time change.\n");
	}
	// mode同create_timer(absolute/relative/next，不支持real)，省略=absolute。
	return new JumpTimeChange(time.AsString(), obj["mode"].AsString());
}

Change* RemoveTimerChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	if (name.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for remove_timer change.\n");
	}
	return new RemoveTimerChange(name.AsString());
}

Change* LaunchElevatorChange::ParseJson(const JsonValue& obj) {
	auto building = obj["building"];
	auto elevator = obj["elevator"];
	auto command = obj["command"];
	// floor可选：给了就直接按层号发车，否则解析command文字；两个都没给才报错。
	auto floor = obj["floor"];
	if (elevator.IsNull() || (command.IsNull() && floor.IsNull())) {
		THROW_EXCEPTION(DataException, "Missing elevator, or both command and floor, for launch_elevator change.\n");
	}
	return new LaunchElevatorChange(building.AsString(), elevator.AsString(),
		command.IsNull() ? string() : command.AsString(), floor.IsNull() ? string() : floor.AsString());
}

Change* RemoveOptionChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto option = obj["option"];
	if (name.IsNull() || option.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or option for remove_option change.\n");
	}
	// category可选：citizen/vehicle/door/elevator/asset，指定后只有对应的域去找目标，不指定就每个域各试一遍(慢)。
	auto category = obj["category"];
	string categoryText = category.IsNull() ? string() : category.AsString();
	if (!categoryText.empty() && categoryText != "citizen" && categoryText != "vehicle" && categoryText != "door"
		&& categoryText != "elevator" && categoryText != "asset") {
		THROW_EXCEPTION(DataException, "Unknown category for remove_option change (citizen/vehicle/door/elevator/asset).\n");
	}
	return new RemoveOptionChange(name.AsString(), option.AsString(), categoryText);
}

Change* NPCNavigateChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto destination = obj["destination"];
	if (name.IsNull() || destination.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or destination for npc_navigate change.\n");
	}
	// speed可省略(空=1.0)：走路速度倍率表达式，载入时检查语法。
	string speed = obj["speed"].AsString();
	{
		Expression checker;
		if (!speed.empty() && !checker.Parse(speed)) {
			THROW_EXCEPTION(DataException, "Invalid expression \"" + speed + "\" in speed of npc_navigate change.\n");
		}
	}
	return new NPCNavigateChange(name.AsString(), destination.AsString(), move(speed));
}

Change* CitizenFleeChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto from = obj["from"];
	if (name.IsNull() || from.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or from for citizen_flee change.\n");
	}
	return new CitizenFleeChange(name.AsString(), from.AsString());
}

Change* SendSmsChange::ParseJson(const JsonValue& obj) {
	auto from = obj["from"];
	auto to = obj["to"];
	if (from.IsNull() || to.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing from or to for send_sms change.\n");
	}
	// options是JSON数组，每一项各自是一个表达式(求值结果是选项文字)，载入时就检查语法。
	vector<string> options;
	for (auto option : obj["options"]) {
		string source = option.AsString();
		Expression checker;
		if (source.empty() || !checker.Parse(source)) {
			THROW_EXCEPTION(DataException, "Invalid expression \"" + source + "\" in options of send_sms change.\n");
		}
		options.push_back(move(source));
	}
	return new SendSmsChange(from.AsString(), to.AsString(), obj["content"].AsString(), move(options), obj["label"].AsString());
}

Change* AssignTaskChange::ParseJson(const JsonValue& obj) {
	auto destination = obj["destination"];
	if (destination.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing destination for assign_task change.\n");
	}
	// task/vehicles/worker都可省略：task空=无标签，vehicles空=只走路，worker空=自动挑闲置员工。
	// vehicles是JSON数组，每一项各自是一个表达式(求值结果是载具category，空串=走路)，载入时就检查语法，写错立刻报错。
	vector<string> vehicles;
	for (auto vehicle : obj["vehicles"]) {
		string source = vehicle.AsString();
		Expression checker;
		if (!source.empty() && !checker.Parse(source)) {
			THROW_EXCEPTION(DataException, "Invalid expression \"" + source + "\" in vehicles of assign_task change.\n");
		}
		vehicles.push_back(move(source));
	}
	string speed = obj["speed"].AsString();
	{
		Expression checker;
		if (!speed.empty() && !checker.Parse(speed)) {
			THROW_EXCEPTION(DataException, "Invalid expression \"" + speed + "\" in speed of assign_task change.\n");
		}
	}
	return new AssignTaskChange(obj["task"].AsString(), destination.AsString(), move(vehicles), obj["worker"].AsString(), move(speed));
}

Change* ChangeControlChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	if (name.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name for change_control change.\n");
	}
	return new ChangeControlChange(name.AsString());
}

Change* RecordObjectChange::ParseJson(const JsonValue& obj) {
	// {"object":"zone|building|room","kind":mod type(可空),"policy":"first|random"(可空),"variable":结果变量}，
	// 见Map::ApplyChange。
	auto object = obj["object"];
	auto variable = obj["variable"];
	if (object.IsNull() || variable.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing object or variable for record_object change.\n");
	}
	return new RecordObjectChange(object.AsString(), obj["kind"].AsString(), obj["policy"].AsString(), variable.AsString());
}

Change* RegisterDoorChange::ParseJson(const JsonValue& obj) {
	auto name = obj["name"];
	auto citizen = obj["citizen"];
	if (name.IsNull() || citizen.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing name or citizen for register_door change.\n");
	}
	// pass省略时按true(允许通过)。
	return new RegisterDoorChange(name.AsString(), citizen.AsString(), obj["pass"].AsString());
}

Change* GrantAssetChange::ParseJson(const JsonValue& obj) {
	auto assetType = obj["asset_type"];
	if (assetType.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing asset_type for grant_asset change.\n");
	}
	// count可以省略(=1)，slot可以省略。
	return new GrantAssetChange(assetType.AsString(), obj["count"].AsString(), obj["slot"].AsString());
}

Change* DeductAssetChange::ParseJson(const JsonValue& obj) {
	auto assetType = obj["asset_type"];
	if (assetType.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing asset_type for deduct_asset change.\n");
	}
	return new DeductAssetChange(assetType.AsString(), obj["count"].AsString());
}

Change* DropAssetChange::ParseJson(const JsonValue& obj) {
	auto assetType = obj["asset_type"];
	if (assetType.IsNull()) {
		THROW_EXCEPTION(DataException, "Missing asset_type for drop_asset change.\n");
	}
	return new DropAssetChange(assetType.AsString(), obj["count"].AsString());
}
