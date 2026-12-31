#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ForeverGlassBurstEffect.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

// 窗被打碎时飞溅的碎片(纯视觉，一次性)。设计见ForeverGlassBurstEffect.md。
// 和窗的模型无关：只知道窗洞的位置、朝向和宽高，碎片用主程序自带的一片默认网格，Tick里自己算抛物线，不开物理。
UCLASS()
class FOREVER_API AForeverGlassBurstEffect : public AActor
{
	GENERATED_BODY()

public:
	AForeverGlassBurstEffect();

	// frame：窗洞底边中点、朝向同窗(X沿墙、Z朝上)；size=洞宽、洞高(cm)；outward=室外方向；direction=冲击来的方向(零=没有，碎片往下掉)。
	// groundOutside/groundInside：窗外、窗内的地面高度(世界Z)，碎片落到那里就停住。shardScale=碎片整体放大多少倍。
	static AForeverGlassBurstEffect* Spawn(UWorld* world, UStaticMesh* shardMesh, const FTransform& frame, const FVector2D& size, const FVector& outward,
		const FVector& direction, int32 count, float groundOutside, float groundInside, float shardScale = 1.f);

	virtual void Tick(float DeltaTime) override;

	// 碎片留多久(秒)，最后fadeSeconds秒缩小到没有。
	UPROPERTY(EditAnywhere, Category = "Glass")
	float duration = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Glass")
	float fadeSeconds = 0.5f;

private:
	struct FShard {
		FVector location, velocity, spinAxis;
		FQuat rotation;
		float spinSpeed = 0.f; // 弧度/秒
		float scale = 1.f;
		float ground = 0.f;
		bool landed = false;
	};

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> shards;

	TArray<FShard> pieces;
	TArray<FTransform> transforms;
	float age = 0.f;
};
