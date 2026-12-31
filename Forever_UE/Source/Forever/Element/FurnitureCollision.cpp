#include "Element/FurnitureCollision.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

void FurnitureCollision::Apply(UStaticMeshComponent* component) {
	if (!component || !component->GetStaticMesh()) return;
	const UBodySetup* bodySetup = component->GetStaticMesh()->GetBodySetup();
	if (bodySetup && bodySetup->AggGeom.GetElementCount() > 0) ApplyBlockingResponse(component);
	else component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void FurnitureCollision::ApplyBlockingResponse(UPrimitiveComponent* component) {
	if (!component) return;
	// 只挡人/物理物体/射线/相机(玩家和市民是Pawn通道；本项目Pawn预设不理会Visibility，武器射线用ECC_Pawn)，其余全忽略。
	component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	component->SetCollisionObjectType(ECC_WorldStatic);
	component->SetCollisionResponseToAllChannels(ECR_Ignore);
	component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	component->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	// 必须Block ECC_Visibility：Mannequin的脚部IK控制绑定(CR_Mannequin_FootIK)用Visibility球形射线找地面，
	// 盒子若忽略它，玩家站上盒顶时射线穿过盒子打到地板，IK把脚和骨盆往下拉到地板——胶囊在盒顶、小白人却插在家具里。
	component->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// 必须Block ECC_Camera：弹簧臂的探测通道默认是ECC_Camera，忽略它相机就会穿进家具。
	component->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
}
