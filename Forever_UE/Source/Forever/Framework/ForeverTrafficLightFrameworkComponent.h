#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverTrafficLightFrameworkComponent.generated.h"

class ATrafficLightElement;
class JunctionTraffic;
class Map;

// 红绿灯：有信号的路口(多于两条路，分组在Core JunctionTraffic里)登记成一条，Tick里按玩家水平距离生成/销毁
// 这个路口的ATrafficLightElement，同时激活/关掉它的信号(只有生成出来的路口有红绿灯，没生成的当作没有)，
// 每帧把当前信号推给灯。设计见ForeverTrafficLightFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverTrafficLightFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverTrafficLightFrameworkComponent();
	virtual void TickComponent(float deltaTime, ELevelTick tickType, FActorComponentTickFunction* thisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;

	// 流式距离(地图单位，1=10米，水平距离)：玩家到路口中心小于spawn就生成灯并激活信号，大于despawn就销毁并关掉。
	// 没有数量上限和每帧上限。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrafficLight|Streaming")
	float trafficLightSpawnDistance = 16.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrafficLight|Streaming")
	float trafficLightDespawnDistance = 32.f;

	// 灯罩发光的曝光补偿：亮度倍数 = 2^((当前曝光EV - 白天参考EV) × 这个值)，和识别名牌同一个换算。
	// 1 = 屏幕上亮度昼夜一样(白天调好的亮度夜里不变，光晕大小也不变)；小于1夜里相对更亮，0 = 不补偿(夜里光球)。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrafficLight|Lamp")
	float lampExposureCompensation = 1.f;

private:
	struct FJunctionEntry
	{
		int32 junctionId = -1;
		FVector2D center = FVector2D::ZeroVector; // UE世界坐标
		TArray<FTransform> transforms;            // 每个灯的世界变换
		TArray<int32> approaches;                 // 每个灯显示哪条路的信号
		TWeakObjectPtr<ATrafficLightElement> element;
	};

	// 按Map的路口和JunctionTraffic的信号分组算出每个路口的灯位。
	void RegisterJunctions(const Map& map, const JunctionTraffic& traffic);
	void DestroyAll(JunctionTraffic* traffic);

	TArray<FJunctionEntry> entries;
	// 登记时用的路口通行表：交通组件换地图时会重建它(GenerateVehicles)，变了就重新登记。只用来比较，不解引用。
	const JunctionTraffic* registeredFor = nullptr;
	// 当前推给灯的亮度倍数：和新算出的差超过几个百分点才更新，免得黄昏每帧重写所有灯罩。
	float brightnessScale = 1.f;
};
