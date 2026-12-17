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
#include "Kismet/GameplayStatics.h"

#include "common/utility.h"

UForeverSkyFrameworkComponent::UForeverSkyFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

namespace {
	const TCHAR* kSkyDomeMeshPath = TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere");
	const TCHAR* kSkyDomeMaterialPath = TEXT("/Game/Asset/Sky/Material/M_NightSky.M_NightSky");
	constexpr float kSkyDomeRadius = 5000000.f; // cm，50km
	constexpr double kSynodicMonthDays = 29.530589;
	constexpr double kTropicalYearDays = 365.2422;
	// 2000-01-06 18:14(UTC)新月距公元元年的天数，FDateTime刻度。
	const double kNewMoonEpochDays = FDateTime(2000, 1, 6, 18, 14).GetTicks() / static_cast<double>(ETimespan::TicksPerDay);
	constexpr float kMoonOrbitTilt = 5.f; // 度

	// 太阳方向光的俯仰角：每天从90度(0点，光朝上照=太阳在正下方)转到-270度，正午是-90度(光朝下照=太阳在天顶)。
	float SunPitch(float chronode) {
		return FMath::Lerp(90.0f, -270.0f, chronode);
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
			settings.bOverride_LumenSceneLightingUpdateSpeed = true;
			settings.LumenSceneLightingUpdateSpeed = lumenSceneLightingUpdateSpeed;
			settings.bOverride_LumenFinalGatherLightingUpdateSpeed = true;
			settings.LumenFinalGatherLightingUpdateSpeed = lumenFinalGatherUpdateSpeed;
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

void UForeverSkyFrameworkComponent::UpdateSky(const Time& currentTime) {
	EnsureSkyGenerated();

	float chronode = (currentTime.GetHour() * 3600.f + currentTime.GetMinute() * 60.f +
		currentTime.GetSecond() + currentTime.GetMillisecond() / 1000.f) / (24.f * 3600.f);

	// 日月星的位置全由游戏日期+时刻算出，不用存档。
	// 天数：从公元元年起(FDateTime的刻度)，日期不合法时当0天。
	double days = chronode;
	if (FDateTime::Validate(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay(), 0, 0, 0, 0)) {
		days += static_cast<double>(FDateTime(currentTime.GetYear(), currentTime.GetMonth(), currentTime.GetDay()).GetTicks() / ETimespan::TicksPerDay);
	}
	// 月相：朔望月29.53天，以2000-01-06 18:14的新月为起点。
	moonPhase = static_cast<float>(FMath::Frac((days - kNewMoonEpochDays) / kSynodicMonthDays));
	// 太阳在这个游戏里每天绕Y轴转一圈(东升西落、正午过天顶)；月亮在同一个转动里落后太阳 月相×一圈(满月正好在对面)，
	// 轨道再绕X轴倾斜5度，新月时不会正好挡住太阳。星空每天也绕Y轴转一圈，每年多转一圈(恒星日比太阳日短)。
	sunDirection = -FRotator(SunPitch(chronode), 0.f, 0.f).Vector();
	moonDirection = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(kMoonOrbitTilt))
		.RotateVector(-FRotator(SunPitch(chronode) + 360.f * moonPhase, 0.f, 0.f).Vector());
	starAngle = 2.0 * PI * (FMath::Frac(chronode) + FMath::Frac(FMath::FloorToDouble(days) / kTropicalYearDays));

	UpdateSunLight(chronode);
	UpdateSkyAtmosphere(chronode);
	UpdateHeightFog(chronode);
	UpdatePostProcess(chronode);
	UpdateAmbientLight(chronode);
	UpdateNightSky(chronode);
}

namespace {
	// 太阳光强度系数(0~1) = relu(-cos(2π·chronode)) = 太阳仰角的正弦：6/18点在地平线，地平线以下恰好为0。
	float SunIntensityFactor(float chronode) {
		return FMath::Max(0.0f, -FMath::Cos(2.0f * PI * chronode));
	}

	constexpr float kSunMaxIntensity = 100000.0f; // 正午直射光，lux

	// 白天系数t(0=深夜,1=白天)：太阳高度正弦在0.03~0.35之间smoothstep。区间必须在日出(sinAlt=0)之后，
	// 否则破晓前曝光/环境光先亮起来；黄昏对称。
	float DayFactor(float chronode) {
		const float sinAlt = -FMath::Cos(2.0f * PI * chronode);
		const float t = FMath::Clamp((sinAlt - 0.03f) / 0.32f, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
}

void UForeverSkyFrameworkComponent::UpdateSunLight(float chronode) {
	if (!sunLight) return;

	UDirectionalLightComponent* sunComponent = Cast<UDirectionalLightComponent>(sunLight->GetLightComponent());
	if (!sunComponent) return;

	// 太阳落到地平线以下，这盏灯改扮月光(不另加一盏投影方向光，阴影开销不翻倍)：朝向转到月亮，强度=月光照度×月相亮面比例
	// ×月亮高度正弦×天气，颜色偏冷。月光在太阳落下去一点之后才渐入(nightWeight)，切换那一刻两边强度都是0，阴影方向不跳；
	// 日出前反过来。大气和体积云跟着这盏灯，夜空和云被月光照成暗蓝色。
	const float sunSinAlt = sunDirection.Z;
	bMoonLight = sunSinAlt <= 0.f;
	if (bMoonLight) {
		// 亮面比例开平方：娥眉月、上下弦月也有明显的月光，只有新月前后几天真黑。
		const float illuminated = FMath::Sqrt(0.5f * (1.f - FMath::Cos(2.f * PI * moonPhase)));
		const float nightWeight = SmoothStep01(-sunSinAlt / 0.1f);
		sunLight->SetActorRotation((-moonDirection).Rotation());
		currentSunLux = moonLux * illuminated * FMath::Max(0.f, moonDirection.Z) * nightWeight * weatherLightScale;
		sunComponent->SetIntensity(currentSunLux);
		sunComponent->SetLightColor(moonLightColor);
		return;
	}
	sunLight->SetActorRotation(FRotator(SunPitch(chronode), 0.0f, 0.0f));
	currentSunLux = SunIntensityFactor(chronode) * kSunMaxIntensity * weatherLightScale;
	sunComponent->SetIntensity(currentSunLux);

	// 颜色关键帧分段插值(HSV)；0.3~0.7正午平台，首尾同为夜间色，跨午夜连续。
	static const TArray<TPair<float, FLinearColor>> colorKeyframes = {
		{0.00f, FLinearColor(0.5f, 0.5f, 0.8f)},  // 夜间
		{0.15f, FLinearColor(1.0f, 0.5f, 0.2f)},  // 凌晨/清晨朝霞
		{0.25f, FLinearColor(1.0f, 0.7f, 0.3f)},  // 清晨过渡
		{0.30f, FLinearColor(1.0f, 0.95f, 0.9f)}, // 正午平台起点
		{0.70f, FLinearColor(1.0f, 0.95f, 0.9f)}, // 正午平台终点
		{0.75f, FLinearColor(1.0f, 0.5f, 0.2f)},  // 黄昏夕阳(与清晨朝霞对称)
		{0.85f, FLinearColor(0.5f, 0.5f, 0.8f)},  // 入夜
		{1.00f, FLinearColor(0.5f, 0.5f, 0.8f)},  // 夜间(=0.00，闭合整个环)
	};
	FLinearColor lightColor = colorKeyframes.Last().Value;
	for (int32 i = 0; i < colorKeyframes.Num() - 1; i++) {
		const auto& cur = colorKeyframes[i];
		const auto& next = colorKeyframes[i + 1];
		if (chronode >= cur.Key && chronode <= next.Key) {
			float segLen = next.Key - cur.Key;
			float t = segLen > 0.0f ? (chronode - cur.Key) / segLen : 0.0f;
			lightColor = FLinearColor::LerpUsingHSV(cur.Value, next.Value, t);
			break;
		}
	}
	sunComponent->SetLightColor(lightColor);
}

void UForeverSkyFrameworkComponent::UpdateSkyAtmosphere(float chronode) {
	if (!skyAtmosphere) return;

	USkyAtmosphereComponent* atmosphereComponent = skyAtmosphere->GetComponent();
	if (atmosphereComponent) {
		// 按这一帧sunLight的实际强度(夜里是月光)算，夜里落到下限0.1。
		atmosphereComponent->SetMultiScatteringFactor(FMath::Clamp(currentSunLux / 50000.0f, 0.1f, 1.0f));
	}
}

void UForeverSkyFrameworkComponent::UpdateHeightFog(float chronode) {
	if (!heightFog) return;

	UExponentialHeightFogComponent* fogComponent =
		heightFog->GetComponentByClass<UExponentialHeightFogComponent>();
	if (fogComponent) {
		// 夜间雾比白天浓：午夜0.08，正午0.05，中间按(1-|chronode-0.5|*2)^2过渡。
		float fogDensity = 0.08f - FMath::Pow(1.0f - FMath::Abs(chronode - 0.5f) * 2.0f, 2.0f) * 0.03f;
		// 整体浓度在原值基础上再减半。
		constexpr float kFogDensityScale = 0.5f;
		fogComponent->SetFogDensity(fogDensity * kFogDensityScale * weatherFogScale);
		// 起始距离之内不起雾（100m）。
		constexpr float kFogStartDistance = 10000.0f; // cm
		fogComponent->SetStartDistance(kFogStartDistance);
		fogComponent->SetVolumetricFogStartDistance(kFogStartDistance);
	}
}

void UForeverSkyFrameworkComponent::UpdatePostProcess(float chronode) {
	if (!postProcessVolume) return;

	const float t = DayFactor(chronode);
	currentDayFactor = t;
	FPostProcessSettings& settings = postProcessVolume->Settings;
	settings.AutoExposureMinBrightness = FMath::Lerp(nightExposureEV, dayExposureMinEV, t);
	settings.AutoExposureMaxBrightness = dayExposureMaxEV;
	settings.LocalExposureShadowContrastScale = FMath::Lerp(nightLocalShadowContrast, dayLocalShadowContrast, t);
	currentExposureEV = FMath::Lerp(nightExposureEV, referenceDayEV, t);
}

void UForeverSkyFrameworkComponent::UpdateAmbientLight(float chronode) {
	if (!ambientLight) return;

	if (UDirectionalLightComponent* ambientComponent = Cast<UDirectionalLightComponent>(ambientLight->GetLightComponent())) {
		// 天气只压一半：阴天的室内/背光处不至于比晴天暗得太多。
		currentAmbientLux = FMath::Lerp(nightAmbientLux, dayAmbientLux, DayFactor(chronode)) * FMath::Lerp(1.f, weatherLightScale, 0.5f);
		ambientComponent->SetIntensity(currentAmbientLux);
	}
}

void UForeverSkyFrameworkComponent::UpdateNightSky(float chronode) {
	if (!skyDomeMaterial) return;

	const float day = DayFactor(chronode);
	skyDomeMaterial->SetScalarParameterValue(TEXT("NightFactor"), 1.f - day);
	skyDomeMaterial->SetScalarParameterValue(TEXT("StarBrightness"), starBrightness);
	skyDomeMaterial->SetScalarParameterValue(TEXT("StarRotation"), static_cast<float>(starAngle));
	skyDomeMaterial->SetVectorParameterValue(TEXT("MoonDirection"), FLinearColor(moonDirection));
	skyDomeMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(sunDirection));
	skyDomeMaterial->SetScalarParameterValue(TEXT("MoonAngularRadius"), FMath::DegreesToRadians(moonAngularDiameter * 0.5f));
	skyDomeMaterial->SetScalarParameterValue(TEXT("MoonBrightness"), FMath::Lerp(nightMoonBrightness, dayMoonBrightness, day));
	// 夜里0号大气光是月光，它的圆盘会画在月亮位置，关掉，月亮由材质按月面贴图和月相画。
	skyDomeMaterial->SetScalarParameterValue(TEXT("SunDiskScale"), bMoonLight ? 0.f : 1.f);
}
