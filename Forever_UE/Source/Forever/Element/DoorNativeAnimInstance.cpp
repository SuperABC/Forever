#include "Element/DoorNativeAnimInstance.h"

#include "Animation/AnimNodeBase.h"


void FDoorNativeAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UDoorNativeAnimInstance* Door = Cast<UDoorNativeAnimInstance>(InAnimInstance)) {
		OpenProgress = Door->OpenProgress;
		OpenSide = Door->OpenSide;
		MaxAngle = Door->MaxAngle;
	}
}

bool FDoorNativeAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	if (!bResolved) {
		// 按名字在骨架里找门扇骨。合页在哪一侧看骨骼在门洞里的X坐标(骨骼都直接挂在root下，参考姿势的平移就是位置)。
		bResolved = true;
		const FReferenceSkeleton& RefSkeleton = BoneContainer.GetReferenceSkeleton();
		for (int32 i = 0; i < RefSkeleton.GetNum(); i++) {
			const FString Name = RefSkeleton.GetBoneName(i).ToString();
			const bool bLift = Name.Equals(TEXT("panel"), ESearchCase::IgnoreCase);
			if (!bLift && !Name.StartsWith(TEXT("leaf"), ESearchCase::IgnoreCase)) continue;
			FDoorLeafPose& Leaf = Leaves.AddDefaulted_GetRef();
			Leaf.BoneReference.BoneName = RefSkeleton.GetBoneName(i);
			Leaf.BoneReference.Initialize(BoneContainer);
			Leaf.bLift = bLift;
			Leaf.HingeSign = RefSkeleton.GetRefBonePose()[i].GetTranslation().X <= 0.f ? 1.f : -1.f;
		}
	}
	// 缓入缓出。
	const float Alpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(OpenProgress, 0.f, 1.f));
	if (Alpha <= 0.f) return true;
	const float Side = OpenSide >= 0.f ? 1.f : -1.f;
	for (const FDoorLeafPose& Leaf : Leaves) {
		if (!Leaf.BoneReference.IsValidToEvaluate(BoneContainer)) continue;
		// 门扇离开转轴伸出去的方向：平开是沿±X，上掀是从顶边往下。转完以后这个方向的Y分量要和OpenSide同号
		// (往远离来人的那一侧开)，转角的正负由此决定，不依赖坐标系的手性约定。
		const FVector Axis = Leaf.bLift ? FVector::XAxisVector : FVector::ZAxisVector;
		const FVector Reach = Leaf.bLift ? FVector(0.f, 0.f, -1.f) : FVector(Leaf.HingeSign, 0.f, 0.f);
		float Angle = FMath::DegreesToRadians(MaxAngle);
		if (FQuat(Axis, Angle).RotateVector(Reach).Y * Side < 0.f) Angle = -Angle;
		FTransform& BoneTransform = Output.Pose[Leaf.BoneReference.GetCompactPoseIndex(BoneContainer)];
		BoneTransform.SetRotation(BoneTransform.GetRotation() * FQuat(Axis, Angle * Alpha));
	}
	return true;
}
