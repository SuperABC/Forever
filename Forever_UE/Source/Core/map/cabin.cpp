#include "cabin.h"

#include "map/building.h"
#include "map/front.h"
#include "story/script.h"
#include "story/script_factory.h"
#include "common/config.h"

#include <algorithm>
#include <cmath>
#include <memory>

using namespace std;

namespace {
	constexpr float kArriveDistance = 0.5f;

	// 原来的UE侧积分原样搬进Core：一步最多1/60秒，加速度a=cruise/ease。返回是否已经到站。
	bool StepCabin(float& z, float& velocity, float targetZ, float cruiseSpeed, float accel, float h) {
		const float rem = targetZ - z;
		const float direction = rem >= 0.f ? 1.f : -1.f;
		const float remAbs = fabsf(rem);
		if (remAbs <= kArriveDistance && fabsf(velocity) <= accel * h * 3.f) {
			z = targetZ;
			velocity = 0.f;
			return true;
		}

		const float toward = velocity * direction;
		if (toward < 0.f) {
			velocity += direction * accel * h;
		}
		else if (remAbs <= toward * toward / (2.f * accel)) {
			const float need = toward * toward / (2.f * max(remAbs, 1.e-6f));
			const float decel = need <= accel * 1.5f ? need : accel;
			const float newToward = toward - decel * h;
			velocity = direction * max(newToward, 0.f);
		}
		else {
			velocity = direction * min(toward + accel * h, cruiseSpeed);
		}

		const float prevRem = rem;
		z += velocity * h;
		if ((targetZ - z) * prevRem <= 0.f && fabsf(velocity) <= accel * h * 3.f) {
			z = targetZ;
			velocity = 0.f;
			return true;
		}
		return false;
	}
}

ElevatorCabin::ElevatorCabin(Building* building, int specIndex, const string& interactName, int shaftIndex,
	int minLevel, int maxLevel, int initialLevel, float initialZ,
	float inCruiseSpeed, float inEaseSeconds,
	const string& scriptModName, const vector<string>& milestoneNames, ScriptFactory* scriptFactory) :
	building(building), specIndex(specIndex), interactName(interactName), shaftIndex(shaftIndex),
	minLevel(minLevel), maxLevel(maxLevel), currentLevel(initialLevel), currentZ(initialZ), targetLevel(initialLevel),
	cruiseSpeed(inCruiseSpeed), easeSeconds(inEaseSeconds) {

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
	targetLevel = level;
	moving = true;
}

void ElevatorCabin::Advance(double deltaSeconds) {
	if (!moving || !(deltaSeconds > 0.0) || !building) return;
	const float targetZ = building->GetFloorWorldZ(targetLevel);
	if (cruiseSpeed <= 0.f) {
		Arrive(targetZ);
		return;
	}

	const float ease = max(easeSeconds, 0.01f);
	// 跳时间一步可能是一小时以上：给一个保守的“从当前速度出发也必已到站”的上界，
	// 超过就直接落地，避免按1/60秒循环几十万次。短步仍然走和原来UE侧一致的分段积分。
	const double distance = fabs(static_cast<double>(targetZ) - currentZ);
	const double speedBound = max(static_cast<double>(cruiseSpeed), fabs(static_cast<double>(velocity)));
	const double arrivalBound = 12.0 * ease + (distance + 4.0 * speedBound * ease) / speedBound;
	if (deltaSeconds >= arrivalBound) {
		Arrive(targetZ);
		return;
	}

	const long long steps = max(1LL, static_cast<long long>(ceil(deltaSeconds * 60.0)));
	const float h = static_cast<float>(deltaSeconds / static_cast<double>(steps));
	const float accel = cruiseSpeed / ease;
	for (long long i = 0; i < steps; i++) {
		if (StepCabin(currentZ, velocity, targetZ, cruiseSpeed, accel, h)) {
			Arrive(targetZ);
			return;
		}
		UpdateLevelFromPosition();
	}
}

void ElevatorCabin::UpdateLevelFromPosition() {
	if (!building) return;
	currentLevel = clamp(building->GetLevelAtZ(currentZ), minLevel, maxLevel);
}

void ElevatorCabin::Arrive(float targetZ) {
	currentLevel = targetLevel;
	currentZ = targetZ;
	velocity = 0.f;
	moving = false;
}

void ElevatorCabin::AddOption(const string& option) {
	options.push_back(option);
}

void ElevatorCabin::RemoveOption(const string& option) {
	options.erase(remove(options.begin(), options.end(), option), options.end());
}
