#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverWeatherFrameworkComponent.generated.h"

class ADirectionalLight;
class AVolumetricCloud;
class UAudioComponent;
class USoundBase;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class USceneCaptureComponent2D;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UForeverSkyFrameworkComponent;
class UForeverTrailFrameworkComponent;
class UForeverVegetationFrameworkComponent;
class UForeverWaterFrameworkComponent;
class Weather;
class Wind;

// 天气的UE表现层：把Core的Weather翻译成云量、阳光/雾、树的风、雨雪粒子、水花、地面变湿/水坑/积雪、雨雪风的环境音，天气变化时按现实时间平滑过渡。
// 天气状态(云/光/风/降水强度)由AForeverFrameworkActor::Tick每帧调UpdateWeather推进；跟着相机走的东西(粒子、贴花、遮挡图、环境音)
// 在组件自己的Tick里更新，排在相机更新之后。详见ForeverWeatherFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverWeatherFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverWeatherFrameworkComponent();

	// @weather、@wind: 当前天气和风力(Core)。隔了几帧没调(刚开局/读档、跳时间之后)视为换了场景：各项参数和地面状态直接到位，不慢慢过渡。
	void UpdateWeather(float deltaTime, const Weather& weather, const Wind& wind);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 调试(控制台命令Forever.WeatherInfo)：把当前状态和相机正下方的遮挡图读数写进日志。
	void LogWeatherInfo();

	// 打一道闪电(连同稍后传到的雷声)。distance=离相机多远(cm)，<=0随机；azimuthDegrees=落点在相机的哪个方位(世界偏航角)，<0随机。
	// 控制台Forever.Lightning和下雨时的定时都走这里。
	void StrikeLightning(float distance, float azimuthDegrees = -1.f);

	// 把遮挡图和四张天空可见度图存成灰度PNG(相机那个点的深度是中灰，前后各30米铺满黑到白)，调试用。
	void DumpDepthMaps(const FString& directory);

	// 白天但天很暗(云很厚、下大雨大雪)：FrameworkActor拿它告诉路灯和房间灯该开灯了，见darkOnCloudiness。
	bool IsDarkWeather() const { return bDarkWeather; }

	// 换天气/变风时云量、雨雪大小、风力大约多少现实秒过渡完(指数趋近，这个时间内走完约95%)。
	UPROPERTY(EditAnywhere, Category = "Weather")
	float transitionSeconds = 20.f;

	// 调试显示：1=地面贴花直接画 红=露天程度 绿=坡度挂不挂得住雪 蓝=是不是被认作地形(Forever.WeatherTune debugView 1)。
	UPROPERTY(EditAnywhere, Category = "Weather")
	float debugView = 0.f;

	// 天很暗：正在显示的云量到darkOnCloudiness以上算"暗得要开灯"(路灯、车灯、房间灯和夜里一样开)，
	// 降回darkOffCloudiness以下才算不暗，中间留一段免得在边界上反复开关。
	UPROPERTY(EditAnywhere, Category = "Weather")
	float darkOnCloudiness = 0.75f;

	UPROPERTY(EditAnywhere, Category = "Weather")
	float darkOffCloudiness = 0.7f;

	// ---- 云、阳光、雾：按云量(0~1)取值。给出云量0(晴空)、0.5(刚好铺满)、1(最厚)三个点上的值，中间线性过渡 ----
	// 云量：cloudy天气的强度就是云量；rain/snow自带0.5+0.5×强度的云量。
	// 体积云材质的全局云量/云密度是引擎材质自己的尺度(见.md)：云量越大越满，负数是零散的云。
	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float clearCoverage = -0.4f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float fullCoverage = 0.36f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float thickCoverage = 1.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float clearDensity = 0.008f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float fullDensity = 0.012f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float thickDensity = 0.03f;

	// 太阳强度的倍数(天空、云、环境光都跟着它)：晴空1，云刚铺满时fullLightScale(亮的阴天，天空比蓝天还亮一点)，最厚时thickLightScale。
	// 地面上的直射光另外被云挡掉(天空组件给太阳开了云影)，所以云一多直射光自己就暗下去，这里管的是"整体有多亮"。
	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float fullLightScale = 1.3f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float thickLightScale = 0.65f;

	// 太阳没被云挡住的比例(给体积雾用，地面的直射光由云影图挡)：晴空1，云刚铺满、最厚各是多少。
	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float fullSunVisibility = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float thickSunVisibility = 0.03f;

	// 雾浓度的缩放(乘到天空组件的基准雾上)：晴空、刚铺满、最厚。
	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float clearFogScale = 1.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float fullFogScale = 1.6f;

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	float thickFogScale = 3.5f;

	// ---- 风：Core的风力(0~1：0没风、0.15微风、0.5中等风、1狂风)换成树的风力/风速倍数，雨雪斜飘的速度也乘风力倍数 ----
	// 风力0和1时的倍数，中间按风力的0.8次方过渡(微风约1.2倍，中等风约2.5倍)。倍数1是树的风参数原本的基准。
	UPROPERTY(EditAnywhere, Category = "Weather|Wind")
	float calmWindStrength = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Weather|Wind")
	float stormWindStrength = 4.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Wind")
	float calmWindSpeed = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Weather|Wind")
	float stormWindSpeed = 1.8f;

	// 引擎自带体积云材质里控制云量/云密度的标量参数名。
	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	FName cloudCoverageParameter = TEXT("Cloud_GlobalCoverage");

	UPROPERTY(EditAnywhere, Category = "Weather|Cloud")
	FName cloudDensityParameter = TEXT("Cloud_GlobalDensity");

	// ---- 降水粒子 ----
	// 雨/雪被风带着走的水平速度基准(cm/s)，乘当前的风力倍数。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float precipitationWindSpeed = 150.f;

	// 下落速度(cm/s)。每个粒子还有1~1.44倍的随机快慢。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainFallSpeed = 850.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowFallSpeed = 110.f;

	// 雨丝的长度=相对相机的速度×这个时间(秒)，相当于快门时间；相机自己跑得快时雨丝会跟着变斜变长。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainStreakSeconds = 0.03f;

	// 粒子数量(强度为1时全部显示)和所在盒子的边长(cm，盒子以相机为中心)。近层是一根根雨丝/一片片雪花，远层一个粒子是一小片雨幕/雪幕。
	// 改数量/盒子要重开一局才生效(网格开局时生成一次)。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	int32 nearParticleCount = 30000;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float nearBoxSize = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	int32 farParticleCount = 12000;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float farBoxSize = 7000.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	int32 splashCount = 9000;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float splashBoxSize = 3200.f;

	// 近层雨丝四边形的半宽(cm)。贴图里雨丝只占中间约六分之一，所以看到的雨丝比它细得多；
	// 远处雨丝不到一个像素宽时材质会把它撑到一个像素并按比例变淡。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainStreakHalfWidth = 1.f;

	// 远层一片雨幕的半长/半宽(cm)。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainSheetHalfLength = 180.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainSheetHalfWidth = 110.f;

	// 水花：四边形的半宽、高(cm)和一朵水花从溅起到消失的秒数。序列帧是按一格20厘米见方的真实尺寸画的
	// (水冠直径三四厘米，水珠飞出去几厘米到十厘米)，半宽10、高20就是原大。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float splashHalfWidth = 10.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float splashHeight = 20.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float splashSeconds = 0.26f;

	// 近层雪花四边形的半径(cm，每片还有0.55~1.7倍的随机大小；贴图里雪花只占中间约三分之一)、飘动的幅度(cm)，远层一片雪幕的半径(cm)。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowFlakeRadius = 3.2f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowSway = 9.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowSheetRadius = 150.f;

	// 粒子整体的不透明度。
	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainOpacity = 0.7f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float rainSheetOpacity = 0.30f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float splashOpacity = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowOpacity = 0.95f;

	UPROPERTY(EditAnywhere, Category = "Weather|Precipitation")
	float snowSheetOpacity = 0.5f;

	// ---- 地面 ----
	// 地面贴花(跟随相机的俯投影大贴花，见.md)：投影盒的水平半径(cm)和垂直半高(cm)。要盖住看得见的最远处，贴花按屏幕像素算，大小不影响开销。
	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float decalRadius = 400000.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float decalHalfHeight = 150000.f;

	// 地面变湿/变干、积水涨/退各需要多少现实秒(积累快、消退慢)。下雨时潮湿很快到1，积水涨到和雨的强度一样多。
	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float wetSeconds = 20.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float drySeconds = 150.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float puddleSeconds = 75.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float drainSeconds = 300.f;

	// 积雪只看下了多久：强度1的雪积满要snowSeconds现实秒，雪越小越慢(速度和强度成正比)，但只要一直下迟早积满。
	// 不下了就按meltSeconds化掉。
	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float snowSeconds = 100.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Ground")
	float meltSeconds = 240.f;

	// ---- 遮挡图 ----
	// 自顶向下拍一张场景深度，记下相机周围每个位置"从天上往下看到的第一个面"的高度：雨雪落不到它下面，地面效果也只画在它上面。
	// 覆盖的边长(cm)和分辨率(像素)，两者相除是一个像素的大小，要是整数厘米。
	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float occlusionSize = 20480.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	int32 occlusionResolution = 2048;

	// 拍摄的相机比玩家相机高多少(cm)。要高过附近所有的楼。
	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float occlusionCameraHeight = 100000.f;

	// 相机离上次拍摄的中心超过这么远(cm)就重拍；不动时每隔几秒也重拍一次(周围的楼、树是陆续加载出来的)。
	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float occlusionMoveDistance = 800.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float occlusionInterval = 3.f;

	// ---- 天空可见度 ----
	// 再从四个斜方向(离竖直40度)各拍一张场景深度：头上有遮挡的地面按"有几个斜方向能通到天上"决定露天程度，
	// 小树冠下照样铺满雪，顶棚下靠外的一段渐变，屋里没有。和遮挡图同一个触发条件，触发后五张图一帧拍一张。见.md。
	// 覆盖的边长(cm)、分辨率(像素)、拍摄相机沿斜方向退多远(cm)。一个像素要10厘米：比墙(十几厘米厚)粗的话，
	// 紧贴外墙内侧的地面会被判成"通的"，墙根出一条雪线。材质里只对离相机65米内的像素用它，所以范围比遮挡图小。
	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float skySize = 15360.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	int32 skyResolution = 1536;

	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float skyCameraDistance = 100000.f;

	// 挡雨雪的范围比屋顶往外多扩这么宽(cm)：屋檐、墙根、门窗洞外面这一圈不画雨丝雪花(地面的湿和积雪不受它影响)。
	UPROPERTY(EditAnywhere, Category = "Weather|Occlusion")
	float shelterMargin = 60.f;

	// ---- 闪电 ----
	// 雨的强度超过lightningStartRain才打闪：刚过门槛时平均lightningSlowInterval秒一道，雨最大时lightningFastInterval秒一道(随机)。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningStartRain = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningSlowInterval = 45.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningFastInterval = 7.f;

	// 落点离相机的距离范围(cm)，远的多、近的少。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningNearDistance = 60000.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningFarDistance = 700000.f;

	// 闪光多亮：一公里外的一道闪电最亮的那一下，把一块中灰的表面照到"当前曝光下的白"的多少倍；近的更亮、远的更暗。
	// 按当前曝光算而不是固定的照度：白天的暴雨里看得出来，夜里和屋里也不会整屏刷白。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningFlash = 1.5f;

	// 闪电本体的亮度(同样是"当前曝光下的白"的倍数)，和高度(cm，从落点的地面到云底)。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningBoltBrightness = 25.f;

	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningBoltHeight = 450000.f;

	// 雷声音量。雷声按距离延迟(声速340米/秒)，越远越小越闷；头顶有遮挡时和雨声一样变闷。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float thunderVolume = 1.f;

	// 调试：手动打的闪电(Forever.Lightning)亮着不灭这么多秒，截图用。0=正常闪。
	UPROPERTY(EditAnywhere, Category = "Weather|Lightning")
	float lightningDebugHold = 0.f;

	// ---- 环境音 ----
	// 雨、风、雪各自循环音的音量(乘在按天气算出来的强度上)。声音都是不带方位的，走默认的"世界声音"分类，受设置里的音量控制。
	UPROPERTY(EditAnywhere, Category = "Weather|Audio")
	float rainVolume = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Weather|Audio")
	float windVolume = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Weather|Audio")
	float snowVolume = 0.3f;

	// 相机头顶有东西遮着(室内、车里、桥下)时：音量乘这个数，并用低通滤掉这个频率(Hz)以上的声音，听起来像隔着墙。
	UPROPERTY(EditAnywhere, Category = "Weather|Audio")
	float shelteredVolume = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Weather|Audio")
	float shelteredLowPass = 1100.f;

private:
	// 一层粒子：一个跟着相机走的网格组件+它的材质实例。
	struct FParticleLayer
	{
		// 对象由下面的particleComponents/particleMaterials持有，这里只是方便按层取用。
		UStaticMeshComponent* mesh = nullptr;
		UMaterialInstanceDynamic* material = nullptr;
		float boxSize = 0.f;
	};

	// 幂等：云、贴花、粒子网格、遮挡图第一次需要时创建。
	void EnsureWeatherGenerated();
	void UpdateClouds(float coverage, float density);
	// 地面状态(潮湿/积水/积雪)按当前的雨雪大小涨落；snap=直接到位。
	void UpdateGroundState(float deltaTime, bool snap);

	// 生成一个装着count个四边形的网格：每个四边形的4个顶点都在盒子里同一个随机点上(这个点就是粒子的随机种子)，位置全由材质算。
	UStaticMesh* BuildParticleMesh(int32 count, float boxSize, float heightScale, int32 seed);
	FParticleLayer CreateLayer(const TCHAR* name, UStaticMesh* mesh, UMaterialInterface* material, float boxSize, int32 sortPriority);
	UDecalComponent* CreateGroundDecal(const TCHAR* materialPath, TObjectPtr<UMaterialInstanceDynamic>& outMaterial);

	// 建一个只拍不透明物体深度的正交场景捕获(遮挡图和天空可见度图共用)；skeletalMeshes=拍不拍骨骼网格。
	USceneCaptureComponent2D* CreateDepthCapture(UTextureRenderTarget2D* target, float orthoWidth, bool skeletalMeshes);
	UTextureRenderTarget2D* CreateDepthTarget(int32 resolution);
	void CaptureOcclusion(const FVector& cameraLocation);
	void CaptureSky(int32 index, const FVector& cameraLocation);
	// 整张地图的地形图(每个格点的高度和平滑法线)，地形生成后不变，建一次。
	void BuildTerrainMap();

	// 以下都在自己的Tick里调，cameraLocation是这一帧的相机位置。
	void UpdateOcclusion(float deltaTime, const FVector& cameraLocation);
	void UpdateWaterLevels(const FVector& cameraLocation);
	void UpdateGround(const FVector& cameraLocation);
	void UpdateParticles(float deltaTime, const FVector& cameraLocation);
	void UpdateAudio(float deltaTime, const FVector& cameraLocation);
	void UpdateLightning(float deltaTime, const FVector& cameraLocation);
	void PlayThunder(float distance);
	UAudioComponent* CreateLoop(const TCHAR* soundPath);

	// 当前(已平滑)的天气状态，每帧向Core给的目标靠近。都是0~1。
	struct FWeatherState
	{
		float cloudiness = 0.f; // 云量
		float rain = 0.f;       // 雨的大小
		float snow = 0.f;       // 雪的大小
		float wind = 0.15f;     // 风力
	};
	FWeatherState current;
	// 太阳没被云挡住的比例(由云量算)：雨雪粒子"透出来的天光"里直射那部分乘它。
	float sunVisibility = 1.f;
	// 由current.wind算出来的树的风力倍数，雨雪斜飘也用它。
	float windStrength = 1.f;
	// 上次调UpdateWeather是第几帧：隔了几帧没调就直接到位。
	uint64 lastUpdateFrame = 0;
	bool bEverUpdated = false;

	bool bGenerated = false;
	bool bCloudParameterWarned = false;
	bool bCollectionWarned = false;

	// 地面状态(0~1)：潮湿、积水、积雪。由降雨/降雪强度推动，积累快、消退慢。
	float wetness = 0.f;
	float puddle = 0.f;
	float snowCover = 0.f;
	// 天气动画时间(秒，每3600秒回绕)。
	float weatherTime = 0.f;

	// 雨/雪在世界里累计落下的位移(cm)。按速度逐帧累加而不是速度×时间：风变了粒子不会跳。
	FVector rainTravel = FVector::ZeroVector;
	FVector snowTravel = FVector::ZeroVector;
	// 相机速度(平滑过)，雨丝的方向和长度按相对相机的速度算。
	// 观察目标(玩家操控的人或车)上一帧的位置和平滑过的速度：雨丝的方向和长度按"雨相对它的速度"算。
	// 不用相机位置：第三人称相机在摇臂上绕人转，转视角时相机自己的切向速度比雨的下落速度还大，雨丝方向会跟着乱变。
	FVector lastViewTargetLocation = FVector::ZeroVector;
	FVector viewTargetVelocity = FVector::ZeroVector;
	TWeakObjectPtr<AActor> lastViewTarget;
	bool bDarkWeather = false;

	// 遮挡图：中心(整数厘米)和拍摄相机的高度；有没有拍过；离下次定时重拍还有多久。
	FVector occlusionCenter = FVector::ZeroVector;
	bool bOcclusionValid = false;
	float occlusionTimer = 0.f;
	// 还没拍的图：第0位=遮挡图，第1~4位=四张天空可见度图。触发重拍时全部置上，之后一帧拍一张。
	uint8 captureQueue = 0;
	// 四张天空可见度图各自的拍摄相机位置(拍的时刻不同，各记各的)和有没有拍过。
	FVector skyCameraLocations[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	bool bSkyValid[4] = { false, false, false, false };
	FIntPoint terrainMapSize = FIntPoint::ZeroValue;

	// 水位图：相机周围一片地形格，每格存4个角"浪尖能到的高度"(基准水位+浪幅)；这里记(0,0)格的下标。
	FIntPoint waterGridOrigin = FIntPoint(MAX_int32, MAX_int32);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> weatherCollection;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDecalComponent>> groundDecals;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> groundMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMesh>> particleMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> particleComponents;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> particleMaterials;

	FParticleLayer rainNear;
	FParticleLayer rainFar;
	FParticleLayer splash;
	FParticleLayer snowNear;
	FParticleLayer snowFar;

	// 环境音：小雨、大雨、风、雪四个循环。sheltered=相机头顶有没有遮挡(0~1，平滑过)，隔一小会儿朝上打一条射线查一次。
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> rainLightAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> rainHeavyAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> windAudio;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> snowAudio;

	float sheltered = 0.f;
	bool bShelterHit = false;
	float shelterTimer = 0.f;

	// 闪电：一盏只在打闪时有亮度的方向光(1号大气光：照亮云层和场景，不投影)、一块立着的闪电面片、几条雷声。
	UPROPERTY(Transient)
	TObjectPtr<ADirectionalLight> lightningLight;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> lightningBolt;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> lightningMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> thunderNearSounds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> thunderFarSounds;

	// 正在响的雷声(遮挡变化时跟着变闷)。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> thunderPlaying;

	// 正在闪的那一道：已经闪了多久、总共多久、几下脉冲各自的时刻和强弱、整体亮度(按距离)。
	struct FLightningStrike
	{
		bool bActive = false;
		float age = 0.f;
		float duration = 0.f;
		float hold = 0.f;
		int32 pulseCount = 0;
		float pulseTime[4] = { 0.f, 0.f, 0.f, 0.f };
		float pulseStrength[4] = { 0.f, 0.f, 0.f, 0.f };
		float lux = 0.f;
		float boltScale = 1.f;
	};
	FLightningStrike strike;
	// 还在路上的雷声：再过多久到、是多远打的。
	struct FPendingThunder
	{
		float delay = 0.f;
		float distance = 0.f;
	};
	TArray<FPendingThunder> pendingThunder;
	float lightningTimer = -1.f; // 离下一道还有多久；<0=还没开始计
	// 画面当前的曝光系数(引擎自动曝光上一帧的结果)，不打闪时跟着读；闪的时候和刚闪完的半秒不读，免得闪光把自己越推越亮。
	TSharedPtr<class FForeverWeatherExposureProbe, ESPMode::ThreadSafe> exposureProbe;
	float calmExposure = 0.f;
	float calmDelay = 0.f;
	FRandomStream lightningRandom;

	UPROPERTY(Transient)
	TObjectPtr<UForeverTrailFrameworkComponent> trailFramework;
	bool bTrailBound = false;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> occlusionCapture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> occlusionTarget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneCaptureComponent2D>> skyCaptures;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> skyTargets;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> terrainMapTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> waterLevelTexture;

	UPROPERTY(Transient)
	TObjectPtr<AVolumetricCloud> volumetricCloud;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> cloudMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UForeverSkyFrameworkComponent> skyFramework;

	UPROPERTY(Transient)
	TObjectPtr<UForeverVegetationFrameworkComponent> vegetationFramework;

	UPROPERTY(Transient)
	TObjectPtr<UForeverWaterFrameworkComponent> waterFramework;
};
