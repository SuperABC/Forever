#include "cabin.h"

#include "map/building.h"
#include "map/front.h"
#include "story/script.h"
#include "story/script_factory.h"
#include "common/config.h"

#include <algorithm>
#include <memory>

using namespace std;

ElevatorCabin::ElevatorCabin(Building* building, int specIndex, const string& interactName, int shaftIndex,
	int minLevel, int maxLevel, int initialLevel, float initialZ,
	const string& scriptModName, const vector<string>& milestoneNames, ScriptFactory* scriptFactory) :
	building(building), specIndex(specIndex), interactName(interactName), shaftIndex(shaftIndex),
	minLevel(minLevel), maxLevel(maxLevel), currentLevel(initialLevel), currentZ(initialZ), targetLevel(initialLevel) {

	// 和Door同一个模式：指定了里程碑文件才创建Script，脚本变量供$$self.xxx引用。
	if (!milestoneNames.empty() && scriptFactory) {
		auto owned = make_unique<Script>(scriptFactory, scriptModName); // scriptModName为空=没有ScriptMod
		for (const string& milestoneName : milestoneNames) {
			owned->ReadMilestones(Config::GetScriptPath(milestoneName));
		}
		owned->SetOwner(ScriptOwnerKind::ElevatorCabin, this);
		owned->SetStableKey("elevator_cabin:" + interactName);
		owned->SetValue("name", ValueType(interactName));
		owned->SetValue("building", ValueType(building ? building->GetName() : string()));
		owned->SetValue("min", ValueType(minLevel));
		owned->SetValue("max", ValueType(maxLevel));
		script = owned.release();
	}
}

ElevatorCabin::~ElevatorCabin() {
	delete script;
}

void ElevatorCabin::SetFront(ElevatorFront* inFront) {
	front = inFront;
	if (script) script->SetValue("front", ValueType(front ? front->GetInteractName() : string()));
}

void ElevatorCabin::Launch(int level) {
	level = clamp(level, minLevel, maxLevel);
	if (!moving && level == currentLevel) return;
	fromZ = currentZ;
	targetLevel = level;
	elapsed = 0.f;
	moving = true;
}

void ElevatorCabin::Arrive(float targetZ) {
	currentLevel = targetLevel;
	currentZ = targetZ;
	velocity = 0.f;
	moving = false;
	elapsed = 0.f;
}

void ElevatorCabin::AddOption(const string& option) {
	options.push_back(option);
}

void ElevatorCabin::RemoveOption(const string& option) {
	options.erase(remove(options.begin(), options.end(), option), options.end());
}
