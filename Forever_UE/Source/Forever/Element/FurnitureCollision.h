#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;

// 家具的阻挡碰撞，设计见FurnitureCollision.md。
// 碰撞体本身存在家具网格资产里(简单碰撞的若干个Box：床=床头板+床身，沙发=靠背+坐垫+两个扶手……，地毯没有)，
// 由Tools/Internal/Furniture/make_furniture.py和外形一起定、import_furniture.py写进资产；这里只剩碰撞响应的设置。
namespace FurnitureCollision {
	// 家具组件的碰撞设置：WorldStatic，只挡人(Pawn)、物理物体(PhysicsBody)、射线(Visibility)和相机(Camera)，其余忽略。
	void ApplyBlockingResponse(UPrimitiveComponent* component);
}
