#include "populace/scheduler.h"

#include "common/error.h"
#include "common/random.h"

#include "populace/citizen.h"
#include "story/script.h"
#include "story/script_factory.h"
#include "common/config.h"

using namespace std;

Scheduler::Scheduler(SchedulerFactory* factory, ScriptFactory* scriptFactory, const string& id, Citizen* citizen) :
	factory(factory), citizen(citizen) {
	mod = factory->CreateScheduler(id);
	// scriptModName/milestoneNames由mod的SetProperty()填好，见scheduler_mod.h。
	if (mod) MOD_CALL(mod, mod->SetProperty());
	script = mod ? MakeScript(scriptFactory, mod->scriptModName, mod->milestoneNames) : nullptr;
	if (script) {
		script->SetOwner(ScriptOwnerKind::Citizen, citizen);
		// 供milestone脚本里$$self.name引用绑定的市民姓名。
		script->SetValue("name", ValueType(citizen ? citizen->GetName() : string()));
	}
}

Scheduler::~Scheduler() {
	delete script;
	if (mod) factory->DestroyScheduler(mod);
}

string Scheduler::GetType() const {
	return mod ? mod->GetType() : string();
}

Script* Scheduler::GetScript() const { return script; }

void Scheduler::SyncOccupant() {
	// 走mod的虚函数：occupantName在mod堆上，Core不能直接赋值(跨DLL堆，见Dependence/common/mod.md"跨DLL的内存")。
	const string name = citizen ? citizen->GetName() : string();
	MOD_CALL(mod, mod->SetOccupantName(name.c_str()));
}

void Scheduler::SetCitizen() {
	if (!mod || !citizen) return;
	// mod在这里可以抽随机数(比如随机身高)：用这个mod实例自己的随机流，同terrain/room等包装类。
	RandomScope scope(RandomRegistry::GetInstanceStream(mod));
	SyncOccupant();
	const Time birthday(citizen->GetBirthYear(), citizen->GetBirthMonth(), citizen->GetBirthDay());
	MOD_CALL(mod, mod->SetCitizen(citizen->GetGender() == GENDER_FEMALE, birthday));
}

string Scheduler::GetGender() const { return mod ? mod->gender : string(); }
string Scheduler::GetBirthday() const { return mod ? mod->birthday : string(); }
float Scheduler::GetHeight() const { return mod ? mod->height : 0.f; }
float Scheduler::GetWeight() const { return mod ? mod->weight : 0.f; }
string Scheduler::GetAvatar() const { return mod ? mod->avatar : string(); }

void Scheduler::DailyPlan(const Time& currentTime, RequestHandle* request) {
	if (!mod) return;
	SyncOccupant();
	MOD_CALL(mod, mod->DailyPlan(currentTime, request));
}

const unordered_map<string, Time>& Scheduler::GetPlans() const {
	static const unordered_map<string, Time> empty;
	return mod ? mod->plans : empty;
}

vector<Change*> Scheduler::ExecNode(const string& node, RequestHandle* request) {
	if (!mod) return {};
	SyncOccupant();
	MOD_CALL(mod, mod->ExecNode(node, request));
	return mod->changes; // 只复制指针值，所有权留在mod自己身上
}

int Scheduler::SelectService(const string& category, const vector<ServiceOption>& options, int64_t wealth, int assigned) {
	if (!mod) return assigned;
	SyncOccupant();
	const int selected = MOD_CALL(mod, mod->SelectService(category, options, wealth, assigned));
	if (selected >= 0 && selected < static_cast<int>(options.size())) return selected;
	debugf(DebugLevel::Warning, "Scheduler mod %s selected service option %d of %d in category %s, ignored.\n",
		mod->GetType(), selected, static_cast<int>(options.size()), category.c_str());
	return assigned;
}
