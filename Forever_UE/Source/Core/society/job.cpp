#include "society/job.h"

#include "common/error.h"
#include "common/random.h"

#include "story/script.h"
#include "story/script_factory.h"
#include "common/config.h"
#include "populace/citizen.h"
#include "map/room.h"
#include "society/economy.h"

using namespace std;

Job::Job(JobFactory* factory, ScriptFactory* scriptFactory, const string& id, Room* position) :
	factory(factory), position(position) {
	Economy::MarkIndustryInputsChanged(); // 新的开放岗位(到岗率的分母)
	mod = factory->CreateJob(id);
	// scriptModName/milestoneNames由mod的SetProperty()填好，都空则没有脚本，见MakeScript。
	if (mod) MOD_CALL(mod, mod->SetProperty());
	script = mod ? MakeScript(scriptFactory, mod->scriptModName, mod->milestoneNames) : nullptr;
	if (script) {
		script->SetOwner(ScriptOwnerKind::Job, this); // 所属组织由Organization挂上岗位时补(SetOwnerParent)
		// 供milestone脚本里$$self.name引用这个Job的唯一名字（JobMod的GetName()）。
		script->SetValue("name", ValueType(string(mod->GetName())));
		// 组织派的任务(assign_task)：task=进行中的任务类别标签(空串=空闲)，由Traffic::BeginTask/EndTask写，见job.md。
		script->SetValue("task", ValueType(string()));
	}
}

Job::~Job() {
	Economy::MarkIndustryInputsChanged();
	delete script;
	if (mod) factory->DestroyJob(mod);
}

string Job::GetType() const {
	return mod ? mod->GetType() : string();
}

Room* Job::GetPosition() const { return position; }
Script* Job::GetScript() const { return script; }

Citizen* Job::GetOccupant() const { return occupant; }
void Job::SetOccupant(Citizen* citizen) {
	if (occupant != citizen) Economy::MarkIndustryInputsChanged(); // 到岗率
	occupant = citizen;
	// 给Job脚本暴露上班的人和通勤地址，脚本里用$$self.occupant/home/workplace
	// 驱动上下班(npc_navigate + create_timer)，见job.md"脚本驱动通勤"。空岗时occupant/地址为空串。
	if (script) {
		Room* home = citizen ? citizen->GetRoom() : nullptr;
		script->SetValue("occupant", ValueType(citizen ? citizen->GetName() : string()));
		script->SetValue("home", ValueType(home ? home->GetAddress() : string()));
		script->SetValue("workplace", ValueType(position ? position->GetAddress() : string()));
	}
}

bool Job::IsOpen() const { return !closed; }
void Job::SetClosed(bool value) {
	if (closed != value) Economy::MarkIndustryInputsChanged(); // 到岗率
	closed = value;
}

void Job::DailyPlan(const Time& currentTime, RequestHandle* request) {
	if (!mod) return;
	RandomScope scope(RandomRegistry::GetInstanceStream(mod)); // mod排计划时可以用GetRandom(比如上下班时刻随机)，走这个实例的种子流
	MOD_CALL(mod, mod->DailyPlan(currentTime, request));
}

const unordered_map<string, Time>& Job::GetPlans() const {
	static const unordered_map<string, Time> empty;
	return mod ? mod->plans : empty;
}

vector<Change*> Job::ExecNode(const string& node, RequestHandle* request) {
	if (!mod) return {};
	// 走mod的虚函数：occupantName在mod堆上，Core不能直接赋值(跨DLL堆，见Dependence/common/mod.md"跨DLL的内存")。
	const string occupantName = occupant ? occupant->GetName() : string();
	MOD_CALL(mod, mod->SetOccupantName(occupantName.c_str()));
	MOD_CALL(mod, mod->ExecNode(node, request));
	return mod->changes; // 只复制指针值，所有权留在mod自己身上
}
