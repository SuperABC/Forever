#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverRippleFrameworkComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTexture2D;
class UTextureRenderTarget2D;
class UForeverWaterFrameworkComponent;
struct FCanvasUVTri;

// 水面交互波纹：在几张跟着相机的贴图上解波动方程，别人往里加扰动(砸一下、在水里挪动)，波自己往外传。
// 只负责"扰动怎么传开"，不认识是谁碰的水——谁碰了水由UForeverSplashFrameworkComponent找。水面材质读这些贴图。见.md。
UCLASS()
class FOREVER_API UForeverRippleFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverRippleFrameworkComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 砸一下水面：以center(世界坐标xy，cm)为圆心、radius为半径的一圈被推高。speed=砸下去的速度(cm/s，越快圈越高)。
	void AddImpact(const FVector2D& center, float radius, float speed);
	// 一个在水里挪动的东西：水线轮廓是以center为中心的椭圆，沿yawDegrees方向半长forwardHalf、横向半宽sideHalf(cm)；
	// speed=沿yawDegrees方向的速度(cm/s)。每帧调一次，物体前面的水被推高、后面拉低，尾迹是这样一帧帧攒出来的。
	// depth=物体吃水多深(cm)：挤开的水越多推出的浪越高，0=用motionDepth(一个人趟水的量)。
	void AddMotion(const FVector2D& center, float yawDegrees, float forwardHalf, float sideHalf, float speed, float depth = 0.f);

	// 现在有没有在算(最近sleepSeconds内有过扰动)。
	bool IsActive() const { return bActive; }
	// 离相机这么远(cm)以内的扰动才有用：再远就出了最粗一级的窗口。
	float GetReach() const;
	int32 GetLevelCount() const { return levels.Num(); }
	// 第level级覆盖的边长(cm)；第0级最细，每往上一级翻倍。
	float GetWorldSize(int32 level) const { return rippleWorldSize * (float)(1 << FMath::Clamp(level, 0, kMaxLevels - 1)); }

	// 调试：镜头前的水面上砸一个圈，再放一个绕圈走的和一个直线快跑的移动源，持续十几秒(Forever.RippleTest)。
	void RunTest();
	// 调试：级数、各级窗口、是否在算、这一帧收到几个扰动，写进日志(Forever.RippleInfo)。
	void LogInfo() const;
	// 调试：把各级的高度存成灰度PNG，并把高度的最大最小值写进日志(Forever.RippleDump <目录>)。
	void DumpLevels(const FString& directory);

	// 最多几级：水面材质给每一级留了一张贴图。
	static constexpr int32 kMaxLevels = 4;
	// 一个扰动一帧最多把水面推高多少厘米；注入用的材质里同一个数(build_water_assets.py的RIPPLE_STAMP_MAX)。
	static constexpr float kStampMax = 8.f;

	// 最细一级覆盖的边长(cm)；默认16/32/64/128米四级，每级tilePixelCount(1024)像素：一个像素1.6/3.1/6.3/12.5厘米。
	// 四级挤在一张图集里(2x2个格子，一格一级)，来回写要两张，共64MB。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float rippleWorldSize = 1600.f;

	UPROPERTY(EditAnywhere, Category = "Ripple", meta = (ClampMin = "1", ClampMax = "4"))
	int32 rippleLevels = 4;

	UPROPERTY(EditAnywhere, Category = "Ripple")
	int32 tilePixelCount = 1024;

	// 各级的波速(cm/s)：细的级波慢而密，粗的级波快而宽。四级加起来就是"长波跑得快、短波跑得慢"。
	// 每帧只算一步，一步里波最多走0.65个像素(再多就发散)：默认值在30帧以上都按实际速度走，更低的帧率下波会变慢。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	FVector4f waveSpeed = FVector4f(30.f, 60.f, 120.f, 240.f);

	// 各级的波多久衰减到约三分之一(秒)。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	FVector4f decaySeconds = FVector4f(2.5f, 3.5f, 5.f, 7.f);

	// 相机离窗口中心超过这么远(cm)窗口才跟着挪。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float windowMargin = 100.f;

	// 一块水面收到最后一个扰动之后再算这么久(秒)就停：波已经衰减完了。每一级分成kGrid×kGrid块，各块各停各的，
	// 所以显卡每帧只算扰动附近(波传得到的范围)的那些块，不是整张图集。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float sleepSeconds = 12.f;

	// 每一步让高度往周围平均多少(0~0.2)：把一两个像素宽的锯齿波抹掉。太小水面上一片麻点，太大细波纹传不远。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float smoothing = 0.04f;

	// 被放大到3个像素的小东西，强度(按面积)剩不到这么多就不往这一级加：人的脚不会去惊动最粗的那一级。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float minShrink = 0.2f;

	// 移动的东西把水面"顶起来"多高(cm)：越大尾迹越明显。AddMotion没给吃水深度时用这个数(一个人趟水的量)。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float motionDepth = 5.f;

	// 移动的速度超过"这一级波速的这么多倍"就按这个上限算：比波快很多的东西在细的级里会把水越堆越高。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float motionSpeedCap = 2.f;

	// 砸水时每1cm/s的速度把那一圈推高多少厘米。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float impactGain = 0.012f;

	// 轮廓的软边占几个像素(各级按自己的像素算，所以每一级只收到属于自己尺度的扰动)。
	UPROPERTY(EditAnywhere, Category = "Ripple")
	float bandPixels = 6.f;

private:
	// 一个扰动：椭圆轮廓(中心、朝向、半长半宽)，移动的速度(cm/s)，砸出来的高度(cm)，吃水(cm)。
	struct FSource
	{
		FVector2D center = FVector2D::ZeroVector;
		float yaw = 0.f;
		float forwardHalf = 10.f;
		float sideHalf = 10.f;
		float speed = 0.f;
		float impact = 0.f;
		float depth = 0.f;
	};

	// 每一级分成这么多块(每边)：只推进有波的块。
	static constexpr int32 kGrid = 16;

	// 一级的窗口：中心所在的格子(一格=这一级的一个像素)和对应的世界坐标。
	struct FLevel
	{
		FIntPoint windowCell = FIntPoint::ZeroValue;
		FVector2D windowCenter = FVector2D::ZeroVector;
		bool bWindowValid = false;
		// 各块算到什么时候为止(块按世界坐标回绕，和贴图像素同一套)；刚停下来的块还要清零几帧(两张图集各清一次)。
		double blockUntil[kGrid * kGrid];
		uint8 blockClear[kGrid * kGrid];
		bool blockActive[kGrid * kGrid];
		// 这一帧和上一帧窗口新盖到的区域(世界格子编号)：两张图集各清一次。
		TArray<FIntRect> fresh;
		TArray<FIntRect> previousFresh;
		// 这一帧有没有在算的块。
		bool bRunning = false;

		FLevel()
		{
			for (double& until : blockUntil) until = -1.0e9;
			for (uint8& clear : blockClear) clear = 0;
			for (bool& active : blockActive) active = false;
		}
	};

	bool EnsureTargets();
	// 这一级在图集里的格子(第0级左上、第1级右上、第2级左下、第3级右下)的左上角，像素。
	FIntPoint TileOrigin(int32 level) const { return FIntPoint((level & 1) * tilePixels, (level >> 1) * tilePixels); }
	void ScrollWindow(int32 level, const FVector& cameraLocation);
	// 把这一帧的扰动变成这一级的三角形(加进outTriangles)，并把波传得到的那些块标成"要算"。
	void BuildStamps(int32 level, float frameSeconds, double now, TArray<FCanvasUVTri>& outTriangles);
	// 给推进材质写这一级的参数。
	void SetStepParameters(UMaterialInstanceDynamic* material, int32 level, float stepSeconds) const;
	void WriteParameters();
	void UpdateTest(float deltaTime);

	// 状态图集两张，来回写(R=高度cm G=速度cm/s)；stateTargets[current]是最新的，水面材质读它。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> stateTargets;

	// 两个推进材质的实例：stepMaterials[i]读stateTargets[i]。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> stepMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> stampMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> whiteTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> waterCollection;

	TArray<FLevel> levels;
	TArray<FSource> pending;
	int32 tilePixels = 1024;
	int32 current = 0;
	bool bGenerated = false;
	bool bActive = false;
	bool bParameterWarned = false;
	double lastSourceTime = -1.0e9;
	int32 lastSourceCount = 0;
	int64 totalSources = 0;

	// 调试用的移动源。
	float testRemaining = 0.f;
	float testTime = 0.f;
	FVector2D testOrigin = FVector2D::ZeroVector;
	FVector2D testForward = FVector2D(1.0, 0.0);
};
