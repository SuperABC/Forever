#pragma once

#define NOMINMAX

#include <utility>
#include <vector>

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverWaterFrameworkComponent.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture;
class UMaterialParameterCollection;
class Map;

// 水面：分级网格(中心跟地形的LOD走，每级64x64格)+顶点着色器里的波浪+水下后处理的参数。
// 水面高度=基准水位+浪幅×波浪，定义只有一份(Water/WaterQuery.h的水面场+Water/WaterWave.h)，网格、后处理、C++查询各算各的、结果一致。
// 每帧驱动MPC_Water(时间、相机所在格4个角的水位和浪幅、光照、水的光学参数)和水下后处理的开关。详见ForeverWaterFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverWaterFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverWaterFrameworkComponent();

	// 浪幅(厘米)：开阔深水处最高的浪尖比基准水位高这么多；靠岸、水浅、河道里按水面场的浪幅系数压小。0=平的。
	UPROPERTY(EditAnywhere, Category = "Water|Wave")
	float waveAmplitude = 100.f;

	// 最细画到第几级按相机离水面的高度定：超过lodSkipBaseHeight×2^i厘米就不画第i级(最多到lodMaxFinestLevel)；
	// 往下降要降到门槛×(1-lodSkipHysteresis)以下才恢复。和地形同一个规则，只是地形看的是离地高度。
	UPROPERTY(EditAnywhere, Category = "Water|Lod")
	float lodSkipBaseHeight = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Water|Lod")
	float lodSkipHysteresis = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Water|Lod")
	int32 lodMaxFinestLevel = 4;

	// 每一级靠外缘这么宽的一圈(占半边长的比例)里，浪的层数从本级渐变到粗一级的层数。
	UPROPERTY(EditAnywhere, Category = "Water|Lod", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float lodMorphBand = 0.25f;

	// 水下的光学参数(每帧写进MPC_Water，PIE里直接调)。
	// 水体散射的颜色(相当于"水这块漫反射面"的反照率)：水下雾的亮度=它×落到水面的照度/π，和岸上物体受同一套光照和曝光。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater")
	FLinearColor scatterColor = FLinearColor(0.012f, 0.085f, 0.13f);

	// 每厘米的吸收(RGB)，红光吸收最快：远处的物体发蓝发暗。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater")
	FLinearColor absorption = FLinearColor(0.0040f, 0.0012f, 0.0008f);

	// 每厘米的散射雾浓度：0.0002=50米处雾占63%。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater")
	float fogDensity = 0.0002f;

	// 相机每深1厘米，水体散射的亮度乘exp(-它)：越深越暗。0.0003=深33米处剩37%。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater")
	float depthDarkening = 0.0003f;

	// 朝上看比朝下看亮多少(0=一样，0.5=正上方1.5倍、正下方0.5倍)。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater", meta = (ClampMin = "0.0", ClampMax = "0.95"))
	float lookContrast = 0.45f;

	// 水下后处理的调试显示：0正常 1直通 2把"视线起点在水下"的区域染红(对照水面网格的边缘看半水面的缝) 3水中路径灰度。
	// 5、6是水面材质的：5=法线不叠纹理浪 6=纹理浪按原强度叠(平时按材质参数Detail Normal Strength)。
	UPROPERTY(EditAnywhere, Category = "Water|Underwater")
	int32 debugMode = 0;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 由AForeverFrameworkActor在地形生成之后调用一次：建水面场、创建各级水面网格组件。map生命周期由调用方持有。
	void GenerateWater(Map* inMap);

	// 现在下雨的强度(0~1)，天气组件每帧给：写进MPC_Water的WaterRain，水面材质按它画雨点的涟漪。
	void SetRain(float intensity) { rain = intensity; }

	// 交互波纹的状态图集(UForeverRippleFrameworkComponent每帧来回写两张，这里指向最新的那张)：设到水面网格的材质实例上。
	void SetRippleTexture(UTexture* texture);

	// 相机整个在水面以下(浪谷也没过它)。天气组件用：这时不画雨雪——它们是半透明的，会直接画在水面前面，看着像悬在水里。
	bool IsCameraSubmerged() const { return bCameraSubmerged; }

private:
	float rain = 0.f;
	bool bCameraSubmerged = false;
	// 每帧：地形的各级中心或"最细画到第几级"变了就重建受影响的那几级网格。
	void UpdateLod();
	// 重建一级网格。pivots是各级中心(同地形)，finest是最细画的那一级。
	void BuildLevel(int32 level, const std::vector<std::pair<std::pair<int, int>, float>>& pivots, int32 finest);
	// 第level级网格在地图坐标(mapX,mapY)处画到第几层浪(小数)：本级按网格间距定的层数，靠外缘一圈渐变到粗一级在该处的层数。
	float OctavesAt(int32 level, float mapX, float mapY, const std::vector<std::pair<std::pair<int, int>, float>>& pivots) const;
	// 每帧：写MPC、按相机位置开关水下后处理。
	void UpdateWaterParameters();

	Map* map = nullptr; // 非持有

	// 各级水面网格，下标=级别(0最细)。
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> levelMeshes;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> surfaceMaterial;

	// 水面网格实际用的是surfaceMaterial的一个动态实例：交互波纹的贴图每帧要换。
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> surfaceInstance;

	UPROPERTY(Transient)
	TObjectPtr<UTexture> rippleTexture;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> waterCollection;

	// 水下后处理材质(PP_Underwater)，加到天空组件的PostProcessVolume上，权重0/1开关。
	UPROPERTY()
	TObjectPtr<UMaterialInterface> underwaterMaterial;

	// 已经建好的网格对应的各级中心和最细级(和地形当前的不一样就重建)。
	std::vector<std::pair<int, int>> builtPivots;
	int32 builtFinest = -1;

	bool bUnderwaterBlendableAdded = false;
	bool bUnderwaterShaderReady = false; // PP_Underwater的shader是否已编译完(没完之前用极小权重预热)
	float underwaterWeight = 0.f;
	bool bCollectionWarned = false;
};
