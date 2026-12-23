#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverSplashFrameworkComponent.generated.h"

class Map;
class UForeverRippleFrameworkComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

// 谁碰了水：每帧找出碰到水面的东西(涉水和游泳的人、船、掉进水里的车和飞机、落水的物品)，另外接子弹和爆炸的通知，
// 产出三样——往波纹组件里加扰动、放溅起的水花(粒子)、放入水声。波怎么传开由UForeverRippleFrameworkComponent管。见.md。
UCLASS()
class FOREVER_API UForeverSplashFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverSplashFrameworkComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 子弹：从start打到end的一条线，从水面上方穿进水里的话在那个点起一个小圈、溅一小股水。
	void NotifyShot(const FVector& start, const FVector& end);
	// 爆炸：离水面上下blastHeight以内的话水面起一个大圈、炸起一柱水。radius=爆炸的半径(cm)。
	void NotifyExplosion(const FVector& center, float radius);

	// 调试：正在跟踪几个人、几辆车、几件物品，累计放了多少水花，写进日志(Forever.SplashInfo)。
	void LogInfo() const;
	// 调试：在镜头前的水面上演一遍(Forever.SplashTest <种类>)：
	//   shot=沿镜头方向开一枪  blast=水面上炸一下  step/small/medium/large/spray=直接放那种大小的水花和圈
	//   wade=一个人趟着水绕圈走  swim=一个人绕圈游  dive=一个人从3米高跳进水里  boat=一条船绕大圈开  drop=一辆车从4米高掉进水里再慢慢沉
	// 后五种没有真的人和车，只有一条预定的路线，走的是和真人真车同一套判断(TrackBody/TrackHull)。
	void RunTest(const FString& kind);

	// 人：脚没进水里这么深(cm)才算碰水；头顶在水面下这么深(cm)以上才算(潜得再深水面上看不出来)。
	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float touchDepth = 2.f;

	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float diveDepth = 50.f;

	// 涉水时每走这么远(cm)溅一小团；游泳时每游这么远溅一小团(游得慢不溅)。
	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float wadeStep = 65.f;

	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float swimStroke = 140.f;

	// 往下的速度(cm/s)超过这个数、从水面上方进到水里，算"砸进水里"(人跳水、车掉下去)，慢慢走进去的不算。
	UPROPERTY(EditAnywhere, Category = "Splash")
	float plungeSpeed = 150.f;

	// 载具开得比这个数(cm/s)快，船头两侧才往外喷水花，每开过spraySpacing(cm)喷一次。
	UPROPERTY(EditAnywhere, Category = "Splash|Vehicle")
	float spraySpeed = 450.f;

	UPROPERTY(EditAnywhere, Category = "Splash|Vehicle")
	float spraySpacing = 180.f;

	// 爆炸离水面上下这么远(cm)以内水面才有反应。
	UPROPERTY(EditAnywhere, Category = "Splash")
	float blastHeight = 300.f;

	// 离相机这么远(cm)以内才放水花粒子和声音(波纹的范围由波纹组件定)。
	UPROPERTY(EditAnywhere, Category = "Splash")
	float effectDistance = 6000.f;

	// 入水声的音量倍数；声音传多远(cm)。
	UPROPERTY(EditAnywhere, Category = "Splash")
	float soundVolume = 1.f;

	UPROPERTY(EditAnywhere, Category = "Splash")
	float soundDistance = 4000.f;

private:
	// 水花的几种大小：脚步、小物件、子弹、人跳水、车落水、爆炸、船头的喷溅。
	enum class ESplash : uint8 { Step, Small, Bullet, Medium, Large, Blast, Spray, Count };

	// 一个人：上一帧的位置、脚没入水下多深、离上一团水花走了多远。
	struct FBody
	{
		FVector last = FVector::ZeroVector;
		float lastImmersion = -1.f;
		float travelled = 0.f;
		bool bValid = false;
	};

	// 一辆车/一条船：包围盒(网格自己的坐标系)、上一帧包围盒中心的位置、底面没入水下多深、离上一次喷溅开了多远。
	struct FHull
	{
		FVector origin = FVector::ZeroVector;
		FVector extent = FVector::ZeroVector;
		FVector last = FVector::ZeroVector;
		float lastDepth = -1.f;
		float travelled = 0.f;
		bool bBounds = false;
		bool bValid = false;
	};

	// 一件物品：上一帧的位置。
	struct FItem
	{
		FVector last = FVector::ZeroVector;
		bool bValid = false;
	};

	void EnsureAssets();
	// 这个点所在的地方有没有水、水面此刻多高(含浪)。沙滩格(水底比水面高)和海底隧道里不算。
	bool QueryWater(const FVector& at, float& outSurfaceZ) const;
	void GatherPeople(float deltaTime, const FVector& cameraLocation, float reach);
	// 一个人这一帧的判断：location=胶囊体中心，halfHeight=胶囊体半高，scale=身高倍数，bSeen=没隐藏而且在波纹范围内。
	void TrackBody(FBody& body, const FVector& location, float halfHeight, float scale, bool bSwimming, bool bSeen, float deltaTime);
	// 一辆车/一条船这一帧的判断：center/extent=车身包围盒的中心和半边长(世界尺寸)，forward=车头方向，
	// bSettled=不是刚生成出来的(刚生成的落到水面上不算砸水)。
	void TrackHull(FHull& hull, const FVector& center, const FVector& extent, const FVector& forward, bool bSettled, float deltaTime);
	void TickTest(float deltaTime);
	void GatherVehicles(float deltaTime, const FVector& cameraLocation, float reach);
	void GatherItems(float deltaTime, const FVector& cameraLocation, float reach);
	// 在location(水面上的点)放一团水花和一声。scale=大小倍数，yaw=喷溅的朝向(只有Spray用)。
	void Emit(ESplash kind, const FVector& location, float scale, float yaw = 0.f);

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> splashSmall;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> splashMedium;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> splashLarge;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> splashSpray;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> splashBullet;

	// 各种声音的备选(每次随机挑一条)：趟水脚步、小水花、子弹入水、中等入水、大水花、水面爆炸。
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> wadeSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> smallSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> bulletSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> mediumSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> largeSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> blastSounds;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> attenuation;

	TMap<TWeakObjectPtr<AActor>, FBody> bodies;
	TMap<TWeakObjectPtr<AActor>, FHull> hulls;
	TMap<TWeakObjectPtr<AActor>, FItem> items;

	// 这一帧用的：地图、波纹组件、世界时间、相机位置。
	Map* frameMap = nullptr;
	UForeverRippleFrameworkComponent* frameRipple = nullptr;
	double frameTime = 0.0;
	FVector frameCamera = FVector::ZeroVector;

	// 调试用的假人假车(RunTest)：种类、路线的中心、出发时镜头的朝向、开始的时刻、它自己的跟踪状态。
	enum class ETestMover : uint8 { None, Wade, Swim, Dive, Boat, Drop };
	ETestMover testKind = ETestMover::None;
	FVector testCenter = FVector::ZeroVector;
	float testYaw = 0.f;
	double testStart = 0.0;
	FBody testBody;
	FHull testHull;

	bool bAssetsLoaded = false;
	float pruneTimer = 0.f;
	int32 emittedThisFrame = 0;
	double lastSoundTime[(int32)ESplash::Count] = {};
	int64 emitted[(int32)ESplash::Count] = {};
};
