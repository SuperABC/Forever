#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverSplashFrameworkComponent.generated.h"

class Map;
class UAudioComponent;
class UForeverRippleFrameworkComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class USoundAttenuation;
class USoundBase;

// 谁碰了水：每帧找出碰到水面的东西(涉水和游泳的人、船、掉进水里的车和飞机、落水的物品)，另外接子弹和爆炸的通知，
// 产出三样——往波纹组件里加扰动、放溅起的水花(粒子)、放水声。波怎么传开由UForeverRippleFrameworkComponent管。见.md。
// 水声分两种：砸进水里的是一次性的一声；人趟水、游泳、船在水里开是持续的，各有一条循环声跟在人或船身上。
// 船的水声音量跟着船速走；人的水声没有自带的节奏，音量跟着手脚的动作走(脚在水里摆、踩进水里、手往后划的时候才响)，
// 所以一步一声、一次划水一声，和动画对得上。船的水声也在这里出，船自己的类不管。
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
	//   shot=沿镜头方向开一枪  blast=水面上炸一下  small/medium/large/spray=直接放那种大小的水花和圈
	//   wade=一个人趟着水绕圈走  swim=一个人绕圈游  dive=一个人从3米高跳进水里  boat=一条船绕大圈开  drop=一辆车从4米高掉进水里再慢慢沉
	// 后五种没有真的人和车，只有一条预定的路线，走的是和真人真车同一套判断(TrackBody/TrackHull)。
	void RunTest(const FString& kind);

	// 人：脚没进水里这么深(cm)才算碰水；头顶在水面下这么深(cm)以上才算(潜得再深水面上看不出来)。
	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float touchDepth = 2.f;

	UPROPERTY(EditAnywhere, Category = "Splash|People")
	float diveDepth = 50.f;

	// 涉水时每走这么远(cm)水面上起一个小圈；游泳时每游这么远起一个(游得慢不起)。只是波纹，没有水花，声音是循环声。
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

	// 水声(一次性的和持续的都算)的音量倍数；声音传多远(cm)。
	UPROPERTY(EditAnywhere, Category = "Splash")
	float soundVolume = 1.f;

	UPROPERTY(EditAnywhere, Category = "Splash")
	float soundDistance = 4000.f;

	// 持续的水声各自的音量：趟水、游泳、船(任何载具)在水里开。
	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float wadeVolume = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float swimVolume = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float washVolume = 0.8f;

	// 人走到这个速度(cm/s)趟水声最响、载具开到这个速度船行水声最响，再快只是音调再高一点。
	// 游泳的这个值只管两次划水之间的水流声(游到这个速度水流声最大)，和读不到手脚骨骼时的退化算法。
	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float wadeFullSpeed = 200.f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float swimFullSpeed = 150.f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float washFullSpeed = 1100.f;

	// 人的水声跟着手脚的动作走(LimbDrive，见.md"水声")。
	// 趟水：脚在水里往前摆，摆到走路速度的wadeSwing倍是一步里最响的时候(只是起始值，实际按最近几步摆得最快的那一下算)；
	// 脚从水面上踩回水里，速度到wadeEntrySpeed(cm/s)时那一声最响。
	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float wadeSwing = 2.4f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float wadeEntrySpeed = 350.f;

	// 游泳：手相对身体往后划，划到swimPullSpeed(cm/s)是一次划水里最响的时候(也只是起始值，按最近几次划得最快的那一下算)；
	// 腿的动作按swimKick折算(腿在水下，声音小)；往前游时两次划水之间留swimFloor这么大的水流声。
	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float swimPullSpeed = 95.f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float swimKick = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Splash|Loop")
	float swimFloor = 0.08f;

private:
	// 水花的几种大小：小物件、子弹、人跳水、车落水、爆炸、船头的喷溅(只有水花，没有声音)。人趟水、游泳不溅水花。
	enum class ESplash : uint8 { Small, Bullet, Medium, Large, Blast, Spray, Count };

	// 持续的水声的几种：趟水、游泳、船(任何载具)在水里开。
	enum class ELoop : uint8 { Wade, Swim, Wash, Count };

	// 一个人：上一帧的位置、脚没入水下多深、离上一个小圈走了多远、平滑过的水平速度、正在放的循环声的号(0=没有)。
	// 后一半是手脚的动作(水声跟着它走，LimbDrive)：上一次取到的四肢位置(两脚两手；世界坐标和相对身体的网格坐标各一份)、
	// 离上一次取到新位置过了多久、最近几步脚摆得最快时是走路速度的几倍、最近几次划水手往后划得最快有多快、
	// 脚刚踩进水里的那一声(自己衰减)、上一次算出来的音量、两只脚上一次在不在水里。
	struct FBody
	{
		FVector last = FVector::ZeroVector;
		float lastImmersion = -1.f;
		float travelled = 0.f;
		float speed = 0.f;
		int32 voice = 0;
		bool bValid = false;

		FVector limbWorld[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
		FVector limbLocal[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
		float limbElapsed = 0.f;
		float swingTop = 0.f;
		float pullTop = 0.f;
		float burst = 0.f;
		float drive = 0.f;
		bool bSoleUnder[2] = { true, true };
		bool bLimbs = false;
	};

	// 一辆车/一条船：包围盒(网格自己的坐标系)、上一帧包围盒中心的位置、底面没入水下多深、离上一次喷溅开了多远、
	// 平滑过的水平速度、正在放的循环声的号(0=没有)。
	struct FHull
	{
		FVector origin = FVector::ZeroVector;
		FVector extent = FVector::ZeroVector;
		FVector last = FVector::ZeroVector;
		float lastDepth = -1.f;
		float travelled = 0.f;
		float speed = 0.f;
		int32 voice = 0;
		bool bBounds = false;
		bool bValid = false;
	};

	// 一条循环声：归哪个人或哪条船(serial和FBody/FHull里记的voice是同一个号，0=空着)、现在的音量(平滑过，0~1)、
	// 这一帧要的音量、已经安静了多久、这一帧有没有人要它。没人要了就自己淡出，安静够久才放掉。音频组件在loopAudio的同一个下标。
	struct FVoice
	{
		ELoop kind = ELoop::Wade;
		int32 serial = 0;
		float level = 0.f;
		float target = 0.f;
		float idle = 0.f;
		bool bDriven = false;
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
	// 一个人这一帧的判断：location=胶囊体中心，halfHeight=胶囊体半高，scale=身高倍数，bSeen=没隐藏而且在波纹范围内；
	// mesh=他的骨骼网格(读手脚的位置，没有就按走路速度出声)，forward=他面朝的方向。
	void TrackBody(FBody& body, const FVector& location, float halfHeight, float scale, bool bSwimming, bool bSeen, float deltaTime,
		const USkeletalMeshComponent* mesh = nullptr, const FVector& forward = FVector::ForwardVector);
	// 这一帧手脚的动作该让水声多响(0~1)：趟水看两只脚(在水里往前摆得多快、是不是刚从水面上踩进水里)，游泳看两只手相对身体
	// 往后划得多快(腿算一点)。读不到foot_l/foot_r/hand_l/hand_r这四根骨骼、或者动画半秒没更新过，返回-1(调用方按走路速度出声)。
	float LimbDrive(FBody& body, const USkeletalMeshComponent* mesh, const FVector& forward, float surfaceZ, float scale, bool bSwimming, float deltaTime);
	// 一辆车/一条船这一帧的判断：center/extent=车身包围盒的中心和半边长(世界尺寸)，forward=车头方向，
	// bSettled=不是刚生成出来的(刚生成的落到水面上不算砸水)。
	void TrackHull(FHull& hull, const FVector& center, const FVector& extent, const FVector& forward, bool bSettled, float deltaTime);
	void TickTest(float deltaTime);
	void GatherVehicles(float deltaTime, const FVector& cameraLocation, float reach);
	void GatherItems(float deltaTime, const FVector& cameraLocation, float reach);
	// 在location(水面上的点)放一团水花和一声。scale=大小倍数，yaw=喷溅的朝向(只有Spray用)。
	void Emit(ESplash kind, const FVector& location, float scale, float yaw = 0.f);
	// 这一帧某个人或某条船要一条循环声：voice=它记着的号(没有就分一条，分不到这一帧就没声)，level=音量(0~1)，
	// pitch=音调倍数，lowPass=低通的频率(Hz，越低越闷，12000以上等于不滤)。每帧都要调，哪一帧不调了这条声音就开始淡出。
	void DriveLoop(int32& voice, ELoop kind, const FVector& location, float level, float pitch, float lowPass);
	// 所有循环声的音量往这一帧要的值靠，淡完的停掉、让出位置。
	void UpdateLoops(float deltaTime);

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

	// 一次性的声音的备选(每次随机挑一条)：小水花、子弹入水、中等入水、大水花、水面爆炸。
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

	// 持续的水声：趟水、游泳、船行各一条无缝循环；同时最多放loopAudio.Num()条(voices和它一一对应)。
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> wadeLoop;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> swimLoop;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> washLoop;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> loopAttenuation;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> loopAudio;

	TArray<FVoice> voices;
	int32 nextVoice = 0;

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
