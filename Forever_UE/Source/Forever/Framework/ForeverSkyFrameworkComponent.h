#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverSkyFrameworkComponent.generated.h"

class ADirectionalLight;
class ASkyAtmosphere;
class ASkyLight;
class AExponentialHeightFog;
class APostProcessVolume;
class AStaticMeshActor;
class UMaterialInstanceDynamic;
class Time;

// 昼夜循环：按游戏时钟驱动太阳/大气/雾/环境光/曝光，场景里没有对应Actor就程序化Spawn。
// 组件自己不开Tick，由AForeverFrameworkActor::Tick()每帧调UpdateSky。详见ForeverSkyFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverSkyFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverSkyFrameworkComponent();

	// 传入当前游戏时钟和纬度(度，北正南负，全局设置latitude)。日月星按纬度和日期走真实轨迹，见.md"太阳轨迹"。
	void UpdateSky(const Time& currentTime, float latitudeDegrees);

	// 当前这一帧用的曝光EV100(夜里=nightExposureEV，白天=referenceDayEV，黄昏黎明之间过渡)。
	// 世界空间的UI(比如识别名牌)乘的是固定亮度，要按曝光变化换算，见ForeverIdentifyComponent。
	float GetCurrentExposureEV() const { return currentExposureEV; }
	float GetReferenceDayEV() const { return referenceDayEV; }
	// 环境光(那盏不投影的补光)当前的照度(带颜色，lux)。水下后处理算水体散射的亮度时要把它加上：
	// 太阳/月光和天光材质能直接读引擎的值，这盏灯不是大气光，读不到，见ForeverWaterFrameworkComponent.md。
	FLinearColor GetAmbientIlluminance() const;

	// 全局后处理体积(没有时为空)，水下后处理等往它的Settings里加blendable，见ForeverWaterFrameworkComponent。
	APostProcessVolume* GetPostProcessVolume() const { return postProcessVolume; }

	// 天气对光照/雾的缩放，由UForeverWeatherFrameworkComponent每帧写入(已平滑)，晴天都是1，见.md。
	// lightScale乘在太阳(月光)强度上，天空、云、环境光都跟着它；地面上的直射光另外被云影挡掉(见cloudShadowStrength)。
	// sunVisibility(0~1)：太阳没被云挡住的比例，乘在太阳对体积雾的照亮上——地面的直射光被云影挡掉了，雾不跟着暗的话会比地面还亮，一片灰白。
	// overcast(0~1)：阴的程度，天光按它往overcastSkyTint偏(见那里)。
	void SetWeatherScales(float lightScale, float fogScale, float sunVisibility, float overcast) {
		weatherLightScale = lightScale;
		weatherFogScale = fogScale;
		weatherSunVisibility = sunVisibility;
		weatherOvercast = overcast;
	}

	// 云影有多实(0~1)：云把太阳挡住的地方，地面上的直射光被挡掉多少。1=完全按云的透光率，0=不挡。开局时写给太阳，见.cpp。
	UPROPERTY(EditAnywhere, Category = "Sky")
	float cloudShadowStrength = 1.f;

	// 阴天时天光的校正色：直射光被云挡掉以后只剩天光，而实时捕获的天空偏蓝(云上面的蓝天和大气散射)，地面会发蓝；
	// 真实的阴天光是中性的灰白。按阴的程度把天光往这个颜色偏，校正得轻(2026-12-23)：再重的话空旷处的雪会发黄。
	UPROPERTY(EditAnywhere, Category = "Sky")
	FLinearColor overcastSkyTint = FLinearColor(1.f, 0.94f, 0.86f);

	// ---- 夜晚随游戏时间变暗 ----
	// 下面所有"白天值/夜晚值"都按白天系数t(见.cpp DayFactor，0=深夜,1=白天)线性插值。数值按"月夜微亮"给，PIE里调。

	// 全局环境光(ambientLight)强度(lux)：夜里压到接近月光量级，留一点让轮廓可辨。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float dayAmbientLux = 300.f;

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float nightAmbientLux = 2.f;

	// 环境光颜色：白天、夜里、日出日落前后(暖色，过渡段正中最浓)。按白天系数插值。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	FLinearColor dayAmbientColor = FLinearColor(0.8f, 0.85f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	FLinearColor nightAmbientColor = FLinearColor(0.5f, 0.6f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	FLinearColor twilightAmbientColor = FLinearColor(1.0f, 0.7f, 0.5f);

	// 环境光强度单独的过渡时间(分钟)：日出前ambientNightSideMinutes开始亮、日出后ambientDaySideMinutes到满，日落对称
	// (日落前ambientDaySideMinutes开始暗、日落后ambientNightSideMinutes到底)。10/30时日出日落那一刻系数约0.16。只管强度，颜色仍按白天系数。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float ambientNightSideMinutes = 10.f;

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float ambientDaySideMinutes = 30.f;

	// 昼夜过渡的半宽(小时)：日出前后、日落前后各这么久，环境光颜色/曝光/雾/星星渐变(环境光强度见上面两个)。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float twilightHours = 1.f;

	// 自动曝光范围(EV100，项目开了ExtendDefaultLuminanceRange，EV越大画面越暗)：夜里Min=nightExposureEV，
	// Max不分昼夜都是dayExposureMaxEV(夜里不设上限，室内亮处才能自动压暗)。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float dayExposureMinEV = -10.f;

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float dayExposureMaxEV = 20.f;

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float nightExposureEV = 3.f;

	// 白天的参考曝光EV(识别名牌这类固定亮度的世界UI以它为基准换算)。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float referenceDayEV = 15.f;

	// Local Exposure暗部对比度：白天用项目ini里的0.8(提亮暗部)，夜里1.0(不额外提亮暗部)。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float dayLocalShadowContrast = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float nightLocalShadowContrast = 1.0f;

	// ---- 阴影缓存(见.md"光的方向分步") ----

	// 方向光(太阳/月亮)转过的角度超过"步长"才真正改灯的朝向：方向一变虚拟阴影贴图的缓存整张作废。
	// 步长=本值×sin²(高度角)，即影子末端每步在地上挪动不超过物体高度的这个弧度值(0.5度≈0.0087：30米的楼每步挪26厘米)。
	// 越接近地平线影子对方向越敏感，步长越小，贴着地平线时退化成每帧更新。设0就是每帧更新。
	UPROPERTY(EditAnywhere, Category = "Sky|Shadow")
	float shadowStepDegrees = 0.5f;
	// 阴影画质(sg.ShadowQuality)不高于这一档才分步：2=高。史诗(3)、电影(4)每帧跟着转(用户定)。
	static constexpr int32 kMaxSteppedShadowQuality = 2;

	// ---- 月亮和星空(见.md"夜空") ----

	// 满月高悬时的月光照度(lux)，实际值再乘sqrt(月相亮面比例)、月亮高度正弦和天气。太阳落山后由sunLight那盏方向光扮演。
	// 比真实月光(约0.3 lux)亮得多：夜里有2 lux环境光和曝光下限，真实值叠上去完全看不出来；12 lux时满月夜比无月夜亮约2~3档。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float moonLux = 9.f; // 2026-12-18 用户说月亮偏亮，12→9

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	FLinearColor moonLightColor = FLinearColor(0.75f, 0.82f, 1.0f);

	// 天上月亮圆盘的视直径(度)：真实约0.5度，游戏里放大一些更显眼。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float moonAngularDiameter = 1.5f;

	// 月亮圆盘的亮度(材质MoonBrightness)：夜里/白天，按白天系数插值；白天要大得多才在亮天空上看得见。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float nightMoonBrightness = 12.f; // 2026-12-18 用户说偏亮，20→12

	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float dayMoonBrightness = 3000.f;

	// 星星(含银河)亮度(材质StarBrightness)，乘夜晚系数(1-白天系数)，白天看不见。要和nightExposureEV一起调。
	UPROPERTY(EditAnywhere, Category = "Sky|Night")
	float starBrightness = 4.f; // 2026-12-18 用户说星空偏亮，8→4

private:
	// 幂等：六样东西各自独立检查，缺的先找关卡里现成的，找不到再Spawn。
	void EnsureSkyGenerated();

	void UpdateSunLight();
	void UpdateSkyAtmosphere();
	void UpdateHeightFog();
	void UpdatePostProcess();
	void UpdateAmbientLight();
	// 天穹(星空+月亮+大气)：材质参数每帧按时刻、月相写入。
	void UpdateNightSky();

	// 月相和日月方向，UpdateSky开头按游戏日期+时刻算好，几个Update*共用。
	float moonPhase = 0.f;           // 0=新月，0.5=满月
	FVector sunDirection = FVector::DownVector;  // 从地面指向太阳/月亮的单位向量
	FVector moonDirection = FVector::UpVector;
	FVector starAxisX = FVector::XAxisVector; // 天球坐标系的三个轴在世界里的方向(Z=北天极)，星图按它取样
	FVector starAxisY = FVector::YAxisVector;
	FVector starAxisZ = FVector::ZAxisVector;
	float sunriseHour = 6.f, sunsetHour = 18.f; // 当天日出日落(钟点)，极昼极夜时没意义
	bool bMoonLight = false;         // 这一帧sunLight是不是在扮演月光

	// 按步长改方向光朝向(见shadowStepDegrees)。日月切换(moon变了)时立刻对齐；跳时间、读档这种大跳变自然超过步长。
	void ApplyLightDirection(const FVector& direction, bool moon);
	FVector appliedLightDirection = FVector::ZeroVector; // 上次真正设到灯上的方向(从地面指向光源)，零向量=还没设过
	bool bAppliedMoon = false;

	// 当前帧曝光EV，UpdatePostProcess写，GetCurrentExposureEV读。
	float currentExposureEV = 15.f;
	float currentDayFactor = 1.f;
	float currentAmbientFactor = 1.f; // 环境光强度的系数，0=夜里，1=白天，过渡时间和白天系数不同
	float currentSunLux = 0.f;
	float currentAmbientLux = 0.f;

	float weatherLightScale = 1.f;
	float weatherFogScale = 1.f;
	float weatherSunVisibility = 1.f;
	float weatherOvercast = 0.f;

	UPROPERTY()
	TObjectPtr<ADirectionalLight> sunLight;

	// 不投影的全局环境光，让封闭室内不至于全黑，见.md。
	UPROPERTY()
	TObjectPtr<ADirectionalLight> ambientLight;

	UPROPERTY()
	TObjectPtr<ASkyAtmosphere> skyAtmosphere;

	// 不手动改强度：Movable+实时捕获，跟着SkyAtmosphere的亮度走。
	UPROPERTY()
	TObjectPtr<ASkyLight> skyLight;

	UPROPERTY()
	TObjectPtr<AExponentialHeightFog> heightFog;

	UPROPERTY()
	TObjectPtr<APostProcessVolume> postProcessVolume;

	// 天穹：引擎自带天空球网格+M_NightSky(作为天空)。资产缺失时只警告一次，天空照旧由SkyAtmosphere直接画。
	UPROPERTY()
	TObjectPtr<AStaticMeshActor> skyDome;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> skyDomeMaterial;

	bool bSkyDomeTried = false;
};
