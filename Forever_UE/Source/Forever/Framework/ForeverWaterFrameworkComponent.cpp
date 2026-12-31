#include "Framework/ForeverWaterFrameworkComponent.h"

#include "Framework/CoreGuard.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/PostProcessVolume.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MaterialShared.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "ProceduralMeshComponent.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverSkyFrameworkComponent.h"
#include "Framework/ForeverTerrainFrameworkComponent.h"

#include "Water/WaterQuery.h"
#include "Water/WaterWave.h"
#include "map/map.h"

using namespace std;

#define WATER_COLLECTION_PATH "/Game/Asset/Core/Terrain/Water/MPC_Water.MPC_Water"
#define WATER_UNDERWATER_PATH "/Game/Asset/Core/Terrain/Water/PP_Underwater.PP_Underwater"
#define WATER_SURFACE_MATERIAL_PATH "/Game/Asset/Core/Terrain/Water/MI_WaterSurface.MI_WaterSurface"

namespace ForeverWaterComponentDetail {
	constexpr int32 kWaterGridSubdiv = 64; // 每级的格数，和地形的TERRAIN_LOD_GRID_SUBDIV一致(洞的位置按它的1/4算)
	// 相机离"最高的浪尖/最低的浪谷"超过这么多厘米，近裁切面(离相机10厘米，四角约15~25厘米)就整个在水上/水下，后处理不用逐像素算波浪。
	constexpr float kNearPlaneMargin = 30.f;
	constexpr float kWaveTroughRatio = 0.75f; // 浪谷最深约为浪幅的0.7倍(WaterWave.inc)，留一点余量
}

UForeverWaterFrameworkComponent::UForeverWaterFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = true;
	// 放到相机更新之后再读相机位置：否则读到的是上一帧的相机，入水/出水的判断会晚一帧
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UForeverWaterFrameworkComponent::GenerateWater(Map* inMap) {
	map = inMap;
	if (!map) return;
	AActor* owner = GetOwner();
	if (!owner) return;

	ForeverWater::SetWaveAmplitude(waveAmplitude);
	ForeverWater::BuildField(map);

	waterCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT(WATER_COLLECTION_PATH));
	underwaterMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WATER_UNDERWATER_PATH));
	surfaceMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT(WATER_SURFACE_MATERIAL_PATH));
	if (!surfaceMaterial) {
		UE_LOG(LogTemp, Error, TEXT("UForeverWaterFrameworkComponent: %s not found (run Tools/Internal/WaterMaterial/build_water_assets.py)."), TEXT(WATER_SURFACE_MATERIAL_PATH));
	}
	else if (!surfaceInstance) {
		surfaceInstance = UMaterialInstanceDynamic::Create(surfaceMaterial, this);
		if (rippleTexture) surfaceInstance->SetTextureParameterValue(TEXT("RippleAtlas"), rippleTexture);
	}

	// 级数和地形一致(地形按地图大小定)，网格等地形第一批LOD提交之后在UpdateLod里建。
	const auto [width, height] = map->GetSize();
	int32 numLevels = 1;
	while (4.f * FMath::Pow(2.f, (float)(numLevels - 1)) < (float)FMath::Max(width, height)) numLevels++;
	levelMeshes.SetNum(numLevels);
	for (int32 i = 0; i < numLevels; i++) {
		if (levelMeshes[i]) continue;
		UProceduralMeshComponent* mesh = NewObject<UProceduralMeshComponent>(owner, *FString::Printf(TEXT("WaterLod_%d"), i));
		mesh->SetupAttachment(owner->GetRootComponent());
		mesh->SetCastShadow(false);
		mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (surfaceInstance) mesh->SetMaterial(0, surfaceInstance); // 材质只设一次(重建网格段不会清掉它)
		mesh->RegisterComponent();
		owner->AddInstanceComponent(mesh);
		levelMeshes[i] = mesh;
	}
	builtPivots.clear();
	builtFinest = -1;
}

void UForeverWaterFrameworkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	ForeverWater::ClearField();
	Super::EndPlay(EndPlayReason);
}

void UForeverWaterFrameworkComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction) {
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CORE_GUARD_BEGIN("UForeverWaterFrameworkComponent::TickComponent")

	if (!map) return;
	if (const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner())) {
		if (!frameworkActor->IsInitialGenerationDone()) return;
	}
	ForeverWater::SetWaveAmplitude(waveAmplitude);
	UpdateLod();
	UpdateWaterParameters();
	CORE_GUARD_END
}

float UForeverWaterFrameworkComponent::OctavesAt(int32 level, float mapX, float mapY,
	const vector<pair<pair<int, int>, float>>& pivots) const {
	// 从最粗的一级往下推：每一级内圈用自己的层数，靠外缘lodMorphBand宽的一圈渐变到粗一级在这个位置的层数，
	// 所以一级的外边界上的值正好等于粗一级在那里的值，级和级之间是连续的。最粗的一级外面没有东西，用它自己的。
	const int32 numLevels = (int32)pivots.size();
	const float band = FMath::Clamp(lodMorphBand, 0.05f, 0.5f);
	float octaves = 0.f;
	for (int32 j = numLevels - 1; j >= level; j--) {
		const float half = pivots[j].second / 2.f;
		const float own = ForeverWater::OctavesForSpacing(pivots[j].second / ForeverWaterComponentDetail::kWaterGridSubdiv * ForeverWater::kMapUnitCm);
		if (j == numLevels - 1) { octaves = own; continue; }
		const float centerX = pivots[j].first.first * half, centerY = pivots[j].first.second * half;
		const float edge = FMath::Max(FMath::Abs(mapX - centerX), FMath::Abs(mapY - centerY)) / half; // 0=中心，1=外边界
		const float morph = FMath::Clamp((edge - (1.f - band)) / band, 0.f, 1.f);
		octaves = own + (octaves - own) * morph;
	}
	return octaves;
}

void UForeverWaterFrameworkComponent::BuildLevel(int32 level, const vector<pair<pair<int, int>, float>>& pivots, int32 finest) {
	using namespace ForeverWaterComponentDetail;
	UProceduralMeshComponent* mesh = levelMeshes.IsValidIndex(level) ? levelMeshes[level].Get() : nullptr;
	if (!mesh) return;
	const int32 numLevels = (int32)pivots.size();
	const int32 n = kWaterGridSubdiv;
	const double size = pivots[level].second;
	const double half = size / 2.0;
	const double spacing = size / n;
	const double originX = (pivots[level].first.first - 1) * half, originY = (pivots[level].first.second - 1) * half;
	const auto mapSize = map->GetSize();

	// 给细一级留的洞(格子下标范围)：最细画的那一级不留洞。
	int32 holeX = -1, holeY = -1;
	if (level > finest) {
		holeX = (pivots[level - 1].first.first + 1 - pivots[level].first.first * 2) * (n / 4);
		holeY = (pivots[level - 1].first.second + 1 - pivots[level].first.second * 2) * (n / 4);
	}

	// 外边界上的顶点要和外面那一级的网格对齐(不留T形接缝)：这条边同时也是第level..m级的外边界时，外面是第m+1级，
	// 把顶点沿边吸附到第m+1级的网格点上。吸附以后边界上每个顶点都和外面那一级的某个顶点重合，位置、浪幅、层数都由位置决定，
	// 两边算出来的水面高度完全一样。返回外面那一级的网格间距(element)，0=不用吸附(最外一级/地图边)。
	auto outerSpacing = [&](bool vertical, double line, double along) -> double {
		int32 coarsest = level;
		for (int32 j = level + 1; j < numLevels; j++) {
			const double h = pivots[j].second / 2.0;
			const double lo = (vertical ? pivots[j].first.first - 1 : pivots[j].first.second - 1) * h;
			const double hi = lo + pivots[j].second;
			if (line != lo && line != hi) break;
			coarsest = j;
		}
		if (coarsest + 1 >= numLevels) return 0.0;
		return pivots[coarsest + 1].second / n;
	};

	TArray<FVector> vertices;
	TArray<FVector2D> uvs;
	vertices.SetNumUninitialized((n + 1) * (n + 1));
	uvs.SetNumUninitialized((n + 1) * (n + 1));
	for (int32 iy = 0; iy <= n; iy++) {
		for (int32 ix = 0; ix <= n; ix++) {
			double mapX = originX + ix * spacing, mapY = originY + iy * spacing;
			const bool onVertical = ix == 0 || ix == n, onHorizontal = iy == 0 || iy == n;
			double snappedX = mapX, snappedY = mapY;
			if (onVertical) {
				const double outer = outerSpacing(true, mapX, mapY);
				if (outer > 0.0) snappedY = FMath::RoundToDouble(mapY / outer) * outer;
			}
			if (onHorizontal) {
				const double outer = outerSpacing(false, mapY, mapX);
				if (outer > 0.0) snappedX = FMath::RoundToDouble(mapX / outer) * outer;
			}
			// 角上的顶点两条边都要对齐；角的坐标是半边长的整数倍，一般本来就在外面那级的网格点上。
			if (onVertical && onHorizontal) { snappedX = mapX; snappedY = mapY; }
			mapX = snappedX; mapY = snappedY;
			// 地形LOD和本组件共用同一组正方形pivot；长方形地图上同样要夹到地图矩形，避免水面画到地图外。
			mapX = FMath::Clamp(mapX, 0.0, static_cast<double>(mapSize.first));
			mapY = FMath::Clamp(mapY, 0.0, static_cast<double>(mapSize.second));
			float baseZ = 0.f, amplitude = 0.f;
			ForeverWater::SampleField((float)mapX, (float)mapY, baseZ, amplitude);
			const int32 index = iy * (n + 1) + ix;
			vertices[index] = FVector(mapX * ForeverWater::kMapUnitCm, mapY * ForeverWater::kMapUnitCm, baseZ);
			// UV0=(浪幅系数, 浪的层数)：材质的顶点着色器按它们算波浪。用浮点UV不用8位顶点色，和后处理的结果才对得上。
			uvs[index] = FVector2D(amplitude, OctavesAt(level, (float)mapX, (float)mapY, pivots));
		}
	}

	// 只给有水的格子出三角形。对角线方向固定(左下-右上)，水下后处理按同一套三角形算水面。
	// 用夹取后的四角包围盒找地图水面：边界上被压窄的格子也要看它实际覆盖的地图格。
	auto cellHasWater = [&](int32 ix, int32 iy) {
		const int32 v00 = iy * (n + 1) + ix, v10 = v00 + 1, v01 = v00 + (n + 1), v11 = v01 + 1;
		const double minX = FMath::Min(FMath::Min(vertices[v00].X, vertices[v10].X), FMath::Min(vertices[v01].X, vertices[v11].X)) / ForeverWater::kMapUnitCm;
		const double maxX = FMath::Max(FMath::Max(vertices[v00].X, vertices[v10].X), FMath::Max(vertices[v01].X, vertices[v11].X)) / ForeverWater::kMapUnitCm;
		const double minY = FMath::Min(FMath::Min(vertices[v00].Y, vertices[v10].Y), FMath::Min(vertices[v01].Y, vertices[v11].Y)) / ForeverWater::kMapUnitCm;
		const double maxY = FMath::Max(FMath::Max(vertices[v00].Y, vertices[v10].Y), FMath::Max(vertices[v01].Y, vertices[v11].Y)) / ForeverWater::kMapUnitCm;
		if (maxX - minX < 1e-6 || maxY - minY < 1e-6) return false;
		const int32 x0 = FMath::Clamp(FMath::FloorToInt32(minX), 0, mapSize.first - 1);
		const int32 x1 = FMath::Clamp(FMath::CeilToInt32(maxX) - 1, 0, mapSize.first - 1);
		const int32 y0 = FMath::Clamp(FMath::FloorToInt32(minY), 0, mapSize.second - 1);
		const int32 y1 = FMath::Clamp(FMath::CeilToInt32(maxY) - 1, 0, mapSize.second - 1);
		for (int32 ey = y0; ey <= y1; ey++) {
			for (int32 ex = x0; ex <= x1; ex++) {
				if (ForeverWater::CellHasWater(ex, ey)) return true;
			}
		}
		return false;
	};
	TArray<int32> triangles;
	triangles.Reserve(n * n * 6);
	auto addTriangle = [&](int32 a, int32 b, int32 c) {
		// 吸附后可能有两个顶点重合，退化的三角形不要。
		if (vertices[a].Equals(vertices[b], 0.01) || vertices[b].Equals(vertices[c], 0.01) || vertices[a].Equals(vertices[c], 0.01)) return;
		triangles.Add(a); triangles.Add(b); triangles.Add(c);
	};
	for (int32 iy = 0; iy < n; iy++) {
		for (int32 ix = 0; ix < n; ix++) {
			if (holeX >= 0 && ix >= holeX && ix < holeX + n / 2 && iy >= holeY && iy < holeY + n / 2) continue;
			if (!cellHasWater(ix, iy)) continue;
			const int32 bottomLeft = iy * (n + 1) + ix, bottomRight = bottomLeft + 1;
			const int32 topLeft = bottomLeft + (n + 1), topRight = topLeft + 1;
			addTriangle(bottomLeft, topLeft, topRight);
			addTriangle(bottomLeft, topRight, bottomRight);
		}
	}

	if (triangles.Num() == 0) {
		mesh->ClearAllMeshSections();
		return;
	}
	TArray<FVector> normals;
	TArray<FProcMeshTangent> tangents;
	normals.Init(FVector::UpVector, vertices.Num());
	tangents.Init(FProcMeshTangent(FVector::ForwardVector, false), vertices.Num());
	mesh->CreateMeshSection(0, vertices, triangles, normals, uvs, TArray<FColor>(), tangents, false);
}

void UForeverWaterFrameworkComponent::UpdateLod() {
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	const UForeverTerrainFrameworkComponent* terrain = frameworkActor ? frameworkActor->GetTerrainFramework() : nullptr;
	if (!terrain || !terrain->IsLodBuilt()) return;
	const vector<pair<pair<int, int>, float>>& pivots = terrain->GetLodPivots();
	const int32 numLevels = FMath::Min((int32)pivots.size(), levelMeshes.Num());
	if (numLevels <= 0) return;

	// 最细画到第几级：相机离水面越高，越细的级越不画。往下降时带迟滞。
	int32 finest = FMath::Max(builtFinest, 0);
	if (const APlayerCameraManager* camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0)) {
		const FVector location = camera->GetCameraLocation();
		float baseZ = 0.f, amplitude = 0.f;
		ForeverWater::SampleField(location.X / ForeverWater::kMapUnitCm, location.Y / ForeverWater::kMapUnitCm, baseZ, amplitude);
		const float heightAbove = location.Z - baseZ;
		const int32 maxFinest = FMath::Clamp(lodMaxFinestLevel, 0, numLevels - 1);
		finest = FMath::Min(finest, maxFinest);
		while (finest < maxFinest && heightAbove > lodSkipBaseHeight * FMath::Pow(2.f, (float)finest)) finest++;
		while (finest > 0 && heightAbove < lodSkipBaseHeight * FMath::Pow(2.f, (float)(finest - 1)) * (1.f - lodSkipHysteresis)) finest--;
	}

	// 哪几级要重建：一级的网格取决于自己和所有更粗的级的中心(层数渐变、边界吸附)，以及细一级的中心(洞)。
	// 所以最粗的那个变了的级及其以下、再加上它粗一级，都重建；"最细画到第几级"变了就全部重建。
	int32 highestChanged = -1;
	if ((int32)builtPivots.size() != numLevels || finest != builtFinest) highestChanged = numLevels - 1;
	else {
		for (int32 i = numLevels - 1; i >= 0; i--) {
			if (builtPivots[i] != pivots[i].first) { highestChanged = i; break; }
		}
	}
	if (highestChanged < 0) return;
	const int32 top = FMath::Min(highestChanged + 1, numLevels - 1);
	for (int32 i = top; i >= 0; i--) {
		UProceduralMeshComponent* mesh = levelMeshes[i].Get();
		if (!mesh) continue;
		if (i < finest) {
			mesh->SetVisibility(false);
			continue;
		}
		BuildLevel(i, pivots, finest);
		mesh->SetVisibility(true);
	}
	builtPivots.resize(numLevels);
	for (int32 i = 0; i < numLevels; i++) builtPivots[i] = pivots[i].first;
	builtFinest = finest;
}

void UForeverWaterFrameworkComponent::UpdateWaterParameters() {
	using namespace ForeverWaterComponentDetail;
	UWorld* world = GetWorld();
	if (!world) return;
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(GetOwner());
	UForeverSkyFrameworkComponent* sky = frameworkActor ? frameworkActor->GetSkyFramework() : nullptr;
	const UForeverTerrainFrameworkComponent* terrain = frameworkActor ? frameworkActor->GetTerrainFramework() : nullptr;

	// 相机所在格有没有水：决定水下后处理开不开；所在格4个角的基准水位和浪幅给后处理(它按同一个双线性插值+同一套三角形算水面)。
	// mode：0=相机肯定在水面以上(或不在水里)，后处理关掉；1=近裁切面肯定整个在水下，不用算波浪；2=水面穿过近裁切面，逐像素算。
	int32 mode = 0;
	float baseAtCamera = -1.0e9f;
	float flatLevel = -1.0e9f; // 相机所在格的水位(不含角点插值)，水花粒子材质 M_WaterSplash 用它判断粒子是否落到水位以下
	FLinearColor cornerLevels(0.f, 0.f, 0.f, 0.f), cornerAmplitudes(0.f, 0.f, 0.f, 0.f);
	FLinearColor cell(0.f, 0.f, ForeverWater::kMapUnitCm / 16.f, ForeverWater::kFullIterations);
	if (APlayerCameraManager* cameraManager = UGameplayStatics::GetPlayerCameraManager(world, 0)) {
		const FVector cameraLocation = cameraManager->GetCameraLocation();
		const float mapX = cameraLocation.X / ForeverWater::kMapUnitCm, mapY = cameraLocation.Y / ForeverWater::kMapUnitCm;
		const int32 cellX = FMath::FloorToInt32(mapX), cellY = FMath::FloorToInt32(mapY);
		// 相机在地形表面以下(海底隧道里)不算在水里：不开水下后处理。
		if (ForeverWater::CellHasWater(cellX, cellY) && !ForeverWater::IsBelowTerrain(map, cameraLocation)) {
			cornerLevels = FLinearColor(ForeverWater::CornerLevel(cellX, cellY), ForeverWater::CornerLevel(cellX + 1, cellY),
				ForeverWater::CornerLevel(cellX, cellY + 1), ForeverWater::CornerLevel(cellX + 1, cellY + 1));
			cornerAmplitudes = FLinearColor(ForeverWater::CornerAmplitude(cellX, cellY), ForeverWater::CornerAmplitude(cellX + 1, cellY),
				ForeverWater::CornerAmplitude(cellX, cellY + 1), ForeverWater::CornerAmplitude(cellX + 1, cellY + 1)) * waveAmplitude;
			float amplitudeFactor = 0.f;
			ForeverWater::SampleField(mapX, mapY, baseAtCamera, amplitudeFactor);
			flatLevel = map->GetWater(cellX, cellY).second * ForeverWater::kMapUnitCm;
			const float maxAmplitude = FMath::Max(FMath::Max(cornerAmplitudes.R, cornerAmplitudes.G), FMath::Max(cornerAmplitudes.B, cornerAmplitudes.A));
			const float maxLevel = FMath::Max(FMath::Max(cornerLevels.R, cornerLevels.G), FMath::Max(cornerLevels.B, cornerLevels.A));
			const float minLevel = FMath::Min(FMath::Min(cornerLevels.R, cornerLevels.G), FMath::Min(cornerLevels.B, cornerLevels.A));
			if (cameraLocation.Z > maxLevel + maxAmplitude + kNearPlaneMargin) mode = 0;
			else if (cameraLocation.Z < minLevel - maxAmplitude * kWaveTroughRatio - kNearPlaneMargin) mode = 1;
			else mode = 2;

			// 相机所在的那一级网格的格距和浪的层数(后处理照着同一套三角形算)：最细画的那级里通常就是L0的内圈。
			if (terrain && terrain->IsLodBuilt() && builtFinest >= 0) {
				const vector<pair<pair<int, int>, float>>& pivots = terrain->GetLodPivots();
				for (int32 i = builtFinest; i < (int32)pivots.size(); i++) {
					const float half = pivots[i].second / 2.f;
					const float centerX = pivots[i].first.first * half, centerY = pivots[i].first.second * half;
					if (FMath::Abs(mapX - centerX) > half || FMath::Abs(mapY - centerY) > half) continue;
					cell.B = pivots[i].second / kWaterGridSubdiv * ForeverWater::kMapUnitCm;
					cell.A = OctavesAt(i, mapX, mapY, pivots);
					break;
				}
			}
			cell.R = cellX * ForeverWater::kMapUnitCm;
			cell.G = cellY * ForeverWater::kMapUnitCm;
		}
	}

	if (waterCollection) {
		if (UMaterialParameterCollectionInstance* instance = world->GetParameterCollectionInstance(waterCollection)) {
			bool ok = instance->SetScalarParameterValue(TEXT("WaterTime"), world->GetTimeSeconds());
			ok &= instance->SetScalarParameterValue(TEXT("WaterBaseLevel"), flatLevel);
			ok &= instance->SetScalarParameterValue(TEXT("WaveAmplitude"), waveAmplitude);
			ok &= instance->SetScalarParameterValue(TEXT("WaterRain"), rain);
			ok &= instance->SetVectorParameterValue(TEXT("WaterCornerLevels"), cornerLevels);
			ok &= instance->SetVectorParameterValue(TEXT("WaterCornerAmplitudes"), cornerAmplitudes);
			ok &= instance->SetVectorParameterValue(TEXT("WaterCell"), cell);
			ok &= instance->SetVectorParameterValue(TEXT("WaterState"), FLinearColor((float)mode, baseAtCamera, (float)debugMode, 0.f));
			// 水体散射的亮度=散射颜色×落到水面的照度/π，单位和场景里别的物体一样，所以水下和岸上受同一套曝光控制，
			// 白天黑夜、月夜、阴天、黄昏都自己跟着变。太阳/月光和天光由材质直接读引擎这一帧的值，这里只补上环境光那盏灯。
			const FLinearColor light = sky ? sky->GetAmbientIlluminance() : FLinearColor::Black;
			ok &= instance->SetVectorParameterValue(TEXT("WaterLight"), light);
			ok &= instance->SetVectorParameterValue(TEXT("WaterScatter"), scatterColor);
			ok &= instance->SetVectorParameterValue(TEXT("WaterAbsorption"), absorption);
			ok &= instance->SetVectorParameterValue(TEXT("WaterFog"), FLinearColor(fogDensity, depthDarkening, lookContrast, 0.f));
			if (!ok && !bCollectionWarned) {
				bCollectionWarned = true;
				UE_LOG(LogTemp, Warning, TEXT("UForeverWaterFrameworkComponent: MPC_Water lacks some parameters (rerun Tools/Internal/WaterMaterial/build_water_assets.py)."));
			}
		}
	}

	bCameraSubmerged = mode == 1;

	// 水下后处理：挂在天空组件的PostProcessVolume上，权重0/1，权重0时引擎整个跳过这个后处理。
	if (underwaterMaterial) {
		APostProcessVolume* volume = sky ? sky->GetPostProcessVolume() : nullptr;
		if (volume) {
			FPostProcessSettings& settings = volume->Settings;
			if (!bUnderwaterBlendableAdded) {
				settings.AddBlendable(underwaterMaterial, 0.f);
				bUnderwaterBlendableAdded = true;
			}
			// 权重0时引擎整个跳过这个后处理，它的shader也就一直没被请求编译：第一次进水才开始编译，那几帧画面会异常(默认后处理)。
			// 所以没编译完之前用一个极小的权重让它每帧"在用"，提前触发编译；编译完就回到0，没进水时不产生开销。
			if (!bUnderwaterShaderReady) {
#if WITH_EDITOR
				// IsCompilationFinished是编辑器专用API(打包版编译不过)；打包版shader是烘焙好的，没有"等编译"这回事。
				const FMaterialResource* resource = underwaterMaterial->GetMaterialResource(world->GetFeatureLevel());
				if (resource && resource->IsCompilationFinished()) bUnderwaterShaderReady = true;
#else
				bUnderwaterShaderReady = true;
#endif
			}
			const float weight = mode != 0 ? 1.f : (bUnderwaterShaderReady ? 0.f : 0.001f);
			if (weight != underwaterWeight) {
				for (FWeightedBlendable& blendable : settings.WeightedBlendables.Array) {
					if (blendable.Object == underwaterMaterial) blendable.Weight = weight;
				}
				underwaterWeight = weight;
			}
		}
	}
}

void UForeverWaterFrameworkComponent::SetRippleTexture(UTexture* texture) {
	if (rippleTexture == texture) return;
	rippleTexture = texture;
	if (surfaceInstance) surfaceInstance->SetTextureParameterValue(TEXT("RippleAtlas"), texture);
}
