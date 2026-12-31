#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverTrailFrameworkComponent.generated.h"

class UTexture2D;
class UTextureRenderTarget2D;

// 地面痕迹：把"谁在哪压过地面"记进几张跟着相机的贴图(脚印、车辙)。只负责记录，不认识雪也不认识沙——
// 哪种地面把痕迹显示出来、显示成什么样，由读这些贴图的材质决定(现在只有天气组件的雪地贴花)。见.md。
UCLASS()
class FOREVER_API UForeverTrailFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverTrailFrameworkComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 痕迹图分几级：第0级最细、盖得最小，每往上一级盖的边长翻一倍、像素粗一倍(分辨率都一样)。无画面运行时是0。
	int32 GetLevelCount() const { return trailTargets.Num(); }
	// 第level级的痕迹图：R=压得多深(0~1，随时间淡掉)，G=压的高度(厘米)/kHeightWrap的小数部分。
	// 按世界坐标回绕：贴图坐标=世界坐标/GetWorldSize(level)。
	UTextureRenderTarget2D* GetTrailTarget(int32 level) const { return trailTargets.IsValidIndex(level) ? trailTargets[level].Get() : nullptr; }
	// 第level级覆盖的边长(cm)，也是回绕的周期。
	float GetWorldSize(int32 level) const { return trailWorldSize * (float)(1 << FMath::Clamp(level, 0, kMaxLevels - 1)); }
	// 每一级贴图边上的像素数(各级一样)。
	int32 GetResolution() const;
	// 第level级现在对应的窗口：中心(世界坐标，cm)和离中心多远以内的内容有效(再远的是回绕过来的别处)。
	FVector2D GetWindowCenter(int32 level) const { return levels.IsValidIndex(level) ? levels[level].windowCenter : FVector2D::ZeroVector; }
	float GetValidRadius(int32 level) const { return GetWorldSize(level) * 0.5f - windowMargin; }
	float GetWindowMargin() const { return windowMargin; }

	// 痕迹保留多久(秒)：压痕在这段时间里淡到几乎没有。由使用者按自己的需要设(雪地：雪下得越大填平得越快)。
	void SetLifetime(float seconds) { lifetime = FMath::Max(seconds, 1.f); }

	// 调试：在相机前的地面上盖一串脚印和两道车辙(Forever.TrailTest)。
	void StampTest();
	// 调试：把正在跟踪多少人和车、累计盖了多少脚印和车辙段写进日志(Forever.TrailInfo)。
	void LogInfo() const;

	// 高度按这个数(cm)回绕后存进G通道，材质里要用同一个数。
	static constexpr float kHeightWrap = 2048.f;
	// 最多几级：读它的材质给每一级留了一个贴图参数。
	static constexpr int32 kMaxLevels = 4;

	// 最细那一级覆盖的边长(cm)；第n级是它的2^n倍。每一级的边长都得是天气贴花世界锚点周期(51200cm)的整数分之一。
	// 默认32/64/128/256米四级，分辨率都是2048：一个像素1.6/3.1/6.3/12.5厘米，显存一共64MB。
	UPROPERTY(EditAnywhere, Category = "Trail")
	float trailWorldSize = 3200.f;

	UPROPERTY(EditAnywhere, Category = "Trail", meta = (ClampMin = "1", ClampMax = "4"))
	int32 trailLevels = 4;

	UPROPERTY(EditAnywhere, Category = "Trail")
	int32 trailResolution = 2048;

	// 窗口边上留出这么宽(cm)不用：相机挪这么远之内不用清图。
	UPROPERTY(EditAnywhere, Category = "Trail")
	float windowMargin = 300.f;

	// 离相机这么远(cm)以内的人和车才留痕迹。比最粗一级的GetValidRadius()略小：再远的印子使用者读不到。
	UPROPERTY(EditAnywhere, Category = "Trail")
	float stampDistance = 12400.f;

	// 脚印：长、宽(cm，身高1.0的人)，左右脚离中线多远，压多深(0~1)。
	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float footLength = 27.f;

	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float footWidth = 11.f;

	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float footSpread = 9.f;

	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float footDepth = 1.f;

	// 步长(cm，相邻两个脚印沿行进方向的距离)：站着挪步时stepLength，越快越大，到runStepLength为止。
	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float stepLength = 58.f;

	UPROPERTY(EditAnywhere, Category = "Trail|Foot")
	float runStepLength = 120.f;

	// 车辙：胎宽(cm)和压多深(0~1)。
	UPROPERTY(EditAnywhere, Category = "Trail|Tyre")
	float tyreWidth = 22.f;

	UPROPERTY(EditAnywhere, Category = "Trail|Tyre")
	float tyreDepth = 0.85f;

private:
	// 一个要盖进贴图的印子：中心(世界坐标)、宽和长(cm)、朝向(行进方向的偏航，度)、深度、高度。
	struct FStamp
	{
		FVector2D center = FVector2D::ZeroVector;
		FVector2D size = FVector2D::ZeroVector;
		float yaw = 0.f;
		float depth = 1.f;
		float height = 0.f;
		bool bTyre = false;
	};

	// 一个走路的人：上一帧脚底的位置、离上一个脚印走了多远、下一步是哪只脚。
	struct FWalker
	{
		FVector last = FVector::ZeroVector;
		float travelled = 0.f;
		bool bLeft = false;
		bool bValid = false;
	};

	// 一辆车：四个轮子上一帧的触地点。
	struct FWheels
	{
		FVector last[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
		bool bValid = false;
	};

	// 一级痕迹图的窗口：中心所在的格子(一格=这一级的一个像素)和对应的世界坐标；还没定过窗口时bWindowValid=false。
	struct FLevel
	{
		FIntPoint windowCell = FIntPoint::ZeroValue;
		FVector2D windowCenter = FVector2D::ZeroVector;
		bool bWindowValid = false;
	};

	void EnsureTargets();
	void GatherFootprints(float deltaTime, const FVector& cameraLocation);
	void GatherTyreTracks(const FVector& cameraLocation);
	// 相机挪了：这一级的窗口跟着挪。返回窗口新盖到的区域(这一级的世界格子编号，一格=一个像素)：贴图里那些位置存的还是回绕过来的别处的痕迹。
	void ScrollWindow(int32 level, const FVector& cameraLocation, TArray<FIntRect>& outFresh);
	// 画这一级的贴图：整张淡化；窗口新盖到的区域从粗一级拷过来(最粗的一级清零)；落在这一级窗口里的印子盖上去。要从最粗的一级画起。
	void Draw(int32 level, const TArray<FIntRect>& fresh, float fade);

	// 各级的贴图(第0级最细)。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> trailTargets;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> footTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> tyreTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> whiteTexture;

	TArray<FLevel> levels;
	TMap<TWeakObjectPtr<AActor>, FWalker> walkers;
	TMap<TWeakObjectPtr<AActor>, FWheels> vehicles;
	TArray<FStamp> pending;
	bool bGenerated = false;

	int64 footprintCount = 0;
	int64 tyreSegmentCount = 0;
	float lifetime = 600.f;
	float fadeTimer = 0.f;
	float pruneTimer = 0.f;
};
