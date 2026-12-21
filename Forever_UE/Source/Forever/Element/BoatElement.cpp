#include "Element/BoatElement.h"

#include "Framework/CoreGuard.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Input/ForeverKeyBindingSubsystem.h"
#include "Water/WaterQuery.h"

#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

#include "map/map.h"

namespace {
	// AddOnScreenDebugMessage的key：同一个key新消息会替换旧消息。9000/200/201/202/210已被占用(见PlaneElement.cpp)。
	constexpr int32 kBoatHudKey = 211;
	constexpr float kBoatCmPerSecToKmh = 0.036f; // cm/s -> m/s(0.01) -> km/h(3.6)
}

ABoatElement::ABoatElement()
{
	// 船没有轮子：基类建好的4个轮子清掉(Chaos轮式载具组件留着，基类的输入/驻车调用都是普通成员调用，没轮子无害)。
	vehicleMovement->WheelSetups.Reset();
	// 纯C++驱动轮子的动画实例对船没用。
	carMesh->SetAnimInstanceClass(nullptr);

	// 重心下移50cm(基类AVehicleElement的蓝图变量centerOfMassOffset，BeginPlay时叠加到物理资产算出的重心上，Z取负=下移)：
	// 物理资产是包住船体的一个盒子，重心在盒子中央，比真实船高，高速转弯/被托起时容易侧翻。蓝图Details的Mass分类里可以改。
	centerOfMassOffset = FVector(0.f, 0.f, -50.f);

	// 船的浮力/阻力/推进在Tick里自己算，关掉基类的通用水体受力(否则两套浮力叠加)。
	bApplyWaterPhysics = false;
	bRoadVehicle = false; // 不在路网上跑

	// 追尾视角：弹簧臂跟鼠标环视(同车)，船大，臂长拉远。
	cameraBoom->TargetArmLength = 1800.f;
	cameraBoom->SetRelativeLocation(FVector(0.f, 0.f, 300.f));

	// 船尾水花的两个一次性粒子系统(蓝图里可换)。只记路径，BeginPlay再加载(见头文件)；/Game/Asset整个目录总会被cook(DefaultGame.ini)。
	wakeFoamSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Asset/Effects/Vehicle/NS_BoatFoam.NS_BoatFoam")));
	wakeSpraySystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Asset/Effects/Vehicle/NS_BoatSpray.NS_BoatSpray")));
}

void ABoatElement::BeginPlay()
{
	Super::BeginPlay();

	BuildAutoPoints();
	if (carMesh) UE_LOG(LogTemp, Log, TEXT("Boat mass: %s = %.0f kg (displacementMassKg=%.0f, 0=取当前质量)"), *GetName(), carMesh->GetMass(), displacementMassKg);

	loadedWakeFoam = wakeFoamSystem.IsNull() ? nullptr : wakeFoamSystem.LoadSynchronous();
	loadedWakeSpray = wakeSpraySystem.IsNull() ? nullptr : wakeSpraySystem.LoadSynchronous();

	// Chaos轮式载具对船没用(没有轮子)，关掉它的Tick省掉每帧开销。
	if (vehicleMovement) vehicleMovement->SetComponentTickEnabled(false);
}

void ABoatElement::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	throttleCmd = 0.f;
	steerCmd = 0.f;
}

void ABoatElement::UnPossessed()
{
	// 没人开了就松油门、回舵；浮力和阻尼照常(Tick里无论有没有人开都算)，船停在水上不会飘走也不会沉。
	throttleCmd = 0.f;
	steerCmd = 0.f;
	Super::UnPossessed();
}

void ABoatElement::ControlMove_Implementation(FVector2D axis)
{
	throttleCmd = axis.Y; // W(Y>0)=前进，S(Y<0)=后退
	steerCmd = axis.X;    // D(X>0)=右转
	// 松开时基类会再发一次(0,0)，油门和舵一起归零。
}

void ABoatElement::BuildAutoPoints()
{
	activeFloatPoints = floatPoints;
	activeThrustPoint = thrustPoint;
	if (!activeFloatPoints.IsEmpty() && bCustomThrustPoint) return;

	// 自动点：骨骼网格包围盒(网格局部空间)的船底。船头+X。
	FVector origin = FVector::ZeroVector;
	FVector extent = FVector(1200.f, 350.f, 200.f); // 取不到网格时的兜底(约25m x 7m)
	if (carMesh && carMesh->GetSkeletalMeshAsset()) {
		const FBoxSphereBounds bounds = carMesh->GetSkeletalMeshAsset()->GetBounds();
		origin = bounds.Origin;
		extent = bounds.BoxExtent;
	}
	const float keelZ = origin.Z - extent.Z;
	if (activeFloatPoints.IsEmpty()) {
		activeFloatPoints = {
			FVector(origin.X + extent.X * 0.8f, origin.Y, keelZ),
			FVector(origin.X - extent.X * 0.8f, origin.Y, keelZ),
			FVector(origin.X + extent.X * 0.4f, origin.Y + extent.Y * 0.7f, keelZ),
			FVector(origin.X + extent.X * 0.4f, origin.Y - extent.Y * 0.7f, keelZ),
			FVector(origin.X - extent.X * 0.4f, origin.Y + extent.Y * 0.7f, keelZ),
			FVector(origin.X - extent.X * 0.4f, origin.Y - extent.Y * 0.7f, keelZ),
		};
	}
	if (!bCustomThrustPoint) activeThrustPoint = FVector(origin.X - extent.X * 0.8f, origin.Y, keelZ);
}

bool ABoatElement::SamplePoint(const FVector& world, double time, float& outDepth, float& outSurfaceZ)
{
	float surfaceZ = 0.f, bedZ = 0.f;
	if (!ForeverWater::QuerySurface(GetCoreMap(), world, time, surfaceZ, bedZ)) return false;
	outSurfaceZ = surfaceZ;
	outDepth = surfaceZ - world.Z;
	return true;
}

void ABoatElement::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime); // 把位置写回Core，见AVehicleElement::Tick
	CORE_GUARD_BEGIN("ABoatElement::Tick")

	if (!carMesh) return;

	// IsSimulatingPhysics()对骨骼网格按根骨查body，物理资产配置不同时可能误判，用IsAnySimulatingPhysics()。
	if (!carMesh->IsAnySimulatingPhysics()) {
		if (IsPlayerControlled() && !bWarnedNotSimulating) {
			bWarnedNotSimulating = true;
			UE_LOG(LogTemp, Warning, TEXT("ABoatElement: carMesh没有在模拟物理，浮力/驾驶不生效。检查物理资产的Root body是否Simulated。"));
		}
		return;
	}
	const float mass = carMesh->GetMass();
	if (mass <= 0.f || activeFloatPoints.IsEmpty()) return;

	const double time = GetWorld()->GetTimeSeconds();
	const FTransform transform = carMesh->GetComponentTransform();
	const FVector forward = transform.GetUnitAxis(EAxis::X);
	const FVector right = transform.GetUnitAxis(EAxis::Y);
	const FVector up = transform.GetUnitAxis(EAxis::Z);
	const FVector velocity = carMesh->GetPhysicsLinearVelocity();
	const float gravity = FMath::Abs(GetWorld()->GetGravityZ());
	const float pointCount = static_cast<float>(activeFloatPoints.Num());
	const float safeDraft = FMath::Max(draft, 1.f);
	const float displacement = displacementMassKg > 0.f ? displacementMassKg : mass;

	// ---- 浮力：每个浮点各算一份向上的力，点之间的差产生俯仰/横滚恢复力矩 ----
	// 加速度 = g*沉入比/N - 阻尼*垂直速度/N：N个点都沉入draft时合力刚好等于重力(平衡吃水)，
	// 阻尼项让船落水后不会无限弹；水不会往下拉船，所以每点加速度不为负。
	float wetness = 0.f; // 平均入水程度[0,1]，给阻力/转向缩放(船整个出水就没有水的作用)
	for (const FVector& localPoint : activeFloatPoints) {
		const FVector world = transform.TransformPosition(localPoint);
		float depth = 0.f, surfaceZ = 0.f;
		if (!SamplePoint(world, time, depth, surfaceZ) || depth <= 0.f) continue;

		wetness += FMath::Clamp(depth / safeDraft, 0.f, 1.f);
		const float ratio = FMath::Clamp(depth / safeDraft, 0.f, maxSubmergeRatio);
		const float verticalSpeed = carMesh->GetPhysicsLinearVelocityAtPoint(world).Z;
		// 浮力(弹簧)按排水量算：只跟沉入深度有关，和船的质量无关；阻尼项是加速度制(乘船的质量)。
		const float force = FMath::Max(0.f, (displacement * gravity * ratio - mass * floatDamping * verticalSpeed) / pointCount);
		carMesh->AddForceAtLocation(FVector(0.f, 0.f, force), world);
	}
	wetness /= pointCount;

	// ---- 推进：只有螺旋桨(推力点)在水里才有推力 ----
	const FVector thrustWorld = transform.TransformPosition(activeThrustPoint);
	float propellerWet = 0.f;
	{
		float depth = 0.f, surfaceZ = 0.f;
		if (SamplePoint(thrustWorld, time, depth, surfaceZ)) propellerWet = FMath::Clamp(depth / safeDraft, 0.f, 1.f);
	}

	const FVector worldUp(0.f, 0.f, 1.f);
	// 船身倾斜角(船体"上"和世界上的夹角)：下面推力的上抬分量、稳定力矩都要用。
	const float tiltRadians = FMath::Acos(FMath::Clamp(FVector::DotProduct(up, worldUp), -1.f, 1.f));

	if (throttleCmd != 0.f && propellerWet > 0.f) {
		const float thrust = mass * maxThrustAccel * propellerWet * (throttleCmd > 0.f ? throttleCmd : throttleCmd * reverseThrustScale);
		// 水平分量：作用点沿船体上下方向的力臂只保留thrustLeverRatio(0=作用在重心高度，完全不产生俯仰；1=真的在船底，
		// 力臂约等于重心离船底的高度，大船会被推得"竖起来")。船尾位置(前后/左右)保持不变。
		const FVector centerOfMass = carMesh->GetCenterOfMass();
		const FVector leverArm = thrustWorld - centerOfMass;
		const FVector thrustApplyPoint = thrustWorld - up * (FVector::DotProduct(leverArm, up) * (1.f - thrustLeverRatio));
		carMesh->AddForceAtLocation(forward * thrust, thrustApplyPoint);
		// 向上分量：沿世界上方向(不跟船体倾斜走，否则船头一抬它就变成往后推，越抬越翻)，作用在重心(不产生俯仰)，
		// 船体倾斜越大越弱，超过maxLiftTilt就没有。托起后浮点出水、螺旋桨出水推力变小，落回水里再托起——快艇一跳一跳。
		if (throttleCmd > 0.f) {
			const float tiltFade = FMath::Clamp(1.f - FMath::RadiansToDegrees(tiltRadians) / FMath::Max(maxLiftTilt, 1.f), 0.f, 1.f);
			carMesh->AddForce(worldUp * (thrust * thrustUpRatio * tiltFade));
		}
	}

	// ---- 阻力：纵向小、横向大，按入水程度缩放 ----
	const float forwardSpeed = FVector::DotProduct(velocity, forward);
	const float lateralSpeed = FVector::DotProduct(velocity, right);
	if (wetness > 0.f) {
		const float forwardDecel = forwardDrag * forwardSpeed + forwardDragQuad * FMath::Abs(forwardSpeed) * forwardSpeed;
		const float lateralDecel = lateralDrag * lateralSpeed + lateralDragQuad * FMath::Abs(lateralSpeed) * lateralSpeed;
		carMesh->AddForce((-forward * forwardDecel - right * lateralDecel) * (mass * wetness));
	}

	// ---- 转向：目标转向角速度正比于沿船头方向的速度(停着=0；倒车方向反过来) ----
	const FVector angularVelocity = carMesh->GetPhysicsAngularVelocityInRadians();
	FVector angularAccel = FVector::ZeroVector;
	if (wetness > 0.f) {
		// UE里绕+Z的角速度=向右转(偏航角增大)。
		const float speedFactor = FMath::Clamp(forwardSpeed / FMath::Max(steerFullSpeed, 1.f), -1.f, 1.f);
		const float targetYawRate = FMath::DegreesToRadians(maxYawRate) * steerCmd * speedFactor;
		angularAccel.Z = (targetYawRate - angularVelocity.Z) * yawResponse * wetness;
	}
	{
		// 防翻船：船体"上"向世界上方向回正的角加速度(叉积幅值=sin倾斜角)，加上俯仰/横滚阻尼(船体局部X/Y轴)。
		// 浮力靠船底几个浮点出水就失效，船头一抬、一跳起来就没有恢复力了，所以这里不完全随入水程度缩放(空中也保留一部分)。
		const float stability = FMath::Max(wetness, 0.3f);
		angularAccel += FVector::CrossProduct(up, worldUp) * (uprightAccel * stability);
		const FVector localAngular = transform.InverseTransformVectorNoScale(angularVelocity);
		const FVector localDamping(-localAngular.X * rollPitchDamping, -localAngular.Y * rollPitchDamping, 0.f);
		angularAccel += transform.TransformVectorNoScale(localDamping) * stability;
	}
	carMesh->AddTorqueInRadians(angularAccel, NAME_None, true);

	UpdateWake(DeltaTime, transform, velocity, time, propellerWet);
	UpdateHud(velocity.Size());
	CORE_GUARD_END
}

void ABoatElement::UpdateWake(float deltaTime, const FTransform& transform, const FVector& velocity, double time, float propellerWet)
{
	// 每开过wakeXxxSpacing就在船尾水面放一团一次性的水花。放下后不跟船走：轻量发射器的粒子只能跟着自己的组件，
	// 一个挂在船上的组件拖不出尾迹，所以一团一个组件、留在原地(引擎的组件池回收，自己放完自己释放)。
	// 朝向只取船的偏航：两个系统的喷射方向在资产里是"往船尾后上方"。
	const float speed = velocity.Size();
	const FVector sourceWorld = transform.TransformPosition(activeThrustPoint + wakeOffset);
	float depth = 0.f, surfaceZ = 0.f;
	const bool bOnWater = propellerWet > 0.f && SamplePoint(sourceWorld, time, depth, surfaceZ);
	const FRotator heading(0.f, transform.Rotator().Yaw, 0.f);
	const FVector right = transform.GetUnitAxis(EAxis::Y);
	const float travelled = speed * deltaTime;
	auto emit = [&](UNiagaraSystem* system, float minSpeed, float spacing, float& distance) {
		if (!system || !bOnWater || speed <= minSpeed) {
			distance = 0.f;
			return;
		}
		distance += travelled;
		// 一帧最多放3团：卡顿的一帧不至于一下子冒出一大串。
		for (int32 count = 0; distance >= FMath::Max(spacing, 10.f) && count < 3; count++) {
			distance -= FMath::Max(spacing, 10.f);
			const FVector location(sourceWorld.X, sourceWorld.Y, surfaceZ);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, system, location + right * FMath::FRandRange(-wakeSpread, wakeSpread),
				heading, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
		}
		distance = FMath::Min(distance, FMath::Max(spacing, 10.f));
	};
	emit(loadedWakeFoam, wakeMinSpeed, wakeFoamSpacing, wakeFoamDistance);
	emit(loadedWakeSpray, wakeSpraySpeed, wakeSpraySpacing, wakeSprayDistance);
}

void ABoatElement::UpdateHud(float speedCmPerSec)
{
	if (!GEngine || !IsPlayerControlled()) return;

	GEngine->AddOnScreenDebugMessage(kBoatHudKey, 0.1f, FColor::White,
		FString::Printf(TEXT("速度 %.0f km/h"), speedCmPerSec * kBoatCmPerSecToKmh));
}
