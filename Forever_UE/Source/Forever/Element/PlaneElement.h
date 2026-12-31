#pragma once

#include "CoreMinimal.h"
#include "Element/VehicleElement.h"

#include "PlaneElement.generated.h"

// 可驾驶飞机：停在机场停机位里、玩家可以上去开的那架(线路上的飞机也用同一个蓝图，远处是运动学的，见ForeverTrafficFrameworkComponent.md)。
// 继承AVehicleElement复用Chaos轮子/骨骼网格/选项/上下机链路，飞行力学每帧手写，详见PlaneElement.md。
// 操控：滚轮=动力(-50~100)，W机头向下，S机头抬升，A/D地面转向+空中滚转，鼠标环视，C自由环视，Q下机，Space手刹。
UCLASS(Blueprintable)
class FOREVER_API APlaneElement : public AVehicleElement
{
	GENERATED_BODY()

public:
	APlaneElement();

	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;

	float GetPower() const { return power; }

	// 螺旋桨当前旋转角(度，0~360)，通过GetSpinningBone交给UVehicleWheelAnimInstance每帧作用到螺旋桨骨骼上
	// (和车轮同一个纯C++动画实例，不需要动画蓝图)。动力为0时转速逐渐降到0，角度停住。
	UPROPERTY(BlueprintReadOnly, Category = "Plane|Propeller")
	float propellerAngle = 0.f;

	// 螺旋桨就是本类"一直转的骨骼"：骨骼名、旋转轴、当前角度。
	virtual bool GetSpinningBone(FName& outBoneName, FVector& outAxis, float& outAngleDegrees) const override;

protected:
	virtual void Tick(float DeltaTime) override;

	// 按键由AVehicleElement统一注册，这里只重写用到的操控事件(见VehicleElement.md"统一操控")：
	// WASD=俯仰/滚转(地面上A/D同时转轮子)，鼠标=环视(镜头跟机身，不用控制器旋转)，滚轮=增减动力，空格=刹车并把动力归零，C=自由环视。
	virtual void ControlMove_Implementation(FVector2D axis) override;
	virtual void ControlLook_Implementation(FVector2D axis) override;
	virtual void ControlWheel_Implementation(float direction) override;
	virtual void ControlBrake_Implementation(bool bPressed) override;
	virtual void ControlFreeLook_Implementation(bool bPressed) override;
	// 第一视角的环视用同一套lookYaw/lookPitch(不用控制器旋转)，无操作时一样慢慢回正。
	virtual FRotator GetFirstPersonLook() const override { return FRotator(lookPitch, lookYaw, 0.f); }

	// ---- 流式销毁 ----
	// 飞机没人开也会继续滑翔，所以光是离得远还不收回：还要已经降到streamOutMaxHeight以下，或者几乎停住了(比如停在楼顶)。
	virtual bool ShouldStreamOut_Implementation(FVector cameraLocation) const override;
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle|Streaming")
	float streamOutMaxHeight = 1000.f; // 世界坐标Z(UE单位)，不是离地高度
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle|Streaming")
	float streamOutMaxSpeed = 100.f;   // UE单位/秒

	// ---- 飞行系数(蓝图Details里调，加速度单位是cm/s²，速度cm/s，角加速度rad/s²) ----

	// 满动力(100)时机头方向的推力加速度(重力约980)：推重比小于1，所以垂直向上爬会越爬越慢，撑不住就失速。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float maxThrustAccel = 800.f;

	// 满动力时的极速(cm/s)，阻力系数由它和maxThrustAccel反推：阻力=k*|v|*v，k=maxThrustAccel/topSpeed²。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float topSpeed = 8300.f;

	// 基础升力刚好等于重力的速度(cm/s)：升力沿机体"上"方向、大小正比于机头方向速度的平方，但基础升力最多等于重力。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float stallSpeed = 4500.f;

	// 迎角升力增益：机头高于气流(迎角>0)时额外的升力，单位是"重力加速度的倍数/弧度(满stallSpeed时)"。
	// 平飞配平靠基础升力(最多等于重力)，拉杆产生迎角后才有多余升力把航迹拉起来，所以松手不会越飞越抬头。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float aoaLiftGain = 4.f;

	// 失速低头角加速度(rad/s²)：空中前向速度低于stallSpeed时，机头被重力往下压，越慢越强，
	// 垂直上爬速度耗尽后会自己翻下来。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float stallPitchAccel = 1.5f;

	// 升力加速度上限(cm/s²)，防止高速时升力无限增长。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float maxLiftAccel = 3000.f;

	// 速度方向向机头对齐的速率(1/s)，空中才起作用。越大飞机越"贴着机头飞"，越像街机；越小越飘。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float alignRate = 0.8f;

	// 机头朝速度方向转的风标角加速度(rad/s²)，空中才起作用，让倾斜转弯时机头跟着转向。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Flight")
	float weathervaneAccel = 1.0f;


	// ---- 螺旋桨 ----

	// 螺旋桨骨骼名，以及绕骨骼自己哪根局部轴转(骨骼局部坐标；转歪了就在蓝图里改成(0,1,0)或(0,0,1))。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Propeller")
	FName propellerBoneName = TEXT("Propeller");
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Propeller")
	FVector propellerAxis = FVector(1.f, 0.f, 0.f);

	// 满动力(|power|=100)时的转速(度/秒)；转速正比于|power|，反推时也往同方向转。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Propeller")
	float propellerMaxSpeed = 2400.f;

	// 转速向目标转速靠拢的速率(度/秒²)：加动力时慢慢转起来，收油门后慢慢停下，不会瞬间变速。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Propeller")
	float propellerAccel = 1200.f;

	// ---- 线路上(IsFollowingRoute，位置由Core决定)的表现，2026-12-21 ----
	// 螺旋桨：目标转速 = propellerMaxSpeed × min(画面速度/topSpeed, 1)，停站时慢慢停。
	// 倾斜：按协调转弯 atan(速度×转弯角速度/重力) 求滚转角(速度、角速度由相邻两次摆放的位置/朝向算，按真实秒)，
	// 限在±routeMaxBank度，离地低于routeBankGroundHeight(cm)时按高度比例减小(跑道上滑行转弯不歪)，再平滑。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Route")
	float routeMaxBank = 30.f;
	// 滚转角向目标靠拢的速率(FInterpTo的速度，1/s)。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Route")
	float routeBankInterpSpeed = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Route")
	float routeBankGroundHeight = 2000.f;

	// ---- 操控 ----

	// 俯仰/滚转最大角加速度(rad/s²)。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float pitchAccel = 0.6f;
	// 压杆(机头向下)相对拉杆(机头抬升)的力度比例，<1表示低头比抬头弱。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float pitchDownScale = 0.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float rollAccel = 3.0f;

	// 机体三个轴的角速度阻尼(1/s)——稳定后的最大角速度≈角加速度/阻尼，松手后也靠它停下旋转。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float pitchDamping = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float rollDamping = 2.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float yawDamping = 1.5f;

	// 舵面权限随空速线性增长，到这个速度(cm/s)满权限；低于它按比例减弱(低速几乎打不动舵)。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float controlSpeed = 2500.f;

	// 动力下限(%)：负值=反推，用来减速和倒车。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float minPower = -50.f;

	// 视角无操作多少秒后开始回正，以及回正速度(1/s，越小越慢)。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float recenterDelay = 10.f;
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float recenterSpeed = 0.3f;

	// 滚轮每格增减的动力。
	UPROPERTY(EditDefaultsOnly, Category = "Plane|Control")
	float powerStep = 5.f;

private:
	// 有没有轮子着地。没配好轮子(蓝图还没设)时当作在空中。
	bool IsAirborne() const;

	// 左上角HUD：动力/速度/高度，和游戏时钟同一个AddOnScreenDebugMessage做法。
	void UpdateHud(float speedCmPerSec);

	// 当前动力(minPower~100)，滚轮改，下机/无人时清零。
	float power = 0.f;

	// 螺旋桨当前转速(度/秒)。
	float propellerSpeed = 0.f;

	// 线路上：按相邻两次摆放估的画面速度(cm/真实秒)、转弯角速度(度/真实秒)，当前滚转角(度)。
	void UpdateRouteMotion(float DeltaTime);
	float routeSpeed = 0.f;
	float routeYawRate = 0.f;
	float routeBank = 0.f;
	FVector routeLastLocation = FVector::ZeroVector;
	float routeLastYaw = 0.f;
	float routeSampleTime = 0.f;
	bool bRouteHasLast = false;

	// 输入：pitchCmd>0=机头抬升(S)，rollCmd>0=向右滚转(D)。
	float pitchCmd = 0.f;
	float rollCmd = 0.f;

	// 鼠标环视相对追尾视角的偏移(度)，一段时间不动会缓慢回正。
	float lookYaw = 0.f;
	float lookPitch = 0.f;
	bool bLookedThisFrame = false;
	// 距离上次环视操作(鼠标/按住C)过了多少秒。
	float lookIdleTime = 0.f;

	// 按住C=自由环视：视角不自动回正。
	bool bFreeLook = false;

	// 物理没模拟的警告只打一次。
	bool bWarnedNotSimulating = false;
};
