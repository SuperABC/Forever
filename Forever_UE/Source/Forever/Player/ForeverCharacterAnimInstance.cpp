#include "Player/ForeverCharacterAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"

void FForeverCharacterAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UForeverCharacterAnimInstance* Instance = Cast<UForeverCharacterAnimInstance>(InAnimInstance)) {
		LegAdduction = Instance->legAdduction;
	}
}

bool FForeverCharacterAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	// 先让动画图照常算(含脚部IK)，再在结果上修正；返回true表示姿势已经由这里出了。
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (FMath::IsNearlyZero(LegAdduction)) return true;

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Find = [&Bones](const FName& Name) {
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};
	static const FName kThighs[2] = { TEXT("thigh_l"), TEXT("thigh_r") };
	static const FName kFeet[2] = { TEXT("foot_l"), TEXT("foot_r") };

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	bool bChanged = false;
	for (int32 Side = 0; Side < 2; Side++) {
		const FCompactPoseBoneIndex Thigh = Find(kThighs[Side]);
		const FCompactPoseBoneIndex Foot = Find(kFeet[Side]);
		if (!Thigh.IsValid() || !Foot.IsValid()) continue;
		FTransform ThighTransform = Pose.GetComponentSpaceTransform(Thigh);
		// 网格空间里人朝+Y：绕Y轴转就是在正面看的平面里摆腿。转的方向按这条腿在身体哪一侧定(往下的方向要偏向中线)。
		FQuat Turn(FVector::YAxisVector, FMath::DegreesToRadians(LegAdduction));
		const float SideSign = FMath::Sign(ThighTransform.GetLocation().X);
		if (Turn.RotateVector(-FVector::ZAxisVector).X * SideSign > 0.f) Turn = Turn.Inverse();
		ThighTransform.SetRotation(Turn * ThighTransform.GetRotation());
		Pose.SetComponentSpaceTransform(Thigh, ThighTransform);
		// 小腿跟着大腿走(还没算过的子骨骼按新的父变换算)；脚掌转回原来的朝向，脚底仍然贴地。
		FTransform FootTransform = Pose.GetComponentSpaceTransform(Foot);
		FootTransform.SetRotation(Turn.Inverse() * FootTransform.GetRotation());
		Pose.SetComponentSpaceTransform(Foot, FootTransform);
		bChanged = true;
	}
	if (bChanged) FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
	return true;
}
