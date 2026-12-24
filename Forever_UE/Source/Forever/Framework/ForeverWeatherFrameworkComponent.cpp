#include "Framework/ForeverWeatherFrameworkComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Components/MeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MeshDescription.h"
#include "Sound/SoundBase.h"
#include "StaticMeshAttributes.h"

#include "Element/ParkedVehicleProxy.h"
#include "Element/VehicleElement.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverLampFrameworkComponent.h"
#include "Framework/ForeverSkyFrameworkComponent.h"
#include "Framework/ForeverTrailFrameworkComponent.h"
#include "SceneViewExtension.h"
#include "Framework/ForeverVegetationFrameworkComponent.h"
#include "Framework/ForeverWaterFrameworkComponent.h"
#include "Water/WaterQuery.h"

#include "map/map.h"
#include "player/player.h"
#include "player/weather.h"
#include "player/wind.h"

// 引擎自带的简单体积云材质实例，参数见.md。
#define WEATHER_CLOUD_MATERIAL_PATH "/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"
// 以下资产都由Tools/Internal/Weather/build_weather_assets.py生成，见那里的README。
#define WEATHER_COLLECTION_PATH "/Game/Asset/Effects/Weather/MPC_Weather.MPC_Weather"
#define WEATHER_GROUND_COLOR_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherGroundColor.M_WeatherGroundColor"
#define WEATHER_GROUND_NORMAL_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherGroundNormal.M_WeatherGroundNormal"
#define WEATHER_GROUND_ROUGH_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherGroundRough.M_WeatherGroundRough"
#define WEATHER_RAIN_MATERIAL_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherRain.M_WeatherRain"
#define WEATHER_SPLASH_MATERIAL_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherSplash.M_WeatherSplash"
#define WEATHER_SNOW_MATERIAL_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherSnow.M_WeatherSnow"
#define WEATHER_RAIN_SHEET_PATH "/Game/Asset/Effects/Weather/Texture/T_RainSheet.T_RainSheet"
#define WEATHER_SNOW_SHEET_PATH "/Game/Asset/Effects/Weather/Texture/T_SnowSheet.T_SnowSheet"
// 环境音：Tools/Internal/SoundGen/soundgen.py合成、Tools/Internal/import_sounds.py导入的无缝循环。
#define WEATHER_RAIN_LIGHT_SOUND_PATH "/Game/Asset/Sound/weather_rain_light.weather_rain_light"
#define WEATHER_RAIN_HEAVY_SOUND_PATH "/Game/Asset/Sound/weather_rain_heavy.weather_rain_heavy"
#define WEATHER_WIND_SOUND_PATH "/Game/Asset/Sound/weather_wind.weather_wind"
#define WEATHER_SNOW_SOUND_PATH "/Game/Asset/Sound/weather_snow.weather_snow"
// 闪电：面片的材质(同上由build_weather_assets.py生成)、引擎自带的平面网格、四条合成的雷声(近处两条带炸裂声，远处两条只有滚雷)。
#define WEATHER_LIGHTNING_MATERIAL_PATH "/Game/Asset/Effects/Weather/Material/M_WeatherLightning.M_WeatherLightning"
#define WEATHER_PLANE_MESH_PATH "/Engine/BasicShapes/Plane.Plane"

namespace ForeverWeatherDetail {
	// 名字都带Weather前缀：合并编译(unity)时别的文件也能看到这个命名空间里的东西。
	constexpr double kWeatherAnchorPeriod = 51200.0; // 世界锚点周期(cm)，和weather_ground.hlsl里的PERIOD一致
	constexpr double kWeatherOffsetWrap = 16.0;      // 下落位移(以盒子边长为单位)的回绕周期，和粒子材质里的8档速度配套
	constexpr float kWeatherTimeWrap = 3600.f;       // 天气动画时间的回绕周期(秒)，材质里的节奏乘它都是整数
	constexpr int32 kWeatherWaterCells = 128;        // 水位图每边的地形格数
	constexpr float kWeatherActive = 0.005f;         // 强度/状态低于它就当没有

	// 天空可见度图的四个拍摄方向(相机看的方向，斜着朝下)：离竖直40度，方位角22.5度起每90度一个(错开22.5度，免得和横平竖直的楼对齐)。
	// weather_ground.hlsl里写死了同样的四个向量，改这里要一起改。
	FVector WeatherSkyDirection(int32 index) {
		const double tilt = FMath::DegreesToRadians(40.0), azimuth = FMath::DegreesToRadians(22.5 + 90.0 * index);
		return FVector(FMath::Sin(tilt) * FMath::Cos(azimuth), FMath::Sin(tilt) * FMath::Sin(azimuth), -FMath::Cos(tilt));
	}

	FLinearColor WeatherWrapOffset(const FVector& travel, double boxSize) {
		return FLinearColor(
			(float)FMath::Fmod(travel.X / boxSize, kWeatherOffsetWrap),
			(float)FMath::Fmod(travel.Y / boxSize, kWeatherOffsetWrap),
			(float)FMath::Fmod(travel.Z / boxSize, kWeatherOffsetWrap), 0.f);
	}

	FLinearColor WeatherBoxFraction(const FVector& location, double boxSize) {
		auto fraction = [boxSize](double value) { const double scaled = value / boxSize; return (float)(scaled - FMath::FloorToDouble(scaled)); };
		return FLinearColor(fraction(location.X), fraction(location.Y), fraction(location.Z), 0.f);
	}
}

// 读引擎自动曝光上一帧的结果(曝光系数：场景亮度乘它就是画面上的值)。只看本世界的主画面，遮挡图那些场景捕获不算。
class FForeverWeatherExposureProbe : public FSceneViewExtensionBase
{
public:
	FForeverWeatherExposureProbe(const FAutoRegister& AutoRegister, UWorld* InWorld) : FSceneViewExtensionBase(AutoRegister), World(InWorld) {}
	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {
		if (InView.bIsSceneCapture || InView.bIsReflectionCapture) return;
		if (!InViewFamily.Scene || InViewFamily.Scene->GetWorld() != World.Get()) return;
		const float Value = InView.GetLastEyeAdaptationExposure();
		if (Value > 0.f) Exposure = Value;
	}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}

	float Exposure = 0.f;
	TWeakObjectPtr<UWorld> World;
};

UForeverWeatherFrameworkComponent::UForeverWeatherFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	// 粒子、贴花、遮挡图都跟着相机走：放到相机更新之后读相机位置，否则会晚一帧(同水面组件)。
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

}

void UForeverWeatherFrameworkComponent::EnsureWeatherGenerated() {
	if (bGenerated) return;
	AActor* owner = GetOwner();
	UWorld* world = GetWorld();
	if (!owner || !world) return;
	bGenerated = true;

	skyFramework = owner->FindComponentByClass<UForeverSkyFrameworkComponent>();
	vegetationFramework = owner->FindComponentByClass<UForeverVegetationFrameworkComponent>();
	waterFramework = owner->FindComponentByClass<UForeverWaterFrameworkComponent>();

	// 体积云：关卡里已经有就复用，没有就Spawn一个(和天空组件同一个"Ensure"模式)。
	volumetricCloud = Cast<AVolumetricCloud>(UGameplayStatics::GetActorOfClass(world, AVolumetricCloud::StaticClass()));
	if (!volumetricCloud) volumetricCloud = world->SpawnActor<AVolumetricCloud>();
	if (volumetricCloud) {
		UVolumetricCloudComponent* cloudComponent = volumetricCloud->GetComponentByClass<UVolumetricCloudComponent>();
		UMaterialInterface* baseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WEATHER_CLOUD_MATERIAL_PATH));
		if (cloudComponent && baseMaterial) {
			cloudMaterial = UMaterialInstanceDynamic::Create(baseMaterial, this);
			cloudComponent->SetMaterial(cloudMaterial);
		}
		else {
			UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: cloud component or material %s is unavailable."), TEXT(WEATHER_CLOUD_MATERIAL_PATH));
		}
	}

	// 环境音和画面的资产互不依赖：缺了哪个就少哪个声音。
	rainLightAudio = CreateLoop(TEXT(WEATHER_RAIN_LIGHT_SOUND_PATH));
	rainHeavyAudio = CreateLoop(TEXT(WEATHER_RAIN_HEAVY_SOUND_PATH));
	windAudio = CreateLoop(TEXT(WEATHER_WIND_SOUND_PATH));
	snowAudio = CreateLoop(TEXT(WEATHER_SNOW_SOUND_PATH));

	for (const TCHAR* path : { TEXT("/Game/Asset/Sound/thunder_near_1.thunder_near_1"), TEXT("/Game/Asset/Sound/thunder_near_2.thunder_near_2") }) {
		if (USoundBase* sound = LoadObject<USoundBase>(nullptr, path)) thunderNearSounds.Add(sound);
	}
	for (const TCHAR* path : { TEXT("/Game/Asset/Sound/thunder_far_1.thunder_far_1"), TEXT("/Game/Asset/Sound/thunder_far_2.thunder_far_2") }) {
		if (USoundBase* sound = LoadObject<USoundBase>(nullptr, path)) thunderFarSounds.Add(sound);
	}
	if (thunderNearSounds.IsEmpty() && thunderFarSounds.IsEmpty()) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: thunder sounds /Game/Asset/Sound/thunder_* not found (run Tools/Internal/SoundGen/soundgen.py and Tools/Internal/import_sounds.py), lightning is silent."));
	}
	lightningRandom.Initialize((int32)FPlatformTime::Cycles64());
	if (FApp::CanEverRender()) exposureProbe = FSceneViewExtensions::NewExtension<FForeverWeatherExposureProbe>(world);
	trailFramework = owner->FindComponentByClass<UForeverTrailFrameworkComponent>();

	// 无画面运行(-nullrhi，自动化测试)：渲染目标、遮挡图、贴花、粒子网格都不建。
	if (!FApp::CanEverRender()) return;

	// 闪电的光：一盏方向光，设成1号大气光(0号是太阳/月亮)——体积云和天空会被它照亮，场景也是。平时不在场景里，
	// 雨大到会打闪时才显示出来(强度0)，打闪的那零点几秒给亮度。不投影(用户定，2026-12-23)。
	lightningLight = world->SpawnActor<ADirectionalLight>();
	if (UDirectionalLightComponent* light = lightningLight ? Cast<UDirectionalLightComponent>(lightningLight->GetLightComponent()) : nullptr) {
		light->SetMobility(EComponentMobility::Movable);
		light->SetCastShadows(false);
		light->SetAtmosphereSunLight(true);
		light->SetAtmosphereSunLightIndex(1);
		light->SetAtmosphereSunDiskColorScale(FLinearColor::Black); // 天上别画出它的"太阳圆盘"
		light->SetForwardShadingPriority(-1);                      // 排在太阳(1)和补光(0)后面
		light->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));
		light->SetIntensity(0.f);
		light->SetVisibility(false);
	}
	// 闪电本体：一块立着的面片，打闪时摆到落点、朝向相机。
	UStaticMesh* planeMesh = LoadObject<UStaticMesh>(nullptr, TEXT(WEATHER_PLANE_MESH_PATH));
	UMaterialInterface* boltMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WEATHER_LIGHTNING_MATERIAL_PATH));
	if (planeMesh && boltMaterial) {
		lightningBolt = NewObject<UStaticMeshComponent>(owner, TEXT("WeatherLightningBolt"), RF_Transient);
		lightningBolt->SetMobility(EComponentMobility::Movable);
		lightningBolt->SetStaticMesh(planeMesh);
		lightningBolt->SetupAttachment(owner->GetRootComponent());
		lightningBolt->SetUsingAbsoluteLocation(true);
		lightningBolt->SetUsingAbsoluteRotation(true);
		lightningBolt->SetUsingAbsoluteScale(true);
		lightningBolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		lightningBolt->SetGenerateOverlapEvents(false);
		lightningBolt->SetCanEverAffectNavigation(false);
		lightningBolt->SetCastShadow(false);
		lightningBolt->bReceivesDecals = false;
		lightningBolt->bAffectDistanceFieldLighting = false;
		lightningBolt->bAffectDynamicIndirectLighting = false;
		lightningBolt->bNeverDistanceCull = true;
		lightningBolt->SetHiddenInSceneCapture(true);
		lightningMaterial = UMaterialInstanceDynamic::Create(boltMaterial, this);
		lightningBolt->SetMaterial(0, lightningMaterial);
		lightningBolt->SetVisibility(false);
		lightningBolt->RegisterComponent();
		owner->AddInstanceComponent(lightningBolt);
	}
	else {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: %s not found (run Tools/Internal/Weather/build_weather_assets.py), lightning has no visible bolt."), TEXT(WEATHER_LIGHTNING_MATERIAL_PATH));
	}

	weatherCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT(WEATHER_COLLECTION_PATH));
	if (!weatherCollection) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: %s not found (run Tools/Internal/Weather/build_weather_assets.py), rain/snow effects are skipped."), TEXT(WEATHER_COLLECTION_PATH));
		return;
	}

	// 遮挡图：单通道浮点，存自顶向下看到的场景深度(cm)。骨骼网格(车、人)不拍：它们会动，遮挡图是隔一阵才重拍的，拍进去会在原地留下一块"影子"。
	occlusionTarget = CreateDepthTarget(FMath::Clamp(occlusionResolution, 256, 4096));
	occlusionCapture = CreateDepthCapture(occlusionTarget, occlusionSize, false);
	// 天空可见度图：四张斜向的。这里要拍骨骼网格——门是骨骼网格，关着的门得挡住；车和人靠隐藏列表排除(同遮挡图)。
	for (int32 i = 0; i < 4; i++) {
		UTextureRenderTarget2D* target = CreateDepthTarget(FMath::Clamp(skyResolution, 256, 4096));
		skyTargets.Add(target);
		skyCaptures.Add(CreateDepthCapture(target, skySize, true));
	}

	// 地面贴花：颜色/法线/粗糙度各一个(三个通道要的不透明度不一样，见Tools/Internal/Weather/README.md)，朝下投影，先隐藏，地面有东西了才显示。
	for (const TCHAR* path : { TEXT(WEATHER_GROUND_COLOR_PATH), TEXT(WEATHER_GROUND_NORMAL_PATH), TEXT(WEATHER_GROUND_ROUGH_PATH) }) {
		TObjectPtr<UMaterialInstanceDynamic> material;
		if (UDecalComponent* decal = CreateGroundDecal(path, material)) {
			groundDecals.Add(decal);
			groundMaterials.Add(material);
		}
	}

	for (UMaterialInstanceDynamic* material : groundMaterials) {
		for (int32 i = 0; material && i < skyTargets.Num(); i++) material->SetTextureParameterValue(*FString::Printf(TEXT("SkyMap%d"), i), skyTargets[i]);
	}
	BuildTerrainMap();

	// 粒子：雨和雪共用同样的两份网格(近层/远层)，水花另一份。
	UMaterialInterface* rainMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WEATHER_RAIN_MATERIAL_PATH));
	UMaterialInterface* splashMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WEATHER_SPLASH_MATERIAL_PATH));
	UMaterialInterface* snowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WEATHER_SNOW_MATERIAL_PATH));
	UTexture* rainSheet = LoadObject<UTexture>(nullptr, TEXT(WEATHER_RAIN_SHEET_PATH));
	UTexture* snowSheet = LoadObject<UTexture>(nullptr, TEXT(WEATHER_SNOW_SHEET_PATH));
	if (!rainMaterial || !splashMaterial || !snowMaterial || !rainSheet || !snowSheet) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: rain/snow materials under /Game/Asset/Effects/Weather are missing (run Tools/Internal/Weather/build_weather_assets.py), precipitation is skipped."));
		return;
	}
	UStaticMesh* nearMesh = BuildParticleMesh(nearParticleCount, nearBoxSize, 1.f, 20261222);
	UStaticMesh* farMesh = BuildParticleMesh(farParticleCount, farBoxSize, 1.f, 20261223);
	UStaticMesh* splashMesh = BuildParticleMesh(splashCount, splashBoxSize, 0.25f, 20261224); // 水花的高度由遮挡图定，种子点的高度用不上，压扁
	// 排序：远层先画，近层盖在上面；水花在雨丝前面画。
	rainFar = CreateLayer(TEXT("WeatherRainFar"), farMesh, rainMaterial, farBoxSize, -3);
	splash = CreateLayer(TEXT("WeatherSplash"), splashMesh, splashMaterial, splashBoxSize, -2);
	rainNear = CreateLayer(TEXT("WeatherRainNear"), nearMesh, rainMaterial, nearBoxSize, -1);
	snowFar = CreateLayer(TEXT("WeatherSnowFar"), farMesh, snowMaterial, farBoxSize, -3);
	snowNear = CreateLayer(TEXT("WeatherSnowNear"), nearMesh, snowMaterial, nearBoxSize, -1);
	// 远层换成"一张里有很多根/很多片"的贴图，各自的形状参数在UpdateParticles里每帧写。
	if (rainFar.material) rainFar.material->SetTextureParameterValue(TEXT("Sprite"), rainSheet);
	if (snowFar.material) snowFar.material->SetTextureParameterValue(TEXT("Sprite"), snowSheet);
}

UTextureRenderTarget2D* UForeverWeatherFrameworkComponent::CreateDepthTarget(int32 resolution) {
	UTextureRenderTarget2D* target = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
	target->RenderTargetFormat = RTF_R32f;
	target->ClearColor = FLinearColor::Black;
	target->bAutoGenerateMips = false;
	target->AddressX = TA_Clamp;
	target->AddressY = TA_Clamp;
	target->Filter = TF_Nearest;
	target->InitAutoFormat(resolution, resolution);
	target->UpdateResourceImmediate(true);
	return target;
}

USceneCaptureComponent2D* UForeverWeatherFrameworkComponent::CreateDepthCapture(UTextureRenderTarget2D* target, float orthoWidth, bool skeletalMeshes) {
	AActor* owner = GetOwner();
	USceneCaptureComponent2D* capture = NewObject<USceneCaptureComponent2D>(owner, NAME_None, RF_Transient);
	capture->SetupAttachment(owner->GetRootComponent());
	capture->SetUsingAbsoluteLocation(true);
	capture->SetUsingAbsoluteRotation(true);
	capture->SetUsingAbsoluteScale(true);
	capture->ProjectionType = ECameraProjectionMode::Orthographic;
	capture->OrthoWidth = orthoWidth;
	capture->bAutoCalculateOrthoPlanes = false; // 相机在一千米外往下看，自动算的远近裁切面按画面宽度定，够不着地面
	capture->bUpdateOrthoPlanes = false;
	capture->CaptureSource = SCS_SceneDepth;
	capture->TextureTarget = target;
	capture->bCaptureEveryFrame = false; // 只在需要时手动拍(UpdateOcclusion)
	capture->bCaptureOnMovement = false;
	capture->bAlwaysPersistRenderingState = false;
	// 只要不透明物体的深度：光照、阴影、后处理、半透明、粒子、贴花、雾、云都关掉。
	TArray<FEngineShowFlagsSetting> showFlags;
	for (const TCHAR* name : { TEXT("SkeletalMeshes"), TEXT("Translucency"), TEXT("Particles"), TEXT("Niagara"), TEXT("Decals"),
		TEXT("Fog"), TEXT("VolumetricFog"), TEXT("Atmosphere"), TEXT("Cloud"), TEXT("Lighting"), TEXT("DynamicShadows"), TEXT("AmbientOcclusion"),
		TEXT("GlobalIllumination"), TEXT("LumenGlobalIllumination"), TEXT("LumenReflections"), TEXT("ScreenSpaceReflections"), TEXT("ReflectionEnvironment"),
		TEXT("SkyLighting"), TEXT("PostProcessing"), TEXT("Bloom"), TEXT("MotionBlur"), TEXT("AntiAliasing"), TEXT("TemporalAA"), TEXT("EyeAdaptation"),
		TEXT("LensFlares"), TEXT("DepthOfField"), TEXT("Tonemapper"), TEXT("ContactShadows"), TEXT("DistanceFieldAO"), TEXT("HairStrands") }) {
		if (skeletalMeshes && FCString::Strcmp(name, TEXT("SkeletalMeshes")) == 0) continue;
		FEngineShowFlagsSetting setting;
		setting.ShowFlagName = name;
		setting.Enabled = false;
		showFlags.Add(setting);
	}
	capture->SetShowFlagSettings(showFlags);
	capture->RegisterComponent();
	owner->AddInstanceComponent(capture);
	return capture;
}

void UForeverWeatherFrameworkComponent::BuildTerrainMap() {
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	const Map* map = frameworkActor ? frameworkActor->GetMap() : nullptr;
	if (!map || terrainMapTexture) return;
	const std::pair<int, int> mapSize = map->GetSize();
	const int32 width = mapSize.first, height = mapSize.second;
	if (width < 2 || height < 2) return;
	terrainMapTexture = UTexture2D::CreateTransient(width, height, PF_A32B32G32R32F);
	if (!terrainMapTexture) return;
	terrainMapTexture->SRGB = false;
	terrainMapTexture->Filter = TF_Nearest;
	terrainMapTexture->AddressX = TA_Clamp;
	terrainMapTexture->AddressY = TA_Clamp;
	terrainMapTexture->NeverStream = true;
	// 每个格点：R=高度(cm)，GB=平滑法线的xy(前后左右各一格的高度差算的，贴花里4个格点插值)。A不用。
	// 贴花用同一条对角线规则把一格拆成两个三角面算地形高度(同Map::SampleHeight)，对得上的像素才当地形。
	const float unit = ForeverWater::kMapUnitCm;
	auto heightAt = [&](int32 x, int32 y) { return map->GetHeight(FMath::Clamp(x, 0, width - 1), FMath::Clamp(y, 0, height - 1)) * unit; };
	TArray<FLinearColor> texels;
	texels.SetNumUninitialized(width * height);
	for (int32 y = 0; y < height; y++) {
		for (int32 x = 0; x < width; x++) {
			const int32 x0 = FMath::Max(x - 1, 0), x1 = FMath::Min(x + 1, width - 1), y0 = FMath::Max(y - 1, 0), y1 = FMath::Min(y + 1, height - 1);
			const float slopeX = (heightAt(x1, y) - heightAt(x0, y)) / ((x1 - x0) * unit);
			const float slopeY = (heightAt(x, y1) - heightAt(x, y0)) / ((y1 - y0) * unit);
			const FVector3f normal = FVector3f(-slopeX, -slopeY, 1.f).GetSafeNormal();
			texels[y * width + x] = FLinearColor(heightAt(x, y), normal.X, normal.Y, 0.f);
		}
	}
	FTexture2DMipMap& mip = terrainMapTexture->GetPlatformData()->Mips[0];
	void* data = mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(data, texels.GetData(), texels.Num() * sizeof(FLinearColor));
	mip.BulkData.Unlock();
	terrainMapTexture->UpdateResource();
	terrainMapSize = FIntPoint(width, height);
	for (UMaterialInstanceDynamic* material : groundMaterials) if (material) material->SetTextureParameterValue(TEXT("TerrainMap"), terrainMapTexture);
}

UAudioComponent* UForeverWeatherFrameworkComponent::CreateLoop(const TCHAR* soundPath) {
	AActor* owner = GetOwner();
	USoundBase* sound = LoadObject<USoundBase>(nullptr, soundPath);
	if (!owner || !sound) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: sound %s not found (run Tools/Internal/SoundGen/soundgen.py and Tools/Internal/import_sounds.py), that ambience is skipped."), soundPath);
		return nullptr;
	}
	UAudioComponent* audio = NewObject<UAudioComponent>(owner, NAME_None, RF_Transient);
	audio->SetupAttachment(owner->GetRootComponent());
	audio->bAutoActivate = false;
	audio->bAllowSpatialization = false; // 环境音没有方位，双声道原样放
	audio->bStopWhenOwnerDestroyed = true;
	audio->SetSound(sound);
	audio->RegisterComponent();
	owner->AddInstanceComponent(audio);
	return audio;
}

UDecalComponent* UForeverWeatherFrameworkComponent::CreateGroundDecal(const TCHAR* materialPath, TObjectPtr<UMaterialInstanceDynamic>& outMaterial) {
	AActor* owner = GetOwner();
	UMaterialInterface* base = LoadObject<UMaterialInterface>(nullptr, materialPath);
	if (!owner || !base) {
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: ground decal material %s not found (run Tools/Internal/Weather/build_weather_assets.py)."), materialPath);
		return nullptr;
	}
	outMaterial = UMaterialInstanceDynamic::Create(base, this);
	outMaterial->SetTextureParameterValue(TEXT("Occlusion"), occlusionTarget);
	UDecalComponent* decal = NewObject<UDecalComponent>(owner, NAME_None, RF_Transient);
	decal->SetDecalMaterial(outMaterial);
	// Decal沿本地X轴投影：X=垂直半高，Y/Z=水平半径。
	decal->DecalSize = FVector(decalHalfHeight, decalRadius, decalRadius);
	decal->SortOrder = 100;      // 盖在别的贴花(路面标线之类)上面
	decal->FadeScreenSize = 0.f; // 不按屏幕占比淡出
	decal->SetupAttachment(owner->GetRootComponent());
	decal->SetUsingAbsoluteLocation(true);
	decal->SetUsingAbsoluteRotation(true);
	decal->SetUsingAbsoluteScale(true);
	decal->SetVisibility(false);
	decal->RegisterComponent();
	owner->AddInstanceComponent(decal);
	return decal;
}

UStaticMesh* UForeverWeatherFrameworkComponent::BuildParticleMesh(int32 count, float boxSize, float heightScale, int32 seed) {
	count = FMath::Clamp(count, 1, 200000);
	FMeshDescription description;
	FStaticMeshAttributes attributes(description);
	attributes.Register();
	TVertexAttributesRef<FVector3f> positions = attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector2f> uvs = attributes.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector3f> normals = attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> tangents = attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> binormalSigns = attributes.GetVertexInstanceBinormalSigns();
	uvs.SetNumChannels(3);
	description.ReserveNewVertices(count * 4);
	description.ReserveNewVertexInstances(count * 4);
	description.ReserveNewTriangles(count * 2);
	description.ReserveNewEdges(count * 5);
	const FPolygonGroupID group = description.CreatePolygonGroup();
	attributes.GetPolygonGroupMaterialSlotNames()[group] = TEXT("Weather");

	// UV0=这个顶点是四边形的哪个角；UV1/UV2=这个粒子的4个随机数。位置=粒子在盒子里的随机种子点。
	static const FVector2f corners[4] = { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f) };
	FRandomStream random(seed);
	for (int32 i = 0; i < count; i++) {
		const FVector3f point((random.FRand() - 0.5f) * boxSize, (random.FRand() - 0.5f) * boxSize, (random.FRand() - 0.5f) * boxSize * heightScale);
		const FVector2f seedA(random.FRand(), random.FRand());
		const FVector2f seedB(random.FRand(), random.FRand());
		FVertexInstanceID instances[4];
		for (int32 k = 0; k < 4; k++) {
			const FVertexID vertex = description.CreateVertex();
			positions[vertex] = point;
			instances[k] = description.CreateVertexInstance(vertex);
			uvs.Set(instances[k], 0, corners[k]);
			uvs.Set(instances[k], 1, seedA);
			uvs.Set(instances[k], 2, seedB);
			normals[instances[k]] = FVector3f(0.f, 0.f, 1.f);
			tangents[instances[k]] = FVector3f(1.f, 0.f, 0.f);
			binormalSigns[instances[k]] = 1.f;
		}
		description.CreateTriangle(group, { instances[0], instances[1], instances[2] });
		description.CreateTriangle(group, { instances[0], instances[2], instances[3] });
	}

	UStaticMesh* mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
	// 构造函数的第三个参数(导入时的槽名)只在编辑器版里有，打包用的游戏版里那个位置是叠加材质：只传两个参数，槽名另外赋值。
	FStaticMaterial weatherSlot(nullptr, TEXT("Weather"));
#if WITH_EDITORONLY_DATA
	weatherSlot.ImportedMaterialSlotName = TEXT("Weather");
#endif
	mesh->GetStaticMaterials().Add(weatherSlot);
	UStaticMesh::FBuildMeshDescriptionsParams buildParams;
	buildParams.bMarkPackageDirty = false;
	buildParams.bBuildSimpleCollision = false;
	buildParams.bCommitMeshDescription = false;
	buildParams.bFastBuild = true; // 原样拷进顶点缓冲：不合并顶点、不剔除零面积三角形(4个顶点本来就叠在一起)
	UStaticMesh::FBuildMeshDescriptionsLODParams lodParams;
	lodParams.bUseFullPrecisionUVs = true; // 随机数别压成半精度
	buildParams.PerLODOverrides.Add(lodParams);
	mesh->BuildFromMeshDescriptions({ &description }, buildParams);
	particleMeshes.Add(mesh);
	return mesh;
}

UForeverWeatherFrameworkComponent::FParticleLayer UForeverWeatherFrameworkComponent::CreateLayer(const TCHAR* name, UStaticMesh* mesh, UMaterialInterface* material, float boxSize, int32 sortPriority) {
	FParticleLayer layer;
	AActor* owner = GetOwner();
	if (!owner || !mesh || !material) return layer;
	UStaticMeshComponent* component = NewObject<UStaticMeshComponent>(owner, name, RF_Transient);
	component->SetMobility(EComponentMobility::Movable);
	component->SetStaticMesh(mesh);
	component->SetupAttachment(owner->GetRootComponent());
	component->SetUsingAbsoluteLocation(true);
	component->SetUsingAbsoluteRotation(true);
	component->SetUsingAbsoluteScale(true);
	component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	component->SetGenerateOverlapEvents(false);
	component->SetCanEverAffectNavigation(false);
	component->SetCastShadow(false);
	component->bReceivesDecals = false;
	component->bAffectDistanceFieldLighting = false;
	component->bAffectDynamicIndirectLighting = false;
	component->bNeverDistanceCull = true;
	component->SetHiddenInSceneCapture(true);
	component->SetTranslucentSortPriority(sortPriority);
	UMaterialInstanceDynamic* instance = UMaterialInstanceDynamic::Create(material, this);
	instance->SetTextureParameterValue(TEXT("Occlusion"), occlusionTarget);
	component->SetMaterial(0, instance);
	component->SetVisibility(false);
	component->RegisterComponent();
	owner->AddInstanceComponent(component);
	particleComponents.Add(component);
	particleMaterials.Add(instance);
	layer.mesh = component;
	layer.material = instance;
	layer.boxSize = boxSize;
	return layer;
}

void UForeverWeatherFrameworkComponent::UpdateWeather(float deltaTime, const Weather& weather, const Wind& wind) {
	EnsureWeatherGenerated();

	// Core给的目标：cloudy只有云；rain/snow自带0.5+0.5×强度的云量。
	FWeatherState target;
	target.cloudiness = FMath::Clamp(weather.GetCloudiness(), 0.f, 1.f);
	target.rain = weather.GetType() == Weather::Type::Rain ? FMath::Clamp(weather.GetIntensity(), 0.f, 1.f) : 0.f;
	target.snow = weather.GetType() == Weather::Type::Snow ? FMath::Clamp(weather.GetIntensity(), 0.f, 1.f) : 0.f;
	target.wind = FMath::Clamp(wind.GetIntensity(), 0.f, 1.f);

	// 隔了几帧没被调：刚开局/读档，或者跳了一段时间(睡觉、复活)。这时直接到位，不从上一个状态慢慢过渡。
	const bool snap = !bEverUpdated || GFrameCounter - lastUpdateFrame > 3;
	bEverUpdated = true;
	lastUpdateFrame = GFrameCounter;
	if (snap) {
		current = target;
	}
	else {
		// 指数趋近：transitionSeconds内走完约95%(3个时间常数)。差得很少了就直接等于目标：指数趋近永远到不了，
		// 阳光/雾每帧变一点点，大气和全局光照就得每帧重算。
		const float alpha = 1.f - FMath::Exp(-3.f * deltaTime / FMath::Max(transitionSeconds, 0.01f));
		auto approach = [alpha](float& value, float goal) {
			value = FMath::Lerp(value, goal, alpha);
			if (FMath::Abs(value - goal) < 0.002f) value = goal;
		};
		approach(current.cloudiness, target.cloudiness);
		approach(current.rain, target.rain);
		approach(current.snow, target.snow);
		approach(current.wind, target.wind);
	}

	// 天很暗要开灯：进和出各一个门槛。
	if (current.cloudiness >= darkOnCloudiness) bDarkWeather = true;
	else if (current.cloudiness < darkOffCloudiness) bDarkWeather = false;

	// 云量 -> 云、阳光、雾：三个点(0晴空、0.5刚铺满、1最厚)之间线性过渡。
	const float cloudiness = current.cloudiness;
	auto curve = [cloudiness](float clear, float full, float thick) {
		return cloudiness < 0.5f ? FMath::Lerp(clear, full, cloudiness * 2.f) : FMath::Lerp(full, thick, cloudiness * 2.f - 1.f);
	};
	sunVisibility = curve(1.f, fullSunVisibility, thickSunVisibility);
	// 阴的程度(天光校正色用)：云量0.25以下不算，到1算全阴。
	const float overcast = FMath::SmoothStep(0.25f, 1.f, cloudiness);
	if (skyFramework) skyFramework->SetWeatherScales(curve(1.f, fullLightScale, thickLightScale), curve(clearFogScale, fullFogScale, thickFogScale), sunVisibility, overcast);
	UpdateClouds(curve(clearCoverage, fullCoverage, thickCoverage), curve(clearDensity, fullDensity, thickDensity));

	// 风力 -> 树的风力/风速倍数。
	const float windCurve = FMath::Pow(current.wind, 0.8f);
	windStrength = FMath::Lerp(calmWindStrength, stormWindStrength, windCurve);
	if (vegetationFramework) vegetationFramework->SetWindScale(windStrength, FMath::Lerp(calmWindSpeed, stormWindSpeed, current.wind));
	if (waterFramework) waterFramework->SetRain(current.rain); // 水面上的雨点涟漪

	UpdateGroundState(deltaTime, snap);
	weatherTime = FMath::Fmod(weatherTime + deltaTime, ForeverWeatherDetail::kWeatherTimeWrap);
}

void UForeverWeatherFrameworkComponent::UpdateGroundState(float deltaTime, bool snap) {
	const float rain = FMath::Clamp(current.rain, 0.f, 1.f);
	const float snow = FMath::Clamp(current.snow, 0.f, 1.f);
	const bool snowing = snow > 0.02f;
	// 一下雨地面很快全湿(毛毛雨湿得少一点)；积水涨到和雨的强度一样多：强度0.5约三分之一的平地有水，强度1几乎全淹(材质里的换算)。
	const float wetTarget = FMath::Clamp(rain * 5.f, 0.f, 1.f);
	const float puddleTarget = rain;
	if (snap) {
		// 直接到位：当作这场雨/雪已经下了很久。
		wetness = wetTarget;
		puddle = puddleTarget;
		snowCover = snowing ? 1.f : 0.f;
		return;
	}
	auto approach = [&](float value, float target, float riseSeconds, float fallSeconds) {
		float rate = 1.f / FMath::Max(target > value ? riseSeconds : fallSeconds, 0.01f);
		return FMath::FInterpConstantTo(value, target, deltaTime, rate);
	};
	wetness = approach(wetness, wetTarget, wetSeconds, drySeconds);
	puddle = approach(puddle, puddleTarget, puddleSeconds, drainSeconds);
	// 积雪只看下了多久：越大积得越快(速度和强度成正比，太小的雪也给个下限)，一直下迟早积满；不下了就慢慢化。
	if (snowing) snowCover = FMath::Min(1.f, snowCover + FMath::Max(snow, 0.05f) * deltaTime / FMath::Max(snowSeconds, 0.01f));
	else snowCover = FMath::Max(0.f, snowCover - deltaTime / FMath::Max(meltSeconds, 0.01f));
}

void UForeverWeatherFrameworkComponent::UpdateClouds(float coverage, float density) {
	if (!cloudMaterial) return;

	float unused = 0.f;
	bool hasCoverage = cloudMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(cloudCoverageParameter), unused);
	bool hasDensity = cloudMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(cloudDensityParameter), unused);
	if (!hasCoverage || !hasDensity) {
		// 参数名对不上：列出这个材质实际有的标量参数，方便改cloudCoverageParameter/cloudDensityParameter。
		if (!bCloudParameterWarned) {
			bCloudParameterWarned = true;
			TArray<FMaterialParameterInfo> infos;
			TArray<FGuid> ids;
			cloudMaterial->GetAllScalarParameterInfo(infos, ids);
			FString names;
			for (const FMaterialParameterInfo& info : infos) names += info.Name.ToString() + TEXT(" ");
			UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: cloud material lacks %s / %s. Scalar parameters available: %s"),
				*cloudCoverageParameter.ToString(), *cloudDensityParameter.ToString(), *names);
		}
		if (!hasCoverage && !hasDensity) return;
	}
	if (hasCoverage) cloudMaterial->SetScalarParameterValue(cloudCoverageParameter, coverage);
	if (hasDensity) cloudMaterial->SetScalarParameterValue(cloudDensityParameter, density);
}

void UForeverWeatherFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bGenerated) return;
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (!camera) return;
	const FVector cameraLocation = camera->GetCameraLocation();
	UpdateAudio(DeltaTime, cameraLocation);
	UpdateLightning(DeltaTime, cameraLocation);
	if (!weatherCollection) return;

	// 晴天且地面干透了：什么都不用画，遮挡图也不拍。
	const float active = ForeverWeatherDetail::kWeatherActive;
	const bool anything = current.rain > active || current.snow > active || wetness > active || puddle > active || snowCover > active;
	if (anything) {
		UpdateOcclusion(DeltaTime, cameraLocation);
		UpdateWaterLevels(cameraLocation);
	}
	else {
		bOcclusionValid = false;
		captureQueue = 0;
		for (bool& valid : bSkyValid) valid = false;
	}
	UpdateGround(cameraLocation);
	UpdateParticles(DeltaTime, cameraLocation);
}

void UForeverWeatherFrameworkComponent::UpdateOcclusion(float deltaTime, const FVector& cameraLocation) {
	if (!occlusionCapture || !occlusionTarget) return;
	occlusionTimer -= deltaTime;
	const bool moved = !bOcclusionValid
		|| FVector::Dist2D(cameraLocation, occlusionCenter) > occlusionMoveDistance
		|| FMath::Abs(cameraLocation.Z + occlusionCameraHeight - occlusionCenter.Z) > occlusionCameraHeight * 0.5;
	// 该重拍了：五张图(遮挡图+四张天空可见度图)都排上。上一轮还没拍完就等它拍完。
	if ((moved || occlusionTimer <= 0.f) && captureQueue == 0) {
		occlusionTimer = occlusionInterval;
		captureQueue = 0x1f;
	}
	// 一帧只拍一张：先遮挡图(雨雪粒子和水花马上要用)，再四张斜的。站着不动平均每秒不到2次拍摄，最坏每帧1次。
	if (captureQueue & 1) {
		CaptureOcclusion(cameraLocation);
		captureQueue &= ~1;
		return;
	}
	for (int32 i = 0; i < 4; i++) {
		if (captureQueue & (2 << i)) {
			CaptureSky(i, cameraLocation);
			captureQueue &= ~(2 << i);
			return;
		}
	}
}

void UForeverWeatherFrameworkComponent::CaptureOcclusion(const FVector& cameraLocation) {
	UWorld* world = GetWorld();
	if (!world) return;
	// 中心对齐到16个像素的整数倍：重拍前后像素格子在世界里不动，边缘不闪；坐标是整数厘米，材质里和大世界坐标相减不丢精度。
	const double snap = FMath::Max(FMath::RoundToDouble(occlusionSize / FMath::Max(occlusionTarget->SizeX, 1)), 1.0) * 16.0;
	const FVector center(FMath::GridSnap(cameraLocation.X, snap), FMath::GridSnap(cameraLocation.Y, snap),
		FMath::GridSnap(cameraLocation.Z + occlusionCameraHeight, 100.0));

	// 会动的东西不拍进去(同上面关掉骨骼网格的理由)：所有Pawn(车、人)和停着的车的替身。
	occlusionCapture->HiddenActors.Reset();
	for (TActorIterator<APawn> it(world); it; ++it) occlusionCapture->HiddenActors.Add(*it);
	for (TActorIterator<AParkedVehicleProxy> it(world); it; ++it) occlusionCapture->HiddenActors.Add(*it);

	// 朝正下方看，画面的右=世界+X、下=世界+Y：贴图坐标=(世界坐标-中心)/边长+0.5。
	occlusionCapture->SetWorldLocationAndRotation(center, FRotator(-90.0, -90.0, 0.0));
	occlusionCapture->CaptureScene();
	occlusionCenter = center;
	bOcclusionValid = true;
}

void UForeverWeatherFrameworkComponent::CaptureSky(int32 index, const FVector& cameraLocation) {
	UWorld* world = GetWorld();
	if (!world || !skyCaptures.IsValidIndex(index) || !skyCaptures[index] || !skyTargets[index]) return;
	USceneCaptureComponent2D* capture = skyCaptures[index];
	// 相机的三个轴：看的方向、右(水平)、上。材质里按同样的式子把像素投到这张图上(weather_ground.hlsl的SkyOpen)。
	const FVector direction = ForeverWeatherDetail::WeatherSkyDirection(index);
	const FVector right = FVector(-direction.Y, direction.X, 0.0).GetSafeNormal();
	const FVector up = FVector::CrossProduct(direction, right);
	// 对准玩家相机，沿看的方向退skyCameraDistance。在画面平面里对齐到16个像素的整数倍，重拍前后像素格子不动。
	const double snap = FMath::Max(skySize / FMath::Max(skyTargets[index]->SizeX, 1), 1.0) * 16.0;
	const FVector location = right * FMath::GridSnap(FVector::DotProduct(cameraLocation, right), snap)
		+ up * FMath::GridSnap(FVector::DotProduct(cameraLocation, up), snap)
		+ direction * FMath::GridSnap(FVector::DotProduct(cameraLocation, direction) - skyCameraDistance, 100.0);

	capture->HiddenActors.Reset();
	for (TActorIterator<APawn> it(world); it; ++it) capture->HiddenActors.Add(*it);
	for (TActorIterator<AParkedVehicleProxy> it(world); it; ++it) capture->HiddenActors.Add(*it);

	capture->SetWorldLocationAndRotation(location, FRotationMatrix::MakeFromXY(direction, right).Rotator());
	capture->CaptureScene();
	skyCameraLocations[index] = location;
	bSkyValid[index] = true;
}

void UForeverWeatherFrameworkComponent::UpdateWaterLevels(const FVector& cameraLocation) {
	using namespace ForeverWeatherDetail;
	const int32 cells = kWeatherWaterCells;
	const int32 cellX = FMath::FloorToInt32(cameraLocation.X / ForeverWater::kMapUnitCm);
	const int32 cellY = FMath::FloorToInt32(cameraLocation.Y / ForeverWater::kMapUnitCm);
	// 相机离图的中心不到四分之一张图就不用重填。
	if (waterLevelTexture && FMath::Abs(cellX - (waterGridOrigin.X + cells / 2)) < cells / 4 && FMath::Abs(cellY - (waterGridOrigin.Y + cells / 2)) < cells / 4) return;

	if (!waterLevelTexture) {
		waterLevelTexture = UTexture2D::CreateTransient(cells, cells, PF_A32B32G32R32F);
		if (!waterLevelTexture) return;
		waterLevelTexture->SRGB = false;
		waterLevelTexture->Filter = TF_Nearest;
		waterLevelTexture->AddressX = TA_Clamp;
		waterLevelTexture->AddressY = TA_Clamp;
		waterLevelTexture->NeverStream = true;
		for (UMaterialInstanceDynamic* material : groundMaterials) if (material) material->SetTextureParameterValue(TEXT("WaterLevels"), waterLevelTexture);
		if (splash.material) splash.material->SetTextureParameterValue(TEXT("WaterLevels"), waterLevelTexture);
	}
	waterGridOrigin = FIntPoint(cellX - cells / 2, cellY - cells / 2);
	// 每格4个角"浪尖能到的高度"(基准水位+浪幅，cm)，顺序(x,y)(x+1,y)(x,y+1)(x+1,y+1)；没水的格填-1e9。
	// 用浪尖而不是基准水位：遮挡图会把水面连同那一刻的浪拍进去，按基准水位判断的话浪尖上会冒出水花和水坑。
	const float waveAmplitude = ForeverWater::GetWaveAmplitude();
	auto crest = [waveAmplitude](int32 cornerX, int32 cornerY) {
		return ForeverWater::CornerLevel(cornerX, cornerY) + ForeverWater::CornerAmplitude(cornerX, cornerY) * waveAmplitude;
	};
	TArray<FLinearColor> levels;
	levels.SetNumUninitialized(cells * cells);
	for (int32 y = 0; y < cells; y++) {
		for (int32 x = 0; x < cells; x++) {
			const int32 mapX = waterGridOrigin.X + x, mapY = waterGridOrigin.Y + y;
			FLinearColor& out = levels[y * cells + x];
			if (ForeverWater::CellHasWater(mapX, mapY)) {
				out = FLinearColor(crest(mapX, mapY), crest(mapX + 1, mapY), crest(mapX, mapY + 1), crest(mapX + 1, mapY + 1));
			}
			else {
				out = FLinearColor(-1.0e9f, -1.0e9f, -1.0e9f, -1.0e9f);
			}
		}
	}
	FTexture2DMipMap& mip = waterLevelTexture->GetPlatformData()->Mips[0];
	void* data = mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(data, levels.GetData(), levels.Num() * sizeof(FLinearColor));
	mip.BulkData.Unlock();
	waterLevelTexture->UpdateResource();
}

void UForeverWeatherFrameworkComponent::UpdateGround(const FVector& cameraLocation) {
	using namespace ForeverWeatherDetail;
	UWorld* world = GetWorld();
	if (!world || !weatherCollection) return;

	const bool groundVisible = bOcclusionValid && (wetness > kWeatherActive || puddle > kWeatherActive || snowCover > kWeatherActive);
	for (UDecalComponent* decal : groundDecals) {
		if (!decal) continue;
		if (decal->IsVisible() != groundVisible) decal->SetVisibility(groundVisible);
		// 朝下投影(Decal沿本地X轴投影，pitch=-90让X指向地面)，盒子跟着相机走。贴图坐标是按世界位置算的，和盒子在哪无关。
		if (groundVisible) decal->SetWorldLocationAndRotation(cameraLocation, FRotator(-90.0, 0.0, 0.0));
	}

	UMaterialParameterCollectionInstance* instance = world->GetParameterCollectionInstance(weatherCollection);
	if (!instance) return;
	FVector windDirection = vegetationFramework ? vegetationFramework->GetWindDirection() : FVector(1.0, 0.4, 0.0);
	windDirection = windDirection.GetSafeNormal2D();
	const FVector wind = windDirection * precipitationWindSpeed * windStrength;
	bool ok = instance->SetScalarParameterValue(TEXT("Rain"), current.rain);
	ok &= instance->SetScalarParameterValue(TEXT("Snow"), current.snow);
	ok &= instance->SetScalarParameterValue(TEXT("Wetness"), wetness);
	ok &= instance->SetScalarParameterValue(TEXT("Puddle"), puddle);
	ok &= instance->SetScalarParameterValue(TEXT("SnowCover"), snowCover);
	ok &= instance->SetScalarParameterValue(TEXT("WeatherTime"), weatherTime);
	ok &= instance->SetScalarParameterValue(TEXT("WeatherDebug"), debugView);
	ok &= instance->SetVectorParameterValue(TEXT("WeatherWind"), FLinearColor((float)wind.X, (float)wind.Y, 0.f, 0.f));
	ok &= instance->SetVectorParameterValue(TEXT("OcclusionCenter"), FLinearColor((float)occlusionCenter.X, (float)occlusionCenter.Y, (float)occlusionCenter.Z, 0.f));
	ok &= instance->SetVectorParameterValue(TEXT("OcclusionInfo"), FLinearColor(occlusionSize, occlusionTarget ? (float)occlusionTarget->SizeX : 1.f, bOcclusionValid ? 1.f : 0.f, 0.f));
	ok &= instance->SetVectorParameterValue(TEXT("WeatherAnchor"), FLinearColor(
		(float)FMath::Fmod(occlusionCenter.X, kWeatherAnchorPeriod), (float)FMath::Fmod(occlusionCenter.Y, kWeatherAnchorPeriod), 0.f, 0.f));
	// 天空可见度图：四张都拍过才用；各张的拍摄相机位置相对遮挡图中心(材质里像素位置也是相对它的)。
	const bool skyValid = bOcclusionValid && bSkyValid[0] && bSkyValid[1] && bSkyValid[2] && bSkyValid[3] && skyTargets.Num() == 4;
	ok &= instance->SetVectorParameterValue(TEXT("SkyInfo"), FLinearColor(skySize, skyTargets.Num() > 0 && skyTargets[0] ? (float)skyTargets[0]->SizeX : 1.f, skyValid ? 1.f : 0.f, 0.f));
	for (int32 i = 0; i < 4; i++) {
		const FVector relative = skyCameraLocations[i] - occlusionCenter;
		ok &= instance->SetVectorParameterValue(*FString::Printf(TEXT("SkyCenter%d"), i), FLinearColor((float)relative.X, (float)relative.Y, (float)relative.Z, 0.f));
	}
	ok &= instance->SetVectorParameterValue(TEXT("TerrainInfo"), FLinearColor((float)terrainMapSize.X, (float)terrainMapSize.Y, terrainMapTexture ? 1.f : 0.f, 0.f));
	// 地面痕迹图(脚印、车辙)：痕迹组件记，雪地贴花读。雪下得越大压痕填平得越快(约1.5~10分钟)，不下了留到雪化。
	// 痕迹图分几级(近处细、远处粗)，每一级一张贴图、一个窗口中心；材质从最细的一级找起，像素落在哪一级的有效范围里就读哪一级。
	if (trailFramework) {
		const int32 trailLevels = FMath::Min(trailFramework->GetLevelCount(), (int32)UForeverTrailFrameworkComponent::kMaxLevels);
		if (trailLevels > 0 && !bTrailBound) {
			bTrailBound = true;
			for (UMaterialInstanceDynamic* material : groundMaterials) {
				for (int32 level = 0; material && level < trailLevels; level++) {
					material->SetTextureParameterValue(*FString::Printf(TEXT("TrailMap%d"), level), trailFramework->GetTrailTarget(level));
				}
			}
		}
		trailFramework->SetLifetime(current.snow > 0.02f ? FMath::Lerp(600.f, 90.f, current.snow) : 900.f);
		ok &= instance->SetVectorParameterValue(TEXT("TrailInfo"), FLinearColor(trailFramework->GetWorldSize(0), FMath::Max((float)trailFramework->GetResolution(), 1.f),
			(float)trailLevels, trailFramework->GetWindowMargin()));
		for (int32 level = 0; level < UForeverTrailFrameworkComponent::kMaxLevels; level++) {
			const FVector2D trailCenter = trailFramework->GetWindowCenter(level);
			ok &= instance->SetVectorParameterValue(*FString::Printf(TEXT("TrailCenter%d"), level),
				FLinearColor((float)(trailCenter.X - occlusionCenter.X), (float)(trailCenter.Y - occlusionCenter.Y), 0.f, 0.f));
		}
	}
	const bool hasWater = waterLevelTexture != nullptr;
	ok &= instance->SetVectorParameterValue(TEXT("WaterGrid"), FLinearColor(
		(float)(occlusionCenter.X - waterGridOrigin.X * (double)ForeverWater::kMapUnitCm),
		(float)(occlusionCenter.Y - waterGridOrigin.Y * (double)ForeverWater::kMapUnitCm),
		hasWater ? (float)kWeatherWaterCells : 0.f, 1.f / ForeverWater::kMapUnitCm));
	if (!ok && !bCollectionWarned) {
		bCollectionWarned = true;
		UE_LOG(LogTemp, Warning, TEXT("UForeverWeatherFrameworkComponent: MPC_Weather lacks some parameters (rerun Tools/Internal/Weather/build_weather_assets.py)."));
	}
}

void UForeverWeatherFrameworkComponent::UpdateParticles(float deltaTime, const FVector& cameraLocation) {
	using namespace ForeverWeatherDetail;
	UWorld* world = GetWorld();
	if (!world) return;

	// 观察目标(玩家操控的人或车)的速度(平滑过)，用它的位置差分：远处运动学的车GetVelocity()是0，位置差分对谁都成立。
	// 换了目标(上下车)或瞬移(读档、传送)那一帧不算。不用相机位置，理由见头文件。
	APlayerCameraManager* cameraManager = UGameplayStatics::GetPlayerCameraManager(world, 0);
	AActor* viewTarget = cameraManager ? cameraManager->GetViewTarget() : nullptr;
	if (viewTarget) {
		const FVector location = viewTarget->GetActorLocation();
		if (lastViewTarget.Get() == viewTarget && deltaTime > 1.0e-4f) {
			FVector velocity = (location - lastViewTargetLocation) / deltaTime;
			if (velocity.SizeSquared() > FMath::Square(8000.0)) velocity = FVector::ZeroVector;
			viewTargetVelocity = FMath::VInterpTo(viewTargetVelocity, velocity, deltaTime, 8.f);
		}
		else {
			viewTargetVelocity = FVector::ZeroVector;
		}
		lastViewTargetLocation = location;
	}
	lastViewTarget = viewTarget;

	// 风向借用树的风向，风速随风力倍数变化。雪轻，几乎完全跟着风走。
	FVector windDirection = vegetationFramework ? vegetationFramework->GetWindDirection() : FVector(1.0, 0.4, 0.0);
	windDirection = windDirection.GetSafeNormal2D();
	const FVector wind = windDirection * precipitationWindSpeed * windStrength;
	const FVector rainVelocity = wind + FVector(0.0, 0.0, -rainFallSpeed);
	const FVector snowVelocity = wind + FVector(0.0, 0.0, -snowFallSpeed);
	rainTravel += rainVelocity * deltaTime;
	snowTravel += snowVelocity * deltaTime;

	// 相机整个在水下时不画：雨雪是半透明的，会直接画在水面前面，看着像悬在水里(水面被雨点打出的涟漪由水面材质自己画)。
	const bool submerged = waterFramework && waterFramework->IsCameraSubmerged();
	const bool raining = bOcclusionValid && !submerged && current.rain > kWeatherActive;
	const bool snowing = bOcclusionValid && !submerged && current.snow > kWeatherActive;
	auto show = [&](FParticleLayer& layer, bool visible) {
		if (!layer.mesh) return false;
		if (layer.mesh->IsVisible() != visible) layer.mesh->SetVisibility(visible);
		if (visible) layer.mesh->SetWorldLocation(cameraLocation);
		return visible && layer.material != nullptr;
	};

	// 玩家坐着的载具：包围盒里不画雨雪(车没拍进遮挡图，否则雨会穿过车顶落进车里)。盒子用各个网格组件的包围盒在车身坐标系里合起来。
	FLinearColor vehicleCenter(0.f, 0.f, 0.f, 0.f), vehicleX(0.f, 0.f, 0.f, 0.f), vehicleY(0.f, 0.f, 0.f, 0.f), vehicleZ(0.f, 0.f, 0.f, 0.f);
	if ((raining || snowing)) {
		if (const AVehicleElement* vehicle = Cast<AVehicleElement>(UGameplayStatics::GetPlayerPawn(world, 0))) {
			const FTransform actorTransform = vehicle->GetActorTransform();
			FBox box(ForceInit);
			TInlineComponentArray<UMeshComponent*> meshes(vehicle);
			for (const UMeshComponent* mesh : meshes) {
				if (!mesh || !mesh->IsVisible()) continue;
				box += mesh->CalcBounds(mesh->GetComponentTransform().GetRelativeTransform(actorTransform)).GetBox();
			}
			if (box.IsValid) {
				const FVector center = actorTransform.TransformPosition(box.GetCenter()) - cameraLocation;
				const FVector extent = box.GetExtent() * actorTransform.GetScale3D().GetAbs();
				const FVector axisX = actorTransform.GetUnitAxis(EAxis::X) / FMath::Max(extent.X, 1.0);
				const FVector axisY = actorTransform.GetUnitAxis(EAxis::Y) / FMath::Max(extent.Y, 1.0);
				const FVector axisZ = actorTransform.GetUnitAxis(EAxis::Z) / FMath::Max(extent.Z, 1.0);
				vehicleCenter = FLinearColor((float)center.X, (float)center.Y, (float)center.Z, 1.f);
				vehicleX = FLinearColor((float)axisX.X, (float)axisX.Y, (float)axisX.Z, 0.f);
				vehicleY = FLinearColor((float)axisY.X, (float)axisY.Y, (float)axisY.Z, 0.f);
				vehicleZ = FLinearColor((float)axisZ.X, (float)axisZ.Y, (float)axisZ.Z, 0.f);
			}
		}
	}

	// 遮挡图相对网格组件(=相机)的位置，粒子材质里所有坐标都相对相机，不碰大世界坐标。
	const FLinearColor occlusionRelative((float)(cameraLocation.X - occlusionCenter.X), (float)(cameraLocation.Y - occlusionCenter.Y), (float)(cameraLocation.Z - occlusionCenter.Z), 0.f);
	const FLinearColor occlusionInfo(occlusionSize, occlusionTarget ? (float)occlusionTarget->SizeX : 1.f, bOcclusionValid ? 1.f : 0.f, FMath::Max(shelterMargin, 0.f));
	auto common = [&](FParticleLayer& layer, float intensity, float opacity) {
		UMaterialInstanceDynamic* material = layer.material;
		material->SetScalarParameterValue(TEXT("BoxSize"), layer.boxSize);
		material->SetScalarParameterValue(TEXT("Intensity"), intensity);
		material->SetScalarParameterValue(TEXT("Opacity"), opacity);
		material->SetScalarParameterValue(TEXT("SunVisibility"), sunVisibility);
		material->SetVectorParameterValue(TEXT("CamMod"), WeatherBoxFraction(cameraLocation, layer.boxSize));
		material->SetVectorParameterValue(TEXT("OccRel"), occlusionRelative);
		material->SetVectorParameterValue(TEXT("OccInfo"), occlusionInfo);
	};
	auto vehicleBox = [&](FParticleLayer& layer) {
		layer.material->SetVectorParameterValue(TEXT("VehCenter"), vehicleCenter);
		layer.material->SetVectorParameterValue(TEXT("VehX"), vehicleX);
		layer.material->SetVectorParameterValue(TEXT("VehY"), vehicleY);
		layer.material->SetVectorParameterValue(TEXT("VehZ"), vehicleZ);
	};

	// 雨丝：方向和长度按相对相机的速度算(相当于快门时间内拖出的轨迹)，车开得快时雨丝会迎面斜过来。
	const FVector relativeVelocity = rainVelocity - viewTargetVelocity;
	const FVector streakDirection = relativeVelocity.GetSafeNormal(1.0e-4, FVector(0.0, 0.0, -1.0));
	const double streakHalfLength = FMath::Clamp(relativeVelocity.Size() * rainStreakSeconds * 0.5, 7.0, 45.0);
	if (show(rainNear, raining)) {
		common(rainNear, current.rain, rainOpacity);
		vehicleBox(rainNear);
		const FVector streak = streakDirection * streakHalfLength;
		rainNear.material->SetVectorParameterValue(TEXT("Offset"), WeatherWrapOffset(rainTravel, rainNear.boxSize));
		rainNear.material->SetVectorParameterValue(TEXT("Streak"), FLinearColor((float)streak.X, (float)streak.Y, (float)streak.Z, rainStreakHalfWidth));
		rainNear.material->SetVectorParameterValue(TEXT("Fade"), FLinearColor(40.f, 160.f, 0.f, 0.f));
		rainNear.material->SetVectorParameterValue(TEXT("Atlas"), FLinearColor(4.f, 3.5f, 0.f, 0.f)); // 4种雨丝；四边形半宽至少3.5个像素(雨丝本身约1个像素)
	}
	if (show(rainFar, raining)) {
		// 远层：一个粒子是一小片雨幕(一张贴图里几十根雨丝)，近层盒子范围内不画。
		common(rainFar, FMath::Clamp(current.rain * 1.25f, 0.f, 1.f), rainSheetOpacity);
		vehicleBox(rainFar);
		const FVector streak = streakDirection * rainSheetHalfLength;
		rainFar.material->SetVectorParameterValue(TEXT("Offset"), WeatherWrapOffset(rainTravel, rainFar.boxSize));
		rainFar.material->SetVectorParameterValue(TEXT("Streak"), FLinearColor((float)streak.X, (float)streak.Y, (float)streak.Z, rainSheetHalfWidth));
		rainFar.material->SetVectorParameterValue(TEXT("Fade"), FLinearColor(300.f, 900.f, rainNear.boxSize * 0.45f, 0.f));
		rainFar.material->SetVectorParameterValue(TEXT("Atlas"), FLinearColor(1.f, 0.f, 0.f, 0.f));
	}
	if (show(splash, raining)) {
		common(splash, current.rain, splashOpacity);
		splash.material->SetScalarParameterValue(TEXT("Time"), weatherTime);
		splash.material->SetScalarParameterValue(TEXT("CompZ"), (float)cameraLocation.Z);
		splash.material->SetVectorParameterValue(TEXT("Shape"), FLinearColor(splashHalfWidth, splashHeight, splashSeconds, 0.f));
		splash.material->SetVectorParameterValue(TEXT("WaterRel"), FLinearColor(
			(float)(cameraLocation.X - waterGridOrigin.X * (double)ForeverWater::kMapUnitCm),
			(float)(cameraLocation.Y - waterGridOrigin.Y * (double)ForeverWater::kMapUnitCm),
			waterLevelTexture ? (float)kWeatherWaterCells : 0.f, 1.f / ForeverWater::kMapUnitCm));
	}
	if (show(snowNear, snowing)) {
		common(snowNear, current.snow, snowOpacity);
		vehicleBox(snowNear);
		snowNear.material->SetScalarParameterValue(TEXT("Time"), weatherTime);
		snowNear.material->SetVectorParameterValue(TEXT("Offset"), WeatherWrapOffset(snowTravel, snowNear.boxSize));
		snowNear.material->SetVectorParameterValue(TEXT("Shape"), FLinearColor(snowFlakeRadius, snowSway, 90.f, 0.f));
		snowNear.material->SetVectorParameterValue(TEXT("Fade"), FLinearColor(10.f, 35.f, 0.f, 0.f));
		snowNear.material->SetVectorParameterValue(TEXT("Atlas"), FLinearColor(4.f, 2.f, 3.f, 0.f)); // 4x2种雪花；四边形半径至少3个像素
	}
	if (show(snowFar, snowing)) {
		common(snowFar, FMath::Clamp(current.snow * 1.25f, 0.f, 1.f), snowSheetOpacity);
		vehicleBox(snowFar);
		snowFar.material->SetScalarParameterValue(TEXT("Time"), weatherTime);
		snowFar.material->SetVectorParameterValue(TEXT("Offset"), WeatherWrapOffset(snowTravel, snowFar.boxSize));
		snowFar.material->SetVectorParameterValue(TEXT("Shape"), FLinearColor(snowSheetRadius, snowSway * 1.5f, 0.f, 1.f));
		snowFar.material->SetVectorParameterValue(TEXT("Fade"), FLinearColor(300.f, 900.f, snowNear.boxSize * 0.45f, 0.f));
		snowFar.material->SetVectorParameterValue(TEXT("Atlas"), FLinearColor(1.f, 1.f, 0.f, 0.f));
	}
}

void UForeverWeatherFrameworkComponent::UpdateAudio(float deltaTime, const FVector& cameraLocation) {
	UWorld* world = GetWorld();
	if (!world || (!rainLightAudio && !rainHeavyAudio && !windAudio && !snowAudio)) return;

	// 各个循环音该有多响(0~1)：小雨的声音在雨大起来之后让位给大雨；风声跟着风力走，微风(0.15)以下没有声音，0.75以上最响。
	const float rain = FMath::Clamp(current.rain, 0.f, 1.f);
	const float snow = FMath::Clamp(current.snow, 0.f, 1.f);
	const float rainLight = FMath::SmoothStep(0.f, 0.35f, rain) * (1.f - 0.75f * FMath::SmoothStep(0.45f, 0.95f, rain));
	const float rainHeavy = FMath::SmoothStep(0.35f, 1.f, rain);
	const float wind = FMath::Clamp((current.wind - 0.15f) / 0.6f, 0.f, 1.f);
	const float snowLevel = FMath::SmoothStep(0.f, 0.6f, snow);
	const bool audible = rainLight > 0.01f || rainHeavy > 0.01f || wind > 0.01f || snowLevel > 0.01f;

	// 相机头顶有没有遮挡：隔一小会儿朝上打一条射线(能挡住视线的东西：楼板、屋顶、车顶、桥)。没有声音要放时不查。
	shelterTimer -= FApp::GetDeltaTime();
	if (audible && shelterTimer <= 0.f) {
		shelterTimer = 0.2f;
		FCollisionQueryParams params(SCENE_QUERY_STAT(WeatherShelter), false);
		bShelterHit = world->LineTraceTestByChannel(cameraLocation + FVector(0.0, 0.0, 20.0), cameraLocation + FVector(0.0, 0.0, 8000.0), ECC_Visibility, params);
	}
	sheltered = FMath::FInterpConstantTo(sheltered, bShelterHit ? 1.f : 0.f, FApp::GetDeltaTime(), 1.f / 0.6f);
	const float shelterGain = FMath::Lerp(1.f, shelteredVolume, sheltered);
	// 低通的频率按对数插值，听感上才是匀速变闷。
	const float lowPass = FMath::Exp(FMath::Lerp(FMath::Loge(20000.f), FMath::Loge(FMath::Clamp(shelteredLowPass, 100.f, 20000.f)), sheltered));

	auto drive = [&](UAudioComponent* audio, float level, float pitch) {
		if (!audio) return;
		level *= shelterGain;
		if (level > 0.01f) {
			if (!audio->IsPlaying()) audio->Play();
			audio->SetVolumeMultiplier(level);
			audio->SetPitchMultiplier(pitch);
			audio->SetLowPassFilterEnabled(sheltered > 0.01f);
			audio->SetLowPassFilterFrequency(lowPass);
		}
		else if (audio->IsPlaying()) {
			audio->Stop();
		}
	};
	drive(rainLightAudio, rainLight * rainVolume * 0.9f, 1.f);
	drive(rainHeavyAudio, rainHeavy * rainVolume, 1.f);
	drive(windAudio, FMath::Pow(wind, 1.2f) * windVolume, 0.9f + 0.25f * wind); // 风越大声调越高
	drive(snowAudio, snowLevel * snowVolume, 1.f);
}

void UForeverWeatherFrameworkComponent::UpdateLightning(float deltaTime, const FVector& cameraLocation) {
	const bool stormy = current.rain > lightningStartRain;
	// 灯只在可能打闪时留在场景里：1号大气光一存在，云的着色就要多算一盏灯。
	if (ULightComponent* light = lightningLight ? lightningLight->GetLightComponent() : nullptr) {
		const bool wanted = stormy || strike.bActive;
		if (light->IsVisible() != wanted) light->SetVisibility(wanted);
	}

	// 什么时候打下一道：雨越大越频繁。间隔按指数分布取(夹在0.3~2.5倍均值之间)，有时接连两道，有时隔很久。
	if (stormy) {
		const float amount = FMath::Clamp((current.rain - lightningStartRain) / FMath::Max(1.f - lightningStartRain, 0.01f), 0.f, 1.f);
		const float mean = FMath::Lerp(lightningSlowInterval, lightningFastInterval, amount);
		if (lightningTimer < 0.f) lightningTimer = mean * lightningRandom.FRandRange(0.2f, 1.f);
		lightningTimer -= deltaTime;
		if (lightningTimer <= 0.f) {
			StrikeLightning(0.f);
			lightningTimer = FMath::Clamp(-FMath::Loge(FMath::Max(lightningRandom.FRand(), 1.0e-4f)), 0.3f, 2.5f) * mean;
		}
	}
	else {
		lightningTimer = -1.f;
	}

	// 路上的雷声到了就放。
	for (int32 i = pendingThunder.Num() - 1; i >= 0; i--) {
		pendingThunder[i].delay -= deltaTime;
		if (pendingThunder[i].delay > 0.f) continue;
		PlayThunder(pendingThunder[i].distance);
		pendingThunder.RemoveAtSwap(i);
	}
	// 正在响的雷声：头顶有遮挡时和雨声一样变闷。
	const float lowPass = FMath::Exp(FMath::Lerp(FMath::Loge(20000.f), FMath::Loge(FMath::Clamp(shelteredLowPass, 100.f, 20000.f)), sheltered));
	for (int32 i = thunderPlaying.Num() - 1; i >= 0; i--) {
		UAudioComponent* audio = thunderPlaying[i];
		if (!IsValid(audio) || !audio->IsPlaying()) {
			thunderPlaying.RemoveAtSwap(i);
			continue;
		}
		audio->SetLowPassFilterEnabled(sheltered > 0.01f);
		audio->SetLowPassFilterFrequency(lowPass);
	}

	// 不打闪时记着画面的曝光系数，闪光按它定亮度。
	calmDelay = strike.bActive ? 0.5f : FMath::Max(calmDelay - deltaTime, 0.f);
	if (calmDelay <= 0.f && exposureProbe.IsValid() && exposureProbe->Exposure > 0.f) calmExposure = exposureProbe->Exposure;

	// 正在闪的那一道：几下脉冲，每下瞬间亮起、几十毫秒里衰减掉。
	if (!strike.bActive) return;
	strike.age += deltaTime;
	float flash = 1.f;
	if (strike.age >= strike.hold) {
		const float time = strike.age - strike.hold;
		flash = 0.f;
		for (int32 i = 0; i < strike.pulseCount; i++) {
			if (time >= strike.pulseTime[i]) flash += strike.pulseStrength[i] * FMath::Exp(-(time - strike.pulseTime[i]) / 0.045f);
		}
		flash = FMath::Min(flash, 1.5f);
		if (time >= strike.duration) {
			strike.bActive = false;
			flash = 0.f;
		}
	}
	if (ULightComponent* light = lightningLight ? lightningLight->GetLightComponent() : nullptr) light->SetIntensity(strike.lux * flash);
	if (lightningMaterial) lightningMaterial->SetScalarParameterValue(TEXT("Brightness"), lightningBoltBrightness * strike.boltScale * flash);
	if (lightningBolt && !strike.bActive) lightningBolt->SetVisibility(false);
}

void UForeverWeatherFrameworkComponent::StrikeLightning(float distance, float azimuthDegrees) {
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (!camera) return;
	const FVector cameraLocation = camera->GetCameraLocation();
	// 落点：方位随机；距离按面积均匀取(远的多、近的少)。
	if (distance <= 0.f) {
		distance = FMath::Sqrt(FMath::Lerp(FMath::Square(lightningNearDistance), FMath::Square(lightningFarDistance), lightningRandom.FRand()));
	}
	const float azimuth = azimuthDegrees >= 0.f ? FMath::DegreesToRadians(azimuthDegrees) : lightningRandom.FRandRange(0.f, 2.f * PI);
	const FVector toward(FMath::Cos(azimuth), FMath::Sin(azimuth), 0.0);
	const float kilometers = FMath::Max(distance / 100000.f, 0.2f);

	strike = FLightningStrike();
	strike.bActive = true;
	strike.hold = FMath::Max(lightningDebugHold, 0.f);
	strike.pulseCount = lightningRandom.RandRange(2, 4);
	float time = 0.f;
	for (int32 i = 0; i < strike.pulseCount; i++) {
		strike.pulseTime[i] = time;
		strike.pulseStrength[i] = i == 0 ? 1.f : lightningRandom.FRandRange(0.35f, 0.9f);
		time += lightningRandom.FRandRange(0.04f, 0.13f);
	}
	strike.duration = strike.pulseTime[strike.pulseCount - 1] + 0.3f;
	// 闪光的照度：让一块中灰(反射率0.25)的表面在当前曝光下亮到lightningFlash倍的白——亮度=照度×0.25/π，再乘曝光系数就是画面上的值。
	// 近的把场景照得更亮，远的只是天边一闪；闪电本体远了也暗一些。还没读到曝光(刚进游戏)时按白天的量级。
	const float exposure = calmExposure > 0.f ? calmExposure : 0.001f;
	strike.lux = lightningFlash / (0.08f * exposure) * FMath::Clamp(FMath::Pow(1.f / kilometers, 1.5f), 0.03f, 3.f);
	strike.boltScale = FMath::Clamp(FMath::Pow(2.f / kilometers, 0.6f), 0.35f, 1.f);

	// 光从落点上方照过来：近的从头顶斜上方，远的贴着天边。
	if (lightningLight) {
		const float elevation = FMath::DegreesToRadians(FMath::Lerp(65.f, 20.f, FMath::Clamp(kilometers / 3.f, 0.f, 1.f)));
		const FVector source = toward * FMath::Cos(elevation) + FVector::UpVector * FMath::Sin(elevation);
		lightningLight->SetActorRotation((-source).Rotation());
	}
	// 面片立在落点：宽边水平、垂直于"相机到落点"的方向，贴图的上边(云底)朝上，底边在落点的地面上。
	if (lightningBolt && lightningMaterial) {
		FVector ground = cameraLocation + toward * distance;
		const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
		const Map* map = frameworkActor ? frameworkActor->GetMap() : nullptr;
		ground.Z = map ? map->SampleHeight((float)(ground.X / ForeverWater::kMapUnitCm), (float)(ground.Y / ForeverWater::kMapUnitCm)) * ForeverWater::kMapUnitCm : 0.0;
		const float height = FMath::Max(lightningBoltHeight, 1000.f), width = height * 0.25f;
		const FVector tangent(-toward.Y, toward.X, 0.0);
		lightningBolt->SetWorldLocationAndRotation(ground + FVector(0.0, 0.0, height * 0.5), FRotationMatrix::MakeFromXY(tangent, -FVector::UpVector).Rotator());
		lightningBolt->SetWorldScale3D(FVector(width / 100.f, height / 100.f, 1.f));
		lightningMaterial->SetScalarParameterValue(TEXT("Variant"), (float)lightningRandom.RandRange(0, 3));
		lightningMaterial->SetScalarParameterValue(TEXT("Flip"), (float)lightningRandom.RandRange(0, 1));
		lightningMaterial->SetScalarParameterValue(TEXT("Brightness"), 0.f);
		lightningBolt->SetVisibility(true);
	}
	// 雷声按声速晚到。
	FPendingThunder thunder;
	thunder.delay = distance / 34000.f;
	thunder.distance = distance;
	pendingThunder.Add(thunder);
	UE_LOG(LogTemp, Display, TEXT("Weather: lightning %.1f km away at azimuth %.0f deg, %d pulses, flash %.0f lux (exposure %.5f), thunder in %.1f s"), distance / 100000.f, FMath::RadiansToDegrees(azimuth), strike.pulseCount, strike.lux, exposure, thunder.delay);
}

void UForeverWeatherFrameworkComponent::PlayThunder(float distance) {
	const float kilometers = distance / 100000.f;
	// 1.5公里以内用带炸裂声的那两条，再远只有滚雷。缺哪一组就用另一组。
	const TArray<TObjectPtr<USoundBase>>& preferred = kilometers < 1.5f ? thunderNearSounds : thunderFarSounds;
	const TArray<TObjectPtr<USoundBase>>& pool = preferred.Num() > 0 ? preferred : (kilometers < 1.5f ? thunderFarSounds : thunderNearSounds);
	if (pool.IsEmpty()) return;
	USoundBase* sound = pool[lightningRandom.RandRange(0, pool.Num() - 1)];
	// 越远越小：0.4公里约1.2，1公里约0.95，3公里0.4，再远0.2。头顶有遮挡再乘shelteredVolume。
	const float volume = thunderVolume * FMath::Clamp(1.5f - 0.55f * FMath::Log2(kilometers + 1.f), 0.2f, 1.4f) * FMath::Lerp(1.f, shelteredVolume, sheltered);
	if (UAudioComponent* audio = UGameplayStatics::SpawnSound2D(this, sound, volume, lightningRandom.FRandRange(0.92f, 1.08f))) {
		thunderPlaying.Add(audio);
	}
}

void UForeverWeatherFrameworkComponent::LogWeatherInfo() {
	UE_LOG(LogTemp, Display, TEXT("Weather: cloudiness %.2f rain %.2f snow %.2f wind %.2f (strength x%.2f) wetness %.2f puddle %.2f snowCover %.2f time %.1f occlusion %s center %s"),
		current.cloudiness, current.rain, current.snow, current.wind, windStrength, wetness, puddle, snowCover, weatherTime, bOcclusionValid ? TEXT("valid") : TEXT("none"), *occlusionCenter.ToString());
	const AForeverFrameworkActor* lampOwner = Cast<AForeverFrameworkActor>(GetOwner());
	const UForeverLampFrameworkComponent* lamps = lampOwner ? lampOwner->GetLampFramework() : nullptr;
	UE_LOG(LogTemp, Display, TEXT("Weather: dark %d (street lamp brightness %.2f), view target velocity %s (rain streaks lean against it)"), bDarkWeather ? 1 : 0,
		lamps ? lamps->GetBrightness() : -1.f, *viewTargetVelocity.ToString());
	auto playing = [](const UAudioComponent* audio) { return !audio ? TEXT("missing") : audio->IsPlaying() ? TEXT("playing") : TEXT("stopped"); };
	UE_LOG(LogTemp, Display, TEXT("Weather: audio rain_light %s rain_heavy %s wind %s snow %s, sheltered %.2f"),
		playing(rainLightAudio), playing(rainHeavyAudio), playing(windAudio), playing(snowAudio), sheltered);
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	FTextureRenderTargetResource* resource = occlusionTarget ? occlusionTarget->GameThread_GetRenderTargetResource() : nullptr;
	if (!camera || !resource || !bOcclusionValid) return;
	// 相机正下方那个像素：顶面高度=拍摄相机高度-深度。
	const FVector cameraLocation = camera->GetCameraLocation();
	const int32 size = occlusionTarget->SizeX;
	const int32 pixelX = FMath::Clamp(FMath::FloorToInt32(((cameraLocation.X - occlusionCenter.X) / occlusionSize + 0.5) * size), 0, size - 1);
	const int32 pixelY = FMath::Clamp(FMath::FloorToInt32(((cameraLocation.Y - occlusionCenter.Y) / occlusionSize + 0.5) * size), 0, size - 1);
	TArray<FLinearColor> pixels;
	if (resource->ReadLinearColorPixels(pixels, FReadSurfaceDataFlags(RCM_MinMax), FIntRect(pixelX, pixelY, pixelX + 1, pixelY + 1)) && pixels.Num() == 1) {
		UE_LOG(LogTemp, Display, TEXT("Weather: camera %s, occlusion pixel (%d,%d) depth %.1f -> top surface z %.1f (camera is %.1f above it), hidden actors %d"),
			*cameraLocation.ToString(), pixelX, pixelY, pixels[0].R, occlusionCenter.Z - pixels[0].R, cameraLocation.Z - (occlusionCenter.Z - pixels[0].R),
			occlusionCapture ? occlusionCapture->HiddenActors.Num() : 0);
	}
	// 天空可见度图：相机那个点投到四张图上，图里存的深度比相机自己的深度大(后面没东西挡)就是这个方向能看到天。
	for (int32 i = 0; i < skyTargets.Num() && i < 4; i++) {
		FTextureRenderTargetResource* skyResource = skyTargets[i] && bSkyValid[i] ? skyTargets[i]->GameThread_GetRenderTargetResource() : nullptr;
		if (!skyResource) continue;
		const FVector direction = ForeverWeatherDetail::WeatherSkyDirection(i);
		const FVector right = FVector(-direction.Y, direction.X, 0.0).GetSafeNormal();
		const FVector up = FVector::CrossProduct(direction, right);
		const FVector relative = cameraLocation - skyCameraLocations[i];
		const int32 skyPixels = skyTargets[i]->SizeX;
		const int32 skyX = FMath::Clamp(FMath::FloorToInt32((FVector::DotProduct(relative, right) / skySize + 0.5) * skyPixels), 0, skyPixels - 1);
		const int32 skyY = FMath::Clamp(FMath::FloorToInt32((-FVector::DotProduct(relative, up) / skySize + 0.5) * skyPixels), 0, skyPixels - 1);
		TArray<FLinearColor> skyRead;
		if (skyResource->ReadLinearColorPixels(skyRead, FReadSurfaceDataFlags(RCM_MinMax), FIntRect(skyX, skyY, skyX + 1, skyY + 1)) && skyRead.Num() == 1) {
			const double depth = FVector::DotProduct(relative, direction);
			UE_LOG(LogTemp, Display, TEXT("Weather: sky map %d pixel (%d,%d) stored depth %.1f, camera depth %.1f -> %s"), i, skyX, skyY, skyRead[0].R, depth,
				skyRead[0].R >= depth - 35.0 ? TEXT("open to the sky") : TEXT("blocked"));
		}
	}
}

void UForeverWeatherFrameworkComponent::DumpDepthMaps(const FString& directory) {
	UWorld* world = GetWorld();
	APlayerCameraManager* camera = world ? UGameplayStatics::GetPlayerCameraManager(world, 0) : nullptr;
	if (!camera || !bOcclusionValid) return;
	const FVector cameraLocation = camera->GetCameraLocation();
	auto dump = [&](UTextureRenderTarget2D* target, double cameraDepth, const TCHAR* name) {
		FTextureRenderTargetResource* resource = target ? target->GameThread_GetRenderTargetResource() : nullptr;
		TArray<FLinearColor> pixels;
		if (!resource || !resource->ReadLinearColorPixels(pixels, FReadSurfaceDataFlags(RCM_MinMax))) return;
		// 比相机那个点近的偏亮(挡在前面的东西)，远的偏暗。
		TArray<FColor> image;
		image.SetNumUninitialized(pixels.Num());
		for (int32 i = 0; i < pixels.Num(); i++) {
			const uint8 value = (uint8)FMath::Clamp(FMath::RoundToInt32(127.5 + (cameraDepth - pixels[i].R) / 3000.0 * 127.5), 0, 255);
			image[i] = FColor(value, value, value, 255);
		}
		TArray64<uint8> png;
		FImageUtils::PNGCompressImageArray(target->SizeX, target->SizeY, TArrayView64<const FColor>(image.GetData(), image.Num()), png);
		const FString file = directory / FString::Printf(TEXT("weather_%s.png"), name);
		FFileHelper::SaveArrayToFile(png, *file);
		UE_LOG(LogTemp, Display, TEXT("Weather: wrote %s (%dx%d, camera depth %.0f)"), *file, target->SizeX, target->SizeY, cameraDepth);
	};
	dump(occlusionTarget, occlusionCenter.Z - cameraLocation.Z, TEXT("occlusion"));
	for (int32 i = 0; i < skyTargets.Num() && i < 4; i++) {
		if (!bSkyValid[i]) continue;
		dump(skyTargets[i], FVector::DotProduct(cameraLocation - skyCameraLocations[i], ForeverWeatherDetail::WeatherSkyDirection(i)), *FString::Printf(TEXT("sky%d"), i));
	}
}

namespace {
	UForeverWeatherFrameworkComponent* FindWeatherFramework(UWorld* world) {
		if (!world) return nullptr;
		for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
			if (UForeverWeatherFrameworkComponent* weather = it->FindComponentByClass<UForeverWeatherFrameworkComponent>()) return weather;
		}
		return nullptr;
	}

	// Forever.WeatherInfo：当前天气表现的状态和遮挡图读数进日志。
	FAutoConsoleCommandWithWorldAndArgs GWeatherInfoCommand(
		TEXT("Forever.WeatherInfo"),
		TEXT("Log the weather presentation state and the occlusion map reading under the camera"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (UForeverWeatherFrameworkComponent* weather = FindWeatherFramework(world)) weather->LogWeatherInfo();
		}));

	// Forever.Lightning [公里] [偏右多少度]：打一道闪电。不写距离就随机；第二个数是落点在镜头正前方偏右多少度(0=正前方)，不写就随机方位。
	FAutoConsoleCommandWithWorldAndArgs GWeatherLightningCommand(
		TEXT("Forever.Lightning"),
		TEXT("Strike lightning now: Forever.Lightning [distance in km, random when omitted] [degrees right of the view direction, random when omitted]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			UForeverWeatherFrameworkComponent* weather = FindWeatherFramework(world);
			if (!weather) return;
			float azimuth = -1.f;
			APlayerCameraManager* camera = UGameplayStatics::GetPlayerCameraManager(world, 0);
			if (args.Num() >= 2 && camera) azimuth = FRotator::ClampAxis(camera->GetCameraRotation().Yaw + FCString::Atof(*args[1]));
			weather->StrikeLightning(args.Num() >= 1 ? FCString::Atof(*args[0]) * 100000.f : 0.f, azimuth);
		}));

	// Forever.WeatherDump <目录>：把遮挡图和四张天空可见度图存成PNG，查"哪里被挡住了"用。
	FAutoConsoleCommandWithWorldAndArgs GWeatherDumpCommand(
		TEXT("Forever.WeatherDump"),
		TEXT("Write the occlusion map and the four sky visibility maps as PNG: Forever.WeatherDump <directory>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			UForeverWeatherFrameworkComponent* weather = FindWeatherFramework(world);
			if (weather && args.Num() >= 1) weather->DumpDepthMaps(args[0]);
		}));

	// Forever.WeatherTune <属性名> <数值>：运行中改天气组件的一个数值属性(头文件里那些EditAnywhere的float/int)，调效果用，不存盘。
	FAutoConsoleCommandWithWorldAndArgs GWeatherTuneCommand(
		TEXT("Forever.WeatherTune"),
		TEXT("Set a numeric property of the weather framework component at runtime: Forever.WeatherTune <property> <value>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			UForeverWeatherFrameworkComponent* weather = FindWeatherFramework(world);
			if (!weather || args.Num() < 2) return;
			FProperty* property = weather->GetClass()->FindPropertyByName(FName(*args[0]));
			if (FFloatProperty* floatProperty = CastField<FFloatProperty>(property)) {
				floatProperty->SetPropertyValue_InContainer(weather, FCString::Atof(*args[1]));
			}
			else if (FIntProperty* intProperty = CastField<FIntProperty>(property)) {
				intProperty->SetPropertyValue_InContainer(weather, FCString::Atoi(*args[1]));
			}
			else {
				UE_LOG(LogTemp, Warning, TEXT("Forever.WeatherTune: no float/int property named %s"), *args[0]);
			}
		}));

	// Forever.SetWeather <cloudy|rain|snow> [强度0~1，不写按0.5]：PIE里测试用，走和脚本change_weather同一条路(Player::SetWeather，风也跟着重抽)。
	FAutoConsoleCommandWithWorldAndArgs GSetWeatherCommand(
		TEXT("Forever.SetWeather"),
		TEXT("Force the weather: Forever.SetWeather <cloudy|rain|snow> [intensity 0..1, default 0.5]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				Player* player = it->GetPlayer();
				if (!player) continue;
				const float intensity = args.Num() >= 2 ? FCString::Atof(*args[1]) : 0.5f;
				if (args.Num() == 0 || !player->SetWeather(TCHAR_TO_UTF8(*args[0]), intensity)) {
					UE_LOG(LogTemp, Warning, TEXT("Forever.SetWeather: expected cloudy, rain or snow, then an optional intensity 0..1"));
				}
				return;
			}
		}));

	// Forever.SetWind <风力0~1>：同脚本的change_wind。
	FAutoConsoleCommandWithWorldAndArgs GSetWindCommand(
		TEXT("Forever.SetWind"),
		TEXT("Force the wind: Forever.SetWind <intensity 0..1>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& args, UWorld* world) {
			if (!world || args.Num() == 0) return;
			for (TActorIterator<AForeverFrameworkActor> it(world); it; ++it) {
				if (Player* player = it->GetPlayer()) {
					player->GetWind().Set(FCString::Atof(*args[0]));
					return;
				}
			}
		}));
}
