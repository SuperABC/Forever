#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ParkedVehicleProxy.generated.h"

class AVehicleElement;
class UBoxComponent;
class USkeletalMesh;
class UStaticMesh;
class UMaterialInterface;
class UStreamFadeComponent;

// 载具外观里的一个网格部件(车身骨骼网格、灯罩等静态网格)，从真车实例上记下来。
USTRUCT()
struct FParkedVehicleMeshPart
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkeletalMesh> skeletalMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> staticMesh;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> materials;

	// 相对车辆Actor根的变换。
	UPROPERTY()
	FTransform relative;

	// 静态网格的自定义图元数据(灯罩的亮度在下标0)。
	UPROPERTY()
	TArray<float> customData;

	UPROPERTY()
	bool bCastShadow = true;
};

// 一种载具蓝图的外观快照：所有可见网格部件 + 车身包围盒(车辆Actor本地坐标)。
USTRUCT()
struct FParkedVehicleLook
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FParkedVehicleMeshPart> parts;

	UPROPERTY()
	FVector boxCenter = FVector::ZeroVector;

	UPROPERTY()
	FVector boxExtent = FVector(250.f, 110.f, 80.f);
};

// 停车位上没人用的车的替身(见ParkedVehicleProxy.md)：只有外观和一个碰撞盒，没有物理模拟、Chaos载具、动画、Tick。
// 交通组件(UForeverTrafficFrameworkComponent)在玩家离得远时用它代替真车，玩家走近/被撞/要开走时换回真车。
// 不认识任何具体车型：外观从载具蓝图的实例上按组件记下来(CaptureLook)。
UCLASS()
class FOREVER_API AParkedVehicleProxy : public AActor
{
	GENERATED_BODY()

public:
	AParkedVehicleProxy();

	// 从一个真车实例上记下外观：所有可见的骨骼/静态网格组件(资产、材质、相对变换、自定义数据)和车身包围盒。
	static void CaptureLook(const AVehicleElement* vehicle, FParkedVehicleLook& out);

	// 按快照摆出网格和碰撞盒。生成后马上调一次。
	void Setup(const FParkedVehicleLook& look, const FString& inVehicleName);

	UStreamFadeComponent* GetStreamFade() const { return streamFade; }
	const FString& GetVehicleName() const { return vehicleName; }

	// 车身碰撞盒(世界坐标下的中心、半尺寸、朝向)，市民绕车用。
	UBoxComponent* GetBodyBox() const { return box; }

	// 自上次调用以来有没有被车撞过(撞过就该换成真车，让它能被推动)。
	bool ConsumeHit();

private:
	UFUNCTION()
	void OnBoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY()
	TObjectPtr<UBoxComponent> box;

	UPROPERTY()
	TObjectPtr<UStreamFadeComponent> streamFade;

	FString vehicleName;
	bool bHit = false;
};
