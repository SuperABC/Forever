#include "front.h"

#include "map/building.h"
#include "map/cabin.h"
#include "story/script.h"
#include "story/script_factory.h"
#include "common/config.h"

#include <algorithm>
#include <memory>

using namespace std;

ElevatorFront::ElevatorFront(Building* building, int specIndex, const string& interactName, int minLevel, int maxLevel,
	const string& scriptModName, const vector<string>& milestoneNames, ScriptFactory* scriptFactory) :
	building(building), specIndex(specIndex), interactName(interactName), minLevel(minLevel), maxLevel(maxLevel) {

	// 和ElevatorCabin同一个模式：指定了里程碑文件才创建Script，脚本变量供$$self.xxx引用。
	if (!milestoneNames.empty() && scriptFactory) {
		auto owned = make_unique<Script>(scriptFactory, scriptModName); // scriptModName为空=没有ScriptMod
		for (const string& milestoneName : milestoneNames) {
			owned->ReadMilestones(Config::GetScriptPath(milestoneName));
		}
		owned->SetOwner(ScriptOwnerKind::ElevatorFront, this);
		owned->SetStableKey("elevator_front:" + interactName);
		owned->SetValue("name", ValueType(interactName));
		owned->SetValue("building", ValueType(building ? building->GetName() : string()));
		owned->SetValue("min", ValueType(minLevel));
		owned->SetValue("max", ValueType(maxLevel));
		// 玩家还没走进来过：先按1楼(夹到范围内)给一个初值，免得脚本读到空值。
		owned->SetValue("floor", ValueType(clamp(0, minLevel, maxLevel)));
		script = owned.release();
	}
}

ElevatorFront::~ElevatorFront() {
	delete script;
}

void ElevatorFront::SetCabin(ElevatorCabin* inCabin) {
	cabin = inCabin;
	if (script) script->SetValue("cabin", ValueType(cabin ? cabin->GetInteractName() : string()));
}

void ElevatorFront::SetPlayerFloor(int level) {
	if (script) script->SetValue("floor", ValueType(clamp(level, minLevel, maxLevel)));
}

void ElevatorFront::AddOption(const string& option) {
	options.push_back(option);
}

void ElevatorFront::RemoveOption(const string& option) {
	options.erase(remove(options.begin(), options.end(), option), options.end());
}
