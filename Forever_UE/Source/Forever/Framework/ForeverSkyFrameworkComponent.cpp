#include "Framework/ForeverSkyFrameworkComponent.h"

#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
// ASkyAtmosphere这个Actor类本身就声明在Components/SkyAtmosphereComponent.h里
// (没有独立的Engine/SkyAtmosphere.h)，和USkyAtmosphereComponent共用一个头文件。
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/DateTime.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

#include "common/daylight.h"
#include "common/utility.h"

UForeverSkyFrameworkComponent::UForeverSkyFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

namespace {
	// 引擎的SM_SkySphere复制到/Game/Asset下的一份：引擎内容运行时按路径加载不会被打包(2026-12-17打包版没有天穹)。
	const TCHAR* kSkyDomeMeshPath = TEXT("/Game/Asset/Core/Sky/Mesh/SM_SkyDome.SM_SkyDome");
	const TCHAR* kSkyDomeMaterialPath = TEXT("/Game/Asset/Core/Sky/Material/M_NightSky.M_NightSky");
	constexpr float kSkyDomeRadius = 5000000.f; // cm，50km
	constexpr double kSynodicMonthDays = 29.530589;
	// 2000-01-06 18:14(UTC)新月距公元元年的天数，FDateTime刻度。
	const double kNewMoonEpochDays = FDateTime(2000, 1, 6, 18, 14).GetTicks() / static_cast<double>(ETimespan::TicksPerDay);
	constexpr float kMoonOrbitTilt = 5.f; // 度

	constexpr double kObliquity = 23.44 * PI / 180.0;    // 黄赤交角
	constexpr double kMoonInclination = 5.14 * PI / 180.0; // 月球轨道对黄道的倾角(新月时不正好挡住太阳)
	constexpr float kSunMaxIntensity = 100000.0f;          // 太阳直射的照度上限，lux
	// 太阳落到地平线下这么多(高度正弦，约6度=民用晨昏蒙影)以内，灯还当太阳：大气按透射率衰减它，地面照不到直射光，
	// 高空大气还亮着，有晚霞/曙光。再往下才改扮月光，月光在接下来的同样一段里渐入。
	constexpr float kTwilightSinAlt = 0.1f;

	// 天球上的一点(赤纬decl、时角hour，弧度)在纬度lat(弧度)的地平坐标里的方向，换成世界坐标：东+X、北-Y、上+Z
	// (本项目+Y=南，见Core/map/map.md)。时角0=正南(北半球)当空，负=东边还没到正中。
	FVector CelestialToWorld(double lat, double decl, double hour) {
		const double east = -FMath::Cos(decl) * FMath::Sin(hour);
		const double north = FMath::Sin(decl) * FMath::Cos(lat) - FMath::Cos(decl) * FMath::Sin(lat) * FMath::Cos(hour);
		const double up = FMath::Sin(decl) * FMath::Sin(lat) + FMath::Cos(decl) * FMath::Cos(lat) * FMath::Cos(hour);
		return FVector(east, -north, up);
	}

	float SmoothStep01(float x) {
		x = FMath::Clamp(x, 0.f, 1.f);
		return x * x * (3.f - 2.f * x);
	}
}

void UForeverSkyFrameworkComponent::EnsureSkyGenerated() {
	UWorld* world = GetWorld();
	if (!world) return;

	if (!sunLight) {
		sunLight = Cast<ADirectionalLight>(UGameplayStatics::GetActorOfClass(world, ADirectionalLight::StaticClass()));
		if (!sunLight) sunLight = world->SpawnActor<ADirectionalLight>();
		if (sunLight) {
			// 坑：代码Spawn出来的DirectionalLight默认Static，运行时改旋转不会重新渲染(太阳纹丝不动)，必须显式Movable。
			if (UDirectionalLightComponent* sunComponent = Cast<UDirectionalLightComponent>(sunLight->GetLightComponent())) {
				sunComponent->SetMobility(EComponentMobility::Movable);
				// 两个DirectionalLight的ForwardShadingPriority默认都是0会触发引擎竞争警告，太阳必须赢，ambientLight保持0。
				sunComponent->SetForwardShadingPriority(1);
				// 云影：云把太阳挡住的地方，地面上的直射光按云的透光率变暗(引擎按体积云算一张云影图)。
				// 云量一多直射光自己就暗下去、影子变淡，而天空和云仍按太阳的强度被照亮——环境光来自实时捕获的天空，不跟着暗。
				sunComponent->bCastCloudShadows = true;
				sunComponent->CloudShadowStrength = cloudShadowStrength;
				sunComponent->CloudShadowOnSurfaceStrength = 1.f;
				// 云影图的开销：引擎默认512×512、每条光线16个采样、盖住相机周围150公里，本项目的云材质下每帧约3毫秒(2026-12-23实测)。
				// 改成256×256、8个采样、只盖15公里(地图最大也就10公里见方)：像素反而更细(约120米一个，默认是590米)，开销降到八分之一。
				sunComponent->CloudShadowMapResolutionScale = 0.5f;
				sunComponent->CloudShadowRaySampleCountScale = 0.5f;
				sunComponent->CloudShadowExtent = 15.f;
				sunComponent->MarkRenderStateDirty();
			}
		}
	}
	if (!ambientLight) {
		// 不找关卡里现成的，直接Spawn。
		ambientLight = world->SpawnActor<ADirectionalLight>();
		if (ambientLight) {
			if (UDirectionalLightComponent* ambientComponent =
				Cast<UDirectionalLightComponent>(ambientLight->GetLightComponent())) {
				// 同上的Static坑：场景是运行时生成、没烘焙过光照，Static灯光可能根本不生效。
				ambientComponent->SetMobility(EComponentMobility::Movable);
				// 关键：关阴影，光才会穿透墙体/天花板均匀照到所有表面(SkyLight按可见天空算贡献，封闭室内照不到)。
				ambientComponent->SetCastShadows(false);
				// 初始值用白天强度，之后UpdateAmbientLight()每帧按时间插值。
				ambientComponent->SetIntensity(dayAmbientLux);
				ambientComponent->SetLightColor(FLinearColor(0.8f, 0.85f, 1.0f)); // 偏冷调中性光
				// 退出大气/云层的"谁是太阳"竞争，只认sunLight。
				ambientComponent->SetAtmosphereSunLight(false);
			}
			// 朝向无关紧要(无阴影，只影响不同法线朝向面的亮度比例)。
			ambientLight->SetActorRotation(FRotator(-45.0f, 0.0f, 0.0f));
		}
	}
	if (!skyAtmosphere) {
		skyAtmosphere = Cast<ASkyAtmosphere>(UGameplayStatics::GetActorOfClass(world, ASkyAtmosphere::StaticClass()));
		if (!skyAtmosphere) skyAtmosphere = world->SpawnActor<ASkyAtmosphere>();
	}
	if (!skyLight) {
		skyLight = Cast<ASkyLight>(UGameplayStatics::GetActorOfClass(world, ASkyLight::StaticClass()));
		if (!skyLight) skyLight = world->SpawnActor<ASkyLight>();
		// 运行时程序化生成的场景要用可移动+实时捕获的SkyLight，它才会跟着SkyAtmosphere变亮变暗；
		// 关卡里手放的SkyLight同样套用(Static的捕获停在编辑器里的状态，夜里会一直漏白天的光)。
		if (skyLight) {
			if (USkyLightComponent* skyComponent = skyLight->GetLightComponent()) {
				skyComponent->SetMobility(EComponentMobility::Movable);
				skyComponent->SetRealTimeCaptureEnabled(true);
			}
		}
	}
	if (!heightFog) {
		heightFog = Cast<AExponentialHeightFog>(UGameplayStatics::GetActorOfClass(world, AExponentialHeightFog::StaticClass()));
		if (!heightFog) heightFog = world->SpawnActor<AExponentialHeightFog>();
		// 默认只走便宜的非体积雾，要光束/自阴影的体积感必须显式开bEnableVolumetricFog。
		if (heightFog) {
			if (UExponentialHeightFogComponent* fogComponent =
				heightFog->GetComponentByClass<UExponentialHeightFogComponent>()) {
				fogComponent->bEnableVolumetricFog = true;
			}
		}
	}
	if (!postProcessVolume) {
		postProcessVolume = Cast<APostProcessVolume>(UGameplayStatics::GetActorOfClass(world, APostProcessVolume::StaticClass()));
		if (!postProcessVolume) postProcessVolume = world->SpawnActor<APostProcessVolume>();
		if (postProcessVolume) {
			// 没有编辑器摆好的包围盒，必须整个世界生效；关卡里手放的也一样处理——夜晚曝光必须全图一致。
			postProcessVolume->bUnbound = true;
			// 优先级比关卡里其它后处理体积高，曝光以这里为准。
			postProcessVolume->Priority = 100.f;
			// override开关程序Spawn/复用都必须显式打开，否则UpdatePostProcess里的赋值无效。
			FPostProcessSettings& settings = postProcessVolume->Settings;
			settings.bOverride_AutoExposureMinBrightness = true;
			settings.bOverride_AutoExposureMaxBrightness = true;
			settings.bOverride_LocalExposureShadowContrastScale = true;
			// Lumen的刷新速度不在这里覆盖，跟着画质档位走(2026-12-19，原来写死3，见OPTIMIZATION.md)；关卡里手放的体积如果开过也关掉。
			settings.bOverride_LumenSceneLightingUpdateSpeed = false;
			settings.bOverride_LumenFinalGatherLightingUpdateSpeed = false;
		}
	}
	if (!skyDome && !bSkyDomeTried) {
		// 天穹只试一次：资产缺了就警告并放弃，天空照旧由SkyAtmosphere直接画(只是没有星星月亮)。
		bSkyDomeTried = true;
		UStaticMesh* mesh = LoadObject<UStaticMesh>(nullptr, kSkyDomeMeshPath);
		UMaterialInterface* material = LoadObject<UMaterialInterface>(nullptr, kSkyDomeMaterialPath);
		if (!mesh || !material) {
			UE_LOG(LogTemp, Warning, TEXT("UForeverSkyFrameworkComponent: night sky assets missing (%s / %s), no stars or moon."),
				kSkyDomeMeshPath, kSkyDomeMaterialPath);
		}
		else {
			// 半径50km，放在原点就把整张地图(最大约10km见方)和云层都包在里面；方向相关的东西(大气、星星、月亮)
			// 材质都按视线方向算，和天穹多大、在哪无关。
			const float radius = FMath::Max(mesh->GetBounds().SphereRadius, 1.f);
			FActorSpawnParameters params;
			params.ObjectFlags |= RF_Transient;
			skyDome = world->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, params);
			if (skyDome) {
				UStaticMeshComponent* dome = skyDome->GetStaticMeshComponent();
				dome->SetMobility(EComponentMobility::Movable);
				dome->SetStaticMesh(mesh);
				skyDome->SetActorScale3D(FVector(kSkyDomeRadius / radius));
				dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				dome->SetCastShadow(false);
				dome->bAffectDistanceFieldLighting = false;
				dome->SetAffectDynamicIndirectLighting(false); // 不进Lumen场景
				dome->SetVisibleInRayTracing(false);
				dome->SetReceivesDecals(false);
				dome->SetCanEverAffectNavigation(false);
				skyDomeMaterial = UMaterialInstanceDynamic::Create(material, this);
				for (int32 i = 0; i < FMath::Max(1, dome->GetNumMaterials()); i++) dome->SetMaterial(i, skyDomeMaterial);
			}
		}
	}
}

void UForeverSkyFrameworkComponent::UpdateSky(const Time& currentTime, float latitudeDegrees) {
	EnsureSkyGenerated();

	const double hours = currentTime.GetHour() + currentTime.GetMinute() / 60.0 + currentTime.GetSecond() / 3600.0 + currentTime.GetMillisecond() / 3600000.0;
	// 日月星的位置全由纬度+游戏日期+时刻算出，不用存档。天数从公元元年起(FDateTime刻度)，日期不合法时按1月1日。
	double days = hours / 24.0;
	if (FDateTime::Validate(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay(), 0, 0, 0, 0)) {
		const FDateTime date(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay());
		days += static_cast<double>(date.GetTicks() / ETimespan::TicksPerDay);
	}
	const double lat = FMath::DegreesToRadians(FMath::Clamp<double>(latitudeDegrees, -90.0, 90.0));

	// 太阳的黄经、赤纬和日出日落在Core里算(路灯、室内灯也用同一份)，见Core/common/daylight.md。
	// 时角=(钟点-12)×15度，钟点就当太阳时(不做时差修正)。赤经近似取黄经，用来定星空的恒星时。
	const Daylight::Sun sun = Daylight::Compute(currentTime, latitudeDegrees);
	const double sunLongitude = sun.longitude, sunDecl = sun.declination;
	const double sunHour = 2.0 * PI * (hours - 12.0) / 24.0;
	sunDirection = CelestialToWorld(lat, sunDecl, sunHour);

	sunriseHour = sun.sunrise;
	sunsetHour = sun.sunset;
	// 白天/环境光系数直接按太阳高度(不是按日出日落钟点)：太阳时角每小时15度，原时间窗换成角度窗。
	// 这样进入/离开极昼极夜时太阳还在地平线上缓缓升降，系数连续变化，不会从1跳到0或从0跳到1。
	const float altitudeDegrees = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(sunDirection.Z, -1.f, 1.f)));
	const float dayWindowDegrees = FMath::Max(0.1f, twilightHours) * 15.f;
	const float day = SmoothStep01((altitudeDegrees + dayWindowDegrees) / (2.f * dayWindowDegrees));
	// 环境光强度：日出前ambientNightSideMinutes到日出后ambientDaySideMinutes的非对称窗口。
	const float nightSideDegrees = FMath::Max(0.f, ambientNightSideMinutes) * 0.25f;
	const float ambientWindowDegrees = FMath::Max(0.01f, nightSideDegrees + FMath::Max(0.f, ambientDaySideMinutes) * 0.25f);
	const float ambient = SmoothStep01((altitudeDegrees + nightSideDegrees) / ambientWindowDegrees);
	currentDayFactor = day;
	currentAmbientFactor = ambient;

	// 月相：朔望月29.53天，以2000-01-06 18:14的新月为起点。月亮的黄经比太阳超前月相×一圈(满月在对面)，再加轨道倾角带来的黄纬；
	// 时角比太阳落后月相×一圈(满月半夜在正中)。所以冬天的满月挂得高、夏天的低。
	moonPhase = static_cast<float>(FMath::Frac((days - kNewMoonEpochDays) / kSynodicMonthDays));
	const double moonLongitude = sunLongitude + 2.0 * PI * moonPhase;
	const double moonLatitude = kMoonInclination * FMath::Sin(moonLongitude);
	const double moonDecl = FMath::Asin(FMath::Sin(moonLatitude) * FMath::Cos(kObliquity)
		+ FMath::Cos(moonLatitude) * FMath::Sin(kObliquity) * FMath::Sin(moonLongitude));
	moonDirection = CelestialToWorld(lat, moonDecl, sunHour - 2.0 * PI * moonPhase);

	// 星空：天球坐标系的三个轴在世界里的方向。Z=北天极(正北方、仰角=纬度)，X=赤经0点(时角=地方恒星时=太阳时角+太阳赤经)。
	const double siderealHour = sunHour + sunLongitude;
	starAxisZ = CelestialToWorld(lat, PI / 2.0, 0.0);
	starAxisX = CelestialToWorld(lat, 0.0, siderealHour);
	starAxisY = CelestialToWorld(lat, 0.0, siderealHour - PI / 2.0);

	UpdateSunLight();
	UpdateSkyAtmosphere();
	UpdateHeightFog();
	UpdatePostProcess();
	UpdateAmbientLight();
	UpdateNightSky();
}

namespace {
	// 按高度正弦从关键帧里HSV插值(高度从低到高排好)。
	FLinearColor ColorByAltitude(float sinAlt, const TArray<TPair<float, FLinearColor>>& keys) {
		if (sinAlt <= keys[0].Key) return keys[0].Value;
		for (int32 i = 0; i + 1 < keys.Num(); i++) {
			if (sinAlt <= keys[i + 1].Key) {
				return FLinearColor::LerpUsingHSV(keys[i].Value, keys[i + 1].Value, (sinAlt - keys[i].Key) / (keys[i + 1].Key - keys[i].Key));
			}
		}
		return keys.Last().Value;
	}
}

void UForeverSkyFrameworkComponent::UpdateSunLight() {
	if (!sunLight) return;

	UDirectionalLightComponent* sunComponent = Cast<UDirectionalLightComponent>(sunLight->GetLightComponent());
	if (!sunComponent) return;

	// 太阳落到地平线下约6度(kTwilightSinAlt)以后，这盏灯改扮月光(不另加一盏投影方向光，阴影开销不翻倍)：朝向转到月亮，
	// 强度=月光照度×月相亮面比例×月亮高度正弦×天气，颜色偏冷。太阳在6度以内时强度从满渐到0、月光在6~11度之间从0渐入，
	// 切换那一刻两边强度都是0，阴影方向不跳；日出前反过来。大气和体积云跟着这盏灯，夜空和云被月光照成暗蓝色。
	const float sunSinAlt = sunDirection.Z;
	bMoonLight = sunSinAlt <= -kTwilightSinAlt;
	if (bMoonLight) {
		// 亮面比例开平方：娥眉月、上下弦月也有明显的月光，只有新月前后几天真黑。
		const float illuminated = FMath::Sqrt(0.5f * (1.f - FMath::Cos(2.f * PI * moonPhase)));
		const float nightWeight = SmoothStep01((-sunSinAlt - kTwilightSinAlt) / kTwilightSinAlt);
		ApplyLightDirection(moonDirection, true);
		currentSunLux = moonLux * illuminated * FMath::Max(0.f, moonDirection.Z) * nightWeight * weatherLightScale;
		sunComponent->SetIntensity(currentSunLux);
		sunComponent->SetVolumetricScatteringIntensity(weatherSunVisibility);
		sunComponent->SetLightColor(moonLightColor);
		return;
	}
	ApplyLightDirection(sunDirection, false);
	// 照度不按高度打折：贴地平线时的变暗、变红交给大气透射率(大气光源会按穿过大气的透射率衰减，太阳在地平线下时地面照不到)。
	// 只在地平线下0~6度里渐到0，接着换月光。
	currentSunLux = SmoothStep01((sunSinAlt + kTwilightSinAlt) / kTwilightSinAlt) * kSunMaxIntensity * weatherLightScale;
	sunComponent->SetIntensity(currentSunLux);
	// 体积雾被太阳照亮的程度跟着"太阳露出来多少"走(轻量更新，不重建灯光)。
	sunComponent->SetVolumetricScatteringIntensity(weatherSunVisibility);

	// 颜色按太阳高度：贴着地平线橙红，高度正弦0.35以上接近白色(和纬度、季节无关，只看太阳多高)。
	static const TArray<TPair<float, FLinearColor>> colorByAltitude = {
		{0.00f, FLinearColor(1.0f, 0.45f, 0.15f)},
		{0.06f, FLinearColor(1.0f, 0.6f, 0.3f)},
		{0.15f, FLinearColor(1.0f, 0.8f, 0.6f)},
		{0.35f, FLinearColor(1.0f, 0.95f, 0.9f)},
	};
	sunComponent->SetLightColor(ColorByAltitude(sunSinAlt, colorByAltitude));
}

void UForeverSkyFrameworkComponent::ApplyLightDirection(const FVector& direction, bool moon) {
	if (!sunLight) return;
	// 只在阴影画质"高"及以下分步(用户定，2026-12-19)：史诗、电影每帧跟着转。画质组sg.ShadowQuality：0低 1中 2高 3史诗 4电影。
	static IConsoleVariable* shadowQuality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"));
	const bool bStep = shadowQuality && shadowQuality->GetInt() <= kMaxSteppedShadowQuality;
	if (bStep && !appliedLightDirection.IsZero() && moon == bAppliedMoon) {
		// 步长=ε×sin²(高度角)：高h的物体影子长h/tan(高度角)，方向转δ时影子末端最多挪h·δ/sin²(高度角)。
		const double sinAlt = FMath::Max(0.0, direction.Z);
		const double step = FMath::DegreesToRadians(static_cast<double>(FMath::Max(0.f, shadowStepDegrees))) * sinAlt * sinAlt;
		// 夹角用atan2(|a×b|, a·b)，小角度下比acos(点积)准。
		const double angle = FMath::Atan2(FVector::CrossProduct(appliedLightDirection, direction).Size(),
			FVector::DotProduct(appliedLightDirection, direction));
		if (angle <= step) return;
	}
	sunLight->SetActorRotation((-direction).Rotation());
	appliedLightDirection = direction;
	bAppliedMoon = moon;
}

void UForeverSkyFrameworkComponent::UpdateSkyAtmosphere() {
	if (!skyAtmosphere) return;

	USkyAtmosphereComponent* atmosphereComponent = skyAtmosphere->GetComponent();
	if (atmosphereComponent) {
		// 按这一帧sunLight的实际强度(夜里是月光)算，夜里落到下限0.1。
		atmosphereComponent->SetMultiScatteringFactor(FMath::Clamp(currentSunLux / 50000.0f, 0.1f, 1.0f));
	}
}

void UForeverSkyFrameworkComponent::UpdateHeightFog() {
	if (!heightFog) return;

	UExponentialHeightFogComponent* fogComponent =
		heightFog->GetComponentByClass<UExponentialHeightFogComponent>();
	if (fogComponent) {
		// 夜间雾比白天浓：夜里0.08，白天0.05，按白天系数过渡。
		float fogDensity = FMath::Lerp(0.08f, 0.05f, currentDayFactor);
		// 整体浓度在原值基础上再减半。
		constexpr float kFogDensityScale = 0.5f;
		fogComponent->SetFogDensity(fogDensity * kFogDensityScale * weatherFogScale);
		// 起始距离之内不起雾（100m）。
		constexpr float kFogStartDistance = 10000.0f; // cm
		fogComponent->SetStartDistance(kFogStartDistance);
		fogComponent->SetVolumetricFogStartDistance(kFogStartDistance);
	}
}

void UForeverSkyFrameworkComponent::UpdatePostProcess() {
	if (!postProcessVolume) return;

	const float t = currentDayFactor;
	FPostProcessSettings& settings = postProcessVolume->Settings;
	settings.AutoExposureMinBrightness = FMath::Lerp(nightExposureEV, dayExposureMinEV, t);
	settings.AutoExposureMaxBrightness = dayExposureMaxEV;
	settings.LocalExposureShadowContrastScale = FMath::Lerp(nightLocalShadowContrast, dayLocalShadowContrast, t);
	currentExposureEV = FMath::Lerp(nightExposureEV, referenceDayEV, t);
}

void UForeverSkyFrameworkComponent::UpdateAmbientLight() {
	if (!ambientLight) return;

	if (UDirectionalLightComponent* ambientComponent = Cast<UDirectionalLightComponent>(ambientLight->GetLightComponent())) {
		// 天光(实时捕获的天空)：阴天往校正色偏，见overcastSkyTint。
		if (skyLight && skyLight->GetLightComponent()) {
			skyLight->GetLightComponent()->SetLightColor(FMath::Lerp(FLinearColor::White, overcastSkyTint, FMath::Clamp(weatherOvercast, 0.f, 1.f)));
		}
		// 跟着天气的光照倍数走：亮的阴天比晴天还亮一点，乌云压顶时暗下去(2026-12-23以前只吃一半)。
		currentAmbientLux = FMath::Lerp(nightAmbientLux, dayAmbientLux, currentAmbientFactor) * weatherLightScale;
		ambientComponent->SetIntensity(currentAmbientLux);
		// 颜色：夜里偏蓝、白天中性，日出日落前后(白天系数0.5附近)混进暖色。
		const float twilight = 1.f - FMath::Abs(2.f * currentDayFactor - 1.f);
		// 按RGB线性插值：按色相插值从蓝过渡到橙会经过紫红。
		const FLinearColor base = FMath::Lerp(nightAmbientColor, dayAmbientColor, currentDayFactor);
		ambientComponent->SetLightColor(FMath::Lerp(base, twilightAmbientColor, 0.6f * twilight));
	}
}

void UForeverSkyFrameworkComponent::UpdateNightSky() {
	if (!skyDomeMaterial) return;

	const float day = currentDayFactor;
	// 星星只在日落以后才出来(白天系数0.5=日出/日落)，日落后一小时到满。
	skyDomeMaterial->SetScalarParameterValue(TEXT("NightFactor"), SmoothStep01(1.f - 2.f * day));
	skyDomeMaterial->SetScalarParameterValue(TEXT("StarBrightness"), starBrightness);
	skyDomeMaterial->SetVectorParameterValue(TEXT("StarAxisX"), FLinearColor(starAxisX));
	skyDomeMaterial->SetVectorParameterValue(TEXT("StarAxisY"), FLinearColor(starAxisY));
	skyDomeMaterial->SetVectorParameterValue(TEXT("StarAxisZ"), FLinearColor(starAxisZ));
	skyDomeMaterial->SetVectorParameterValue(TEXT("MoonDirection"), FLinearColor(moonDirection));
	skyDomeMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(sunDirection));
	skyDomeMaterial->SetScalarParameterValue(TEXT("MoonAngularRadius"), FMath::DegreesToRadians(moonAngularDiameter * 0.5f));
	skyDomeMaterial->SetScalarParameterValue(TEXT("MoonBrightness"), FMath::Lerp(nightMoonBrightness, dayMoonBrightness, day));
	// 夜里0号大气光是月光，它的圆盘会画在月亮位置，关掉，月亮由材质按月面贴图和月相画。
	skyDomeMaterial->SetScalarParameterValue(TEXT("SunDiskScale"), bMoonLight ? 0.f : 1.f);
}

FLinearColor UForeverSkyFrameworkComponent::GetAmbientIlluminance() const
{
	FLinearColor total = FLinearColor::Black;
	if (ambientLight) {
		if (const ULightComponent* ambientComponent = ambientLight->GetLightComponent()) {
			total = ambientComponent->GetLightColor() * currentAmbientLux;
		}
	}
	// A=太阳没被云挡住的比例：水面材质算"水体被照得多亮"时直射那部分要乘它(引擎的云影只作用在正常受光的表面上)。
	total.A = weatherSunVisibility;
	return total;
}
