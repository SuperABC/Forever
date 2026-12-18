#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/BoneReference.h"
#include "Element/DoorAnimInstance.h"

#include "DoorNativeAnimInstance.generated.h"

// 按骨骼名驱动的一根门扇骨。
struct FDoorLeafPose
{
	FBoneReference BoneReference;
	bool bLift = false;      // true=上掀门板(绕宽度方向的轴翻到水平)，false=平开门扇(绕竖轴转)
	float HingeSign = 1.f;   // 平开：合页在门洞的-X侧是+1(门扇往+X伸)，在+X侧是-1
};

// 重写FAnimInstanceProxy::Evaluate()，不用动画蓝图节点图：按骨骼名直接算门扇姿势，见DoorNativeAnimInstance.md。
USTRUCT()
struct FOREVER_API FDoorNativeAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FDoorNativeAnimInstanceProxy() : FAnimInstanceProxy() {}
	FDoorNativeAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	TArray<FDoorLeafPose> Leaves;
	bool bResolved = false;
	float OpenProgress = 0.f;   // PreUpdate(游戏线程)从动画实例拷过来，Evaluate读
	float OpenSide = 1.f;
	float MaxAngle = 90.f;
};

// 不需要动画蓝图的门动画：DoorSpec::animClass 写 "/Script/Forever.DoorNativeAnimInstance"。
// 骨骼名以 leaf 开头的是平开门扇(单开一根 leaf，双开 leaf_l、leaf_r)，名叫 panel 的是上掀门板。
UCLASS(transient)
class FOREVER_API UDoorNativeAnimInstance : public UDoorAnimInstance
{
	GENERATED_BODY()

public:
	// 全开时转多少度。
	UPROPERTY(EditDefaultsOnly, Category = "Door")
	float MaxAngle = 90.f;

private:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return &AnimInstanceProxy; }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override {}

	FDoorNativeAnimInstanceProxy AnimInstanceProxy;
};
