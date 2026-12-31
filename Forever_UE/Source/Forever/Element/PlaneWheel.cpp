#include "Element/PlaneWheel.h"

UPlaneWheelNose::UPlaneWheelNose()
{
	WheelRadius = 21.f; // 和模型的前轮一致(2026-12-18 飞机整体缩到0.7倍)
	FrictionForceMultiplier = 3.f;
	MaxSteerAngle = 40.f;
	bAffectedBySteering = true;
	bAffectedByBrake = false;
	bAffectedByHandbrake = false;
	bAffectedByEngine = false;
	SuspensionMaxRaise = 8.f;
	SuspensionMaxDrop = 8.f;
	SuspensionDampingRatio = 1.2f; // 过阻尼，落地不回弹
}

UPlaneWheelMain::UPlaneWheelMain()
{
	WheelRadius = 31.5f; // 和模型的主轮一致
	FrictionForceMultiplier = 3.f;
	MaxSteerAngle = 0.f;
	bAffectedBySteering = false;
	bAffectedByBrake = true;
	bAffectedByHandbrake = true;
	bAffectedByEngine = false;
	SuspensionMaxRaise = 8.f;
	SuspensionMaxDrop = 8.f;
	SuspensionDampingRatio = 1.2f; // 过阻尼，落地不回弹
}
