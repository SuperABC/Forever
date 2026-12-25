#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"

#include "VehicleWheelRear.generated.h"

// 后轮配置——参与手刹和驱动，不参与转向。AxleType为Undefined时必须显式设bAffectedByEngine=true
// 才会响应油门；前轮保持false，由DifferentialSetup默认的RearWheelDrive分配。
UCLASS()
class FOREVER_API UVehicleWheelRear : public UChaosVehicleWheel
{
	GENERATED_BODY()

public:
	UVehicleWheelRear();
};
