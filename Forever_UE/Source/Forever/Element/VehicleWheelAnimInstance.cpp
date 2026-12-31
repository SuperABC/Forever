#include "Element/VehicleWheelAnimInstance.h"

#include "ChaosWheeledVehicleMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "GameFramework/Actor.h"
#include "Element/VehicleElement.h"

void FVehicleWheelAnimInstanceProxy::SetSpinOwner(const AVehicleElement* InVehicle)
{
	SpinOwner = InVehicle;
}

void FVehicleWheelAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	bHasSpinBone = false;
	if (const AVehicleElement* Vehicle = SpinOwner.Get()) {
		FName Name;
		if (Vehicle->GetSpinningBone(Name, SpinAxis, SpinAngle)) {
			if (SpinBoneName != Name) {
				SpinBoneName = Name;
				bBoneReferencesInitialized = false;
			}
			bHasSpinBone = true;
		}
	}

	// 载具登记的骨骼变换和骨骼链：每帧从载具拷一份(游戏线程)，Evaluate里只读这份拷贝。
	if (const AVehicleElement* Vehicle = SpinOwner.Get()) {
		const TMap<FName, FTransform>& Transforms = Vehicle->GetBoneTransforms();
		if (ExtraBones.Num() != Transforms.Num()) {
			ExtraBones.SetNum(Transforms.Num());
			bBoneReferencesInitialized = false;
		}
		int32 Index = 0;
		for (const TPair<FName, FTransform>& Pair : Transforms) {
			FVehicleExtraBonePose& Extra = ExtraBones[Index++];
			if (Extra.BoneReference.BoneName != Pair.Key) {
				Extra.BoneReference.BoneName = Pair.Key;
				bBoneReferencesInitialized = false;
			}
			Extra.Transform = Pair.Value;
		}
		const TMap<FName, AVehicleElement::FBoneChainPhase>& Chains = Vehicle->GetBoneChains();
		if (BoneChains.Num() != Chains.Num()) BoneChains.SetNum(Chains.Num());
		Index = 0;
		for (const TPair<FName, AVehicleElement::FBoneChainPhase>& Pair : Chains) {
			FVehicleBoneChainPose& Chain = BoneChains[Index++];
			if (Chain.Prefix != Pair.Key) {
				Chain.Prefix = Pair.Key;
				Chain.Bones.Reset();
				Chain.bResolved = false;
			}
			Chain.Alpha = Pair.Value.phase - FMath::FloorToFloat(Pair.Value.phase);
			Chain.Stride = Pair.Value.stride;
		}
	}
	else {
		ExtraBones.Reset();
		BoneChains.Reset();
	}

	const UChaosWheeledVehicleMovementComponent* Component = WheeledVehicleComponent.Get();
	if (!Component) return;

	const int32 NumWheels = Component->WheelSetups.Num();
	if (WheelPoses.Num() != NumWheels) {
		WheelPoses.SetNum(NumWheels);
		bBoneReferencesInitialized = false; // 数量变了，骨骼引用要重新按新的BoneName Initialize
	}

	for (int32 i = 0; i < NumWheels; i++) {
		FVehicleWheelPose& Pose = WheelPoses[i];
		const FName BoneName = Component->WheelSetups[i].BoneName;
		if (Pose.BoneReference.BoneName != BoneName) {
			Pose.BoneReference.BoneName = BoneName;
			bBoneReferencesInitialized = false;
		}
		if (Component->Wheels.IsValidIndex(i) && Component->Wheels[i]) {
			const float RawAngle = Component->Wheels[i]->GetRotationAngle();
			if (Pose.bHasLastRawAngle) {
				const float RawDelta = FMath::FindDeltaAngleDegrees(Pose.LastRawRotationAngle, RawAngle);
				const float MaxDeltaThisTick = MaxWheelSpinDegreesPerSecond * DeltaSeconds;
				Pose.DisplayRotationAngle += FMath::Clamp(RawDelta, -MaxDeltaThisTick, MaxDeltaThisTick);
			} else {
				Pose.DisplayRotationAngle = RawAngle;
				Pose.bHasLastRawAngle = true;
			}
			Pose.LastRawRotationAngle = RawAngle;
			Pose.SteerAngle = Component->Wheels[i]->GetSteerAngle();
		}
	}
}

bool FVehicleWheelAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	// FAnimInstanceProxy::Evaluate()是引擎留给"完全代码驱动、不需要蓝图节点图"场景的正式扩展点。
	Output.ResetToRefPose();

	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	if (!bBoneReferencesInitialized) {
		for (FVehicleWheelPose& Pose : WheelPoses) {
			Pose.BoneReference.Initialize(BoneContainer);
		}
		// 叫SpinBoneName的骨骼，加上所有以"<名字>_"开头的同族骨骼。
		SpinBones.Reset();
		if (!SpinBoneName.IsNone()) {
			const FReferenceSkeleton& RefSkeleton = BoneContainer.GetReferenceSkeleton();
			const FString Exact = SpinBoneName.ToString(), Prefix = Exact + TEXT("_");
			for (int32 i = 0; i < RefSkeleton.GetNum(); i++) {
				const FString BoneName = RefSkeleton.GetBoneName(i).ToString();
				if (!BoneName.Equals(Exact, ESearchCase::IgnoreCase) && !BoneName.StartsWith(Prefix, ESearchCase::IgnoreCase)) continue;
				FBoneReference& Reference = SpinBones.AddDefaulted_GetRef();
				Reference.BoneName = RefSkeleton.GetBoneName(i);
				Reference.Initialize(BoneContainer);
			}
		}
		for (FVehicleExtraBonePose& Extra : ExtraBones) {
			Extra.BoneReference.Initialize(BoneContainer);
		}
		bBoneReferencesInitialized = true;
	}

	// 骨骼链：先于其它骨骼处理(链上的骨骼直接换成两根参考姿势的插值，不是叠加)。
	for (FVehicleBoneChainPose& Chain : BoneChains) {
		if (!Chain.bResolved) {
			// 按前缀在骨架里找骨骼，按名字排序(骨骼名带固定位数的序号，字典序就是顺序)。
			Chain.bResolved = true;
			const FReferenceSkeleton& RefSkeleton = BoneContainer.GetReferenceSkeleton();
			const FString Prefix = Chain.Prefix.ToString();
			TArray<FName> Names;
			for (int32 i = 0; i < RefSkeleton.GetNum(); i++) {
				const FName Name = RefSkeleton.GetBoneName(i);
				if (Name.ToString().StartsWith(Prefix)) Names.Add(Name);
			}
			Names.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
			Chain.Bones.SetNum(Names.Num());
			for (int32 i = 0; i < Names.Num(); i++) {
				Chain.Bones[i].BoneName = Names[i];
				Chain.Bones[i].Initialize(BoneContainer);
			}
		}
		const int32 Count = Chain.Bones.Num();
		if (Count < 2 || Chain.Alpha <= 0.f) continue;
		// 先把整条链的参考姿势取出来，再写：目标骨骼的参考姿势不能被前面的写入改掉。
		TArray<FTransform, TInlineAllocator<128>> RefPoses;
		RefPoses.SetNum(Count);
		bool bValid = true;
		for (int32 i = 0; i < Count && bValid; i++) {
			if (!Chain.Bones[i].IsValidToEvaluate(BoneContainer)) { bValid = false; break; }
			RefPoses[i] = Output.Pose[Chain.Bones[i].GetCompactPoseIndex(BoneContainer)];
		}
		if (!bValid) continue; // 当前LOD里链上有骨骼被裁掉了：整条链保持参考姿势
		for (int32 i = 0; i < Count; i++) {
			FTransform Blended;
			Blended.Blend(RefPoses[i], RefPoses[(i + Chain.Stride) % Count], Chain.Alpha);
			Output.Pose[Chain.Bones[i].GetCompactPoseIndex(BoneContainer)] = Blended;
		}
	}

	// 任意骨骼的叠加变换：在骨骼自己的参考姿势坐标系里先缩放、再旋转(后乘，原因同下面车轮的说明)、再平移。
	for (const FVehicleExtraBonePose& Extra : ExtraBones) {
		if (!Extra.BoneReference.IsValidToEvaluate(BoneContainer)) continue;
		FTransform& BoneTransform = Output.Pose[Extra.BoneReference.GetCompactPoseIndex(BoneContainer)];
		BoneTransform.SetTranslation(BoneTransform.GetTranslation() + BoneTransform.GetRotation().RotateVector(Extra.Transform.GetTranslation()));
		BoneTransform.SetRotation(BoneTransform.GetRotation() * Extra.Transform.GetRotation());
		BoneTransform.SetScale3D(BoneTransform.GetScale3D() * Extra.Transform.GetScale3D());
	}

	for (const FVehicleWheelPose& Pose : WheelPoses) {
		if (!Pose.BoneReference.IsValidToEvaluate(BoneContainer)) continue;

		const FCompactPoseBoneIndex BoneIndex = Pose.BoneReference.GetCompactPoseIndex(BoneContainer);
		FTransform& BoneTransform = Output.Pose[BoneIndex];

		// 必须后乘：滚动/转向是绕轮子自己的轴转，要在骨骼自己的局部坐标系里叠加；预乘会让轮子转得七扭八歪。
		const FQuat RollSteerQuat(FRotator(Pose.DisplayRotationAngle, Pose.SteerAngle, 0.f));
		BoneTransform.SetRotation(BoneTransform.GetRotation() * RollSteerQuat);
	}

	// 一直转的骨骼(螺旋桨之类)：同样后乘，绕骨骼自己的局部轴转(原因同上面车轮的说明)。
	if (bHasSpinBone) {
		const FQuat SpinQuat(SpinAxis.GetSafeNormal(), FMath::DegreesToRadians(SpinAngle));
		for (const FBoneReference& SpinBone : SpinBones) {
			if (!SpinBone.IsValidToEvaluate(BoneContainer)) continue;
			FTransform& BoneTransform = Output.Pose[SpinBone.GetCompactPoseIndex(BoneContainer)];
			BoneTransform.SetRotation(BoneTransform.GetRotation() * SpinQuat);
		}
	}

	return true;
}

void UVehicleWheelAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// owner是AVehicleElement而不是AWheeledVehiclePawn，所以按类型在owner身上找UChaosWheeledVehicleMovementComponent。
	if (AActor* Owner = GetOwningActor()) {
		if (UChaosWheeledVehicleMovementComponent* Component = Owner->FindComponentByClass<UChaosWheeledVehicleMovementComponent>()) {
			SetWheeledVehicleComponent(Component);
		}
	}
	AnimInstanceProxy.SetMaxWheelSpinDegreesPerSecond(MaxWheelSpinDegreesPerSecond);

	// owner是载具就让Proxy每帧问它有没有"一直转的骨骼"；不是载具(比如线路上的运动学车)就没有。
	AnimInstanceProxy.SetSpinOwner(Cast<AVehicleElement>(GetOwningActor()));
}
