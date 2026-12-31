#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"

#include "VehicleWheelFront.generated.h"

// 前轮配置——参与转向，不参与手刹。bAffectedByEngine显式写false(默认也是false；Chaos在轮轴类型Undefined时
// 直接按它决定引擎是否驱动轮子，不看差速器)。后轮才是驱动轮，见VehicleWheelFront.md。
UCLASS()
class FOREVER_API UVehicleWheelFront : public UChaosVehicleWheel
{
	GENERATED_BODY()

public:
	UVehicleWheelFront();
};
