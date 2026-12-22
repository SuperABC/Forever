#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"

#include "ForeverCharacterAnimInstance.generated.h"

// 人物动画蓝图(ABP_Unarmed)的C++父类：动画图算完姿势以后，在这里对骨骼再做一点统一的修正。
// 现在只有一项：两条腿往中间收(legAdduction)。见ForeverCharacterAnimInstance.md。
USTRUCT()
struct FOREVER_API FForeverCharacterAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FForeverCharacterAnimInstanceProxy() : FAnimInstanceProxy() {}
	FForeverCharacterAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	float LegAdduction = 0.f;   // PreUpdate(游戏线程)从动画实例拷过来，Evaluate_WithRoot(工作线程)读
};

UCLASS()
class FOREVER_API UForeverCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// 两条腿各往身体中线收多少度(绕髋关节、在正面看的平面里转，脚掌转回来保持贴地)。0=不修正。
	// Mannequin的走路、待机动画两脚分得比较开，这里统一收窄；每度大约让一只脚往里挪1.5厘米。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Legs")
	float legAdduction = 4.f;

private:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return &AnimInstanceProxy; }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override {}

	FForeverCharacterAnimInstanceProxy AnimInstanceProxy;
};
