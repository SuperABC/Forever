#include "Framework/ForeverRoadnetFrameworkComponent.h"

#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h"
#include "Mod/ModAssetSubsystem.h"

#include "map/map.h"
#include "map/geometry.h"

#include <unordered_set>

#define ROAD_WORLD_SCALE 1000.f
// 道路单元(每节tiling实例)头尾的高度偏移(地图单位)：头抬高、尾压低各这么多，见BuildRoadInstances。
#define ROAD_TILE_TILT 1e-5f
// 每节路面单元沿路方向拉伸后的长度范围(相对unit)：[MIN,MAX]*unit。范围太窄会让某些长度(如unit=5m时6~8m)一节也放不下而退化成灰矩形，
// 改这里要同步Core的Map::LaneSplitKnots(同一套分段数规则)。
#define ROAD_TILE_SCALE_MIN 0.75f
#define ROAD_TILE_SCALE_MAX 1.5f
// 开口cube/路口mesh等的高度偏移，避免和地形网格共面z-fighting
// (和ForeverTerrainFrameworkComponent.cpp的HEIGHT_EPSILON同类问题)；相对10m一格的尺度可忽略。
#define ROADNET_HEIGHT_EPSILON 10.f
// 路口中心比该处地形高出这么多(地图单位，0.05=50cm)算架空(桥上)，单独一张网格照常投影。
#define JUNCTION_ELEVATED_HEIGHT 0.05f

// 导航图debug可视化用的box/ribbon尺寸(世界单位)，经验值：纯平面(单一Z高度)在PIE里看不见，
// 必须有真正的厚度(50，约5cm)才稳定可见。
#define NAV_DEBUG_HEIGHT 50.f
#define NAV_DEBUG_NODE_HALF_SIZE 40.f
#define NAV_DEBUG_EDGE_HALF_WIDTH 8.f

using namespace std;

namespace {
	// 双面四边形：四个角点无论环绕顺序，两个方向的三角形都画一遍，避免背面剔除让debug mesh消失。
	void RoadnetAppendQuadDoubleSided(TArray<FVector>& vertices, TArray<int32>& triangles,
		const FVector& v00, const FVector& v10, const FVector& v11, const FVector& v01) {
		int32 base = vertices.Num();
		vertices.Add(v00); vertices.Add(v10); vertices.Add(v11); vertices.Add(v01);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 1);
		triangles.Add(base); triangles.Add(base + 3); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 1); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 3);
	}

	// 导航锚点用的小轴对齐长方体：center为中心、halfSize为水平半边长、[zBottom,zTop]为竖直范围。
	void AppendNavBox(TArray<FVector>& vertices, TArray<int32>& triangles,
		const FVector2D& center, float halfSize, float zBottom, float zTop) {
		FVector v000(center.X - halfSize, center.Y - halfSize, zBottom);
		FVector v100(center.X + halfSize, center.Y - halfSize, zBottom);
		FVector v110(center.X + halfSize, center.Y + halfSize, zBottom);
		FVector v010(center.X - halfSize, center.Y + halfSize, zBottom);
		FVector v001(center.X - halfSize, center.Y - halfSize, zTop);
		FVector v101(center.X + halfSize, center.Y - halfSize, zTop);
		FVector v111(center.X + halfSize, center.Y + halfSize, zTop);
		FVector v011(center.X - halfSize, center.Y + halfSize, zTop);

		RoadnetAppendQuadDoubleSided(vertices, triangles, v001, v101, v111, v011); // 顶
		RoadnetAppendQuadDoubleSided(vertices, triangles, v010, v110, v100, v000); // 底
		RoadnetAppendQuadDoubleSided(vertices, triangles, v000, v100, v101, v001); // -Y
		RoadnetAppendQuadDoubleSided(vertices, triangles, v100, v110, v111, v101); // +X
		RoadnetAppendQuadDoubleSided(vertices, triangles, v110, v010, v011, v111); // +Y
		RoadnetAppendQuadDoubleSided(vertices, triangles, v010, v000, v001, v011); // -X
	}

	// 导航连接用的细ribbon：from/to的Z已经是两端锚点box顶面高度，halfWidth是垂直于连线方向的半宽。
	void AppendNavEdgeRibbon(TArray<FVector>& vertices, TArray<int32>& triangles,
		const FVector& from, const FVector& to, float halfWidth) {
		FVector2D dir2D(to.X - from.X, to.Y - from.Y);
		float len = dir2D.Size();
		if (len < 1e-3f) return;
		dir2D /= len;
		FVector offset(-dir2D.Y * halfWidth, dir2D.X * halfWidth, 0.f);

		RoadnetAppendQuadDoubleSided(vertices, triangles, from - offset, to - offset, to + offset, from + offset);
	}
}

UForeverRoadnetFrameworkComponent::UForeverRoadnetFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> pureFinder(
		TEXT("/Game/Asset/Core/Common/Material/PureColor.PureColor"));
	if (pureFinder.Succeeded()) {
		pureBaseMaterial = pureFinder.Object;
	}
}

void UForeverRoadnetFrameworkComponent::GenerateRoadnet(Map* inMap) {
	map = inMap;
	if (!map) return;

	AActor* owner = GetOwner();
	if (!owner) return;

	// 路口/开口用的沥青材质在这里(游戏开始后)才加载，不用ConstructorHelpers：构造函数里加载会让编辑器一启动就把它和
	// 父材质M_RoadUnit钉成常驻对象，Tools/Internal/RoadUnit重建主材质时清节点会断言崩溃。/Game/Asset整个目录都会烘焙。
	if (!roadPlainBaseMaterial) {
		roadPlainBaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Asset/Core/Roadnet/Unit/Material/MI_Road_Asphalt.MI_Road_Asphalt"));
	}
	if (roadPlainBaseMaterial) {
		openingMaterial = UMaterialInstanceDynamic::Create(roadPlainBaseMaterial, this);
		junctionMaterial = UMaterialInstanceDynamic::Create(roadPlainBaseMaterial, this);
	}

	// 路口/开口/小路都是不动的地面：Static才进虚拟阴影贴图的静态缓存层(车和人经过时只重画它们自己，见.md"阴影缓存")。
	// Mobility要在RegisterComponent前设好(同Zone/Building)。
	// 投影：程序网格不是Nanite，投影会走虚拟阴影的非Nanite路径(编辑器报警告、多一份开销)，贴地的薄片投出来的影子又看不见，
	// 所以开口、小路、贴地的路口都不投影；只有架空的路口(桥上)单独一张网格照常投影，不然桥下会漏一块光。
	openingMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("RoadOpenings"));
	openingMesh->SetMobility(EComponentMobility::Static);
	openingMesh->SetCastShadow(false);
	openingMesh->SetupAttachment(owner->GetRootComponent());
	openingMesh->RegisterComponent();
	owner->AddInstanceComponent(openingMesh);

	junctionMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("RoadJunctions"));
	junctionMesh->SetMobility(EComponentMobility::Static);
	junctionMesh->SetCastShadow(false);
	junctionMesh->SetupAttachment(owner->GetRootComponent());
	junctionMesh->RegisterComponent();
	owner->AddInstanceComponent(junctionMesh);

	junctionElevatedMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("RoadJunctionsElevated"));
	junctionElevatedMesh->SetMobility(EComponentMobility::Static);
	junctionElevatedMesh->SetupAttachment(owner->GetRootComponent());
	junctionElevatedMesh->RegisterComponent();
	owner->AddInstanceComponent(junctionElevatedMesh);

	// 连着真实路口的那一端收缩tiling，面积让给路口mesh；收缩距离必须用同一个approach.setback，
	// 否则和路缘角点外移量对不上(见.md)。
	TMap<Road*, float> trimAtStart, trimAtEnd;
	for (RoadJunction* junction : map->GetJunctions()) {
		for (const RoadJunctionApproach& ap : junction->GetApproaches()) {
			if (!ap.road) continue;
			if (ap.isStart) trimAtStart.Add(ap.road, ap.setback);
			else trimAtEnd.Add(ap.road, ap.setback);
		}
	}

	TArray<FVector> openingVertices;
	TArray<int32> openingTriangles;
	TArray<FVector2D> openingUvs;
	junctionEdges.Reset();
	for (Road* road : map->GetRoads()) {
		float ts = trimAtStart.Contains(road) ? trimAtStart[road] : 0.f;
		float te = trimAtEnd.Contains(road) ? trimAtEnd[road] : 0.f;
		BuildRoadInstances(road, ts, te, openingVertices, openingTriangles, openingUvs);
	}
	if (openingTriangles.Num() > 0) {
		openingMesh->CreateMeshSection(0, openingVertices, openingTriangles,
			TArray<FVector>(), openingUvs, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		if (openingMaterial) openingMesh->SetMaterial(0, openingMaterial);
	}

	BuildJunctionMeshes();

	BuildPathRoadMeshes();

	BuildPiers();

	BuildNavigationDebugMesh();
}

void UForeverRoadnetFrameworkComponent::BuildPiers() {
	if (!map) return;

	const string defaultMesh = "/Game/Asset/Core/Roadnet/Pier/Cylinder.Cylinder";
	int32 pierCount = 0;
	for (const Pier& pier : map->GetRoadPiers()) {
		UInstancedStaticMeshComponent* ism = GetOrCreateRoadISM(pier.mesh.empty() ? defaultMesh : pier.mesh);
		if (!ism || !ism->GetStaticMesh()) continue;

		const float baseZ = PierPlacer::BaseZ(map, pier); // 墩一圈的最低地形再往下埋(Core/map/pier.h)
		float height = (pier.topZ - baseZ) * ROAD_WORLD_SCALE;
		if (height <= 0.f) continue;

		const FBoxSphereBounds bounds = ism->GetStaticMesh()->GetBounds();
		float meshDiameter = FMath::Max(bounds.BoxExtent.X, bounds.BoxExtent.Y) * 2.f;
		float meshHeight = bounds.BoxExtent.Z * 2.f;
		if (meshDiameter < KINDA_SMALL_NUMBER || meshHeight < KINDA_SMALL_NUMBER) continue;
		float horizontalScale = pier.radius * 2.f * ROAD_WORLD_SCALE / meshDiameter;
		FVector scale(horizontalScale, horizontalScale, height / meshHeight);
		FVector center(pier.x * ROAD_WORLD_SCALE, pier.y * ROAD_WORLD_SCALE, (baseZ + pier.topZ) * 0.5f * ROAD_WORLD_SCALE);
		ism->AddInstance(FTransform(FRotator::ZeroRotator, center - bounds.Origin * scale, scale));
		pierCount++;
	}
	if (pierCount > 0) {
		debugf(DebugLevel::Log, "UForeverRoadnetFrameworkComponent::BuildPiers: placed %d pier instance(s).\n", pierCount);
	}
}

void UForeverRoadnetFrameworkComponent::BuildPathRoadMeshes() {
	if (!map) return;

	AActor* owner = GetOwner();
	if (!owner) return;

	UMaterialInterface* baseMaterial = roadPlainBaseMaterial;
	const string& materialPath = map->GetPathRoadMaterial();
	if (!materialPath.empty()) {
		// 路径来自RoadnetMod运行时数据，只能运行时加载(不能用ConstructorHelpers)。
		UObject* loaded = StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, UTF8_TO_TCHAR(materialPath.c_str()));
		if (UMaterialInterface* loadedMaterial = Cast<UMaterialInterface>(loaded)) {
			baseMaterial = loadedMaterial;
		}
	}
	if (baseMaterial) {
		pathRoadMaterial = UMaterialInstanceDynamic::Create(baseMaterial, this);
	}

	if (!pathRoadMesh) {
		pathRoadMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("PathRoads"));
		pathRoadMesh->SetMobility(EComponentMobility::Static);
		pathRoadMesh->SetCastShadow(false); // 地块里的小路贴着地，不投影(见上面开口那段注释)
		pathRoadMesh->SetupAttachment(owner->GetRootComponent());
		pathRoadMesh->RegisterComponent();
		owner->AddInstanceComponent(pathRoadMesh);
	}

	TArray<FVector> vertices;
	TArray<int32> triangles;
	for (Road* road : map->GetPathRoads()) {
		if (!road) continue;
		Node start = road->GetStart();
		Node end = road->GetEnd();
		float halfWidth = road->GetTotalWidth() * 0.5f * ROAD_WORLD_SCALE;

		FVector2D dir2D(end.GetX() - start.GetX(), end.GetY() - start.GetY());
		float len = dir2D.Size();
		if (len < 1e-3f) continue;
		dir2D /= len;
		FVector offset(-dir2D.Y * halfWidth, dir2D.X * halfWidth, 0.f);

		// 高度取小路两端节点的z(=所在地块的平台高度，Lot::GetZ)，和大路一样换算+抬一点防z-fighting。
		FVector from(start.GetX() * ROAD_WORLD_SCALE, start.GetY() * ROAD_WORLD_SCALE, start.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON);
		FVector to(end.GetX() * ROAD_WORLD_SCALE, end.GetY() * ROAD_WORLD_SCALE, end.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON);

		int32 base = vertices.Num();
		vertices.Add(from - offset); vertices.Add(to - offset); vertices.Add(to + offset); vertices.Add(from + offset);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 1);
		triangles.Add(base); triangles.Add(base + 3); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 1); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 3);
	}

	if (triangles.Num() > 0) {
		pathRoadMesh->CreateMeshSection(0, vertices, triangles,
			TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		if (pathRoadMaterial) pathRoadMesh->SetMaterial(0, pathRoadMaterial);
	}
}

void UForeverRoadnetFrameworkComponent::BuildNavigationDebugMesh() {
	if (!map) return;

	AActor* owner = GetOwner();
	if (!owner) return;

	if (!vehicleNavMesh) {
		vehicleNavMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("VehicleNavDebug"));
		vehicleNavMesh->SetupAttachment(owner->GetRootComponent());
		vehicleNavMesh->RegisterComponent();
		owner->AddInstanceComponent(vehicleNavMesh);
	}
	if (!pedestrianNavMesh) {
		pedestrianNavMesh = NewObject<UProceduralMeshComponent>(owner, TEXT("PedestrianNavDebug"));
		pedestrianNavMesh->SetupAttachment(owner->GetRootComponent());
		pedestrianNavMesh->RegisterComponent();
		owner->AddInstanceComponent(pedestrianNavMesh);
	}

	if (!bShowNavigationDebug) {
		// 关闭时清空已有section而不是跳过，避免旧可视化残留。
		vehicleNavMesh->ClearMeshSection(0);
		pedestrianNavMesh->ClearMeshSection(0);
		return;
	}

	// 车行/行人导航debug共用同一个Pure材质(带Color参数)，靠各自MID实例上的Color区分——
	// 车行保持材质默认的白色不用设，行人显式设成黑色。
	if (pureBaseMaterial && !vehicleNavMaterial) {
		vehicleNavMaterial = UMaterialInstanceDynamic::Create(pureBaseMaterial, this);
	}
	if (pureBaseMaterial && !pedestrianNavMaterial) {
		pedestrianNavMaterial = UMaterialInstanceDynamic::Create(pureBaseMaterial, this);
		pedestrianNavMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor::Black);
	}

	BuildNavGraphDebugMesh(map->GetVehicleNavGraph(), vehicleNavMesh, vehicleNavMaterial);
	BuildNavGraphDebugMesh(map->GetPedestrianNavGraph(), pedestrianNavMesh, pedestrianNavMaterial);
}

void UForeverRoadnetFrameworkComponent::BuildNavGraphDebugMesh(
	const NavGraph& graph,
	UProceduralMeshComponent* mesh, UMaterialInstanceDynamic* material) {
	if (!mesh) return;

	TArray<FVector> vertices;
	TArray<int32> triangles;

	// 每条边的Connection*本身就带着两端锚点的真实Node(GetStart()/GetEnd())，不需要另外
	// 按id反查坐标——通过遍历所有边顺带拿到的两端坐标，用visitedNodes按id去重，同一个
	// 锚点被多条边引用时只画一次box，不会重叠堆叠。
	unordered_set<int> visitedNodes;
	for (const auto& [fromId, edges] : graph) {
		for (const auto& [toId, conn] : edges) {
			if (!conn) continue;
			Node start = conn->GetStart();
			Node end = conn->GetEnd();

			// box顶面高度=锚点自身真实Z(隧道场景下锚点可能已经在地下)+ROADNET_HEIGHT_EPSILON
			// (盖过地形/路面的z-fighting)+NAV_DEBUG_HEIGHT(box自身厚度)，ribbon直接贴在
			// 两端box的顶面高度上，让边看起来是从box顶接出去的，不会悬空或扎进box里。
			float fromZTop = start.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON + NAV_DEBUG_HEIGHT;
			float toZTop = end.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON + NAV_DEBUG_HEIGHT;
			FVector fromTop(start.GetX() * ROAD_WORLD_SCALE, start.GetY() * ROAD_WORLD_SCALE, fromZTop);
			FVector toTop(end.GetX() * ROAD_WORLD_SCALE, end.GetY() * ROAD_WORLD_SCALE, toZTop);
			if (conn->GetControls().empty()) {
				AppendNavEdgeRibbon(vertices, triangles, fromTop, toTop, NAV_DEBUG_EDGE_HALF_WIDTH);
			}
			else {
				// 曲线边(曲线路上的车道/行人道)：沿曲线每约0.5地图单位一段，画成折线，不画成两端之间的弦。
				const int steps = FMath::Clamp(FMath::CeilToInt(conn->CalcDistance() / 0.5f), 2, 64);
				FVector prev = fromTop;
				for (int i = 1; i <= steps; i++) {
					Node p = conn->GetPoint(static_cast<float>(i) / steps);
					FVector cur(p.GetX() * ROAD_WORLD_SCALE, p.GetY() * ROAD_WORLD_SCALE, p.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON + NAV_DEBUG_HEIGHT);
					AppendNavEdgeRibbon(vertices, triangles, prev, cur, NAV_DEBUG_EDGE_HALF_WIDTH);
					prev = cur;
				}
			}

			if (visitedNodes.insert(fromId).second) {
				float zBottom = start.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON;
				AppendNavBox(vertices, triangles, FVector2D(fromTop.X, fromTop.Y), NAV_DEBUG_NODE_HALF_SIZE, zBottom, zBottom + NAV_DEBUG_HEIGHT);
			}
			if (visitedNodes.insert(toId).second) {
				float zBottom = end.GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON;
				AppendNavBox(vertices, triangles, FVector2D(toTop.X, toTop.Y), NAV_DEBUG_NODE_HALF_SIZE, zBottom, zBottom + NAV_DEBUG_HEIGHT);
			}
		}
	}

	mesh->ClearMeshSection(0);
	if (triangles.Num() == 0) return;
	mesh->CreateMeshSection(0, vertices, triangles,
		TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (material) mesh->SetMaterial(0, material);
}

UInstancedStaticMeshComponent* UForeverRoadnetFrameworkComponent::GetOrCreateRoadISM(const string& meshPath) {
	if (meshPath.empty()) return nullptr;
	FString key = UTF8_TO_TCHAR(meshPath.c_str());

	if (auto* found = roadMeshInstances.Find(key)) {
		return *found;
	}

	AActor* owner = GetOwner();
	if (!owner) return nullptr;

	UStaticMesh* mesh = UModAssetSubsystem::LoadStaticMesh(this, key, TEXT("道路/桥墩"));
	if (!mesh) return nullptr;

	UInstancedStaticMeshComponent* ism = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
	ism->SetStaticMesh(mesh);
	// 每个实例带2个自定义数据：沿路方向的水平单位向量(cos,sin)，供材质把世界UV转到顺着路的坐标系，见.md。
	ism->NumCustomDataFloats = 6; // 0/1=沿路水平方向(cos,sin)，2=扭转系数s*kappa，3/4=本节中心世界XY(cm)，5=偏航曲率kappa(1/cm)(2~5给材质WPO用，见BuildRoadInstances)
	// 静态场景不产生重叠事件(同Lamp/Green/Building的ISM)：否则载具/市民的触发盒扫过一个个实例时每帧都在开始/结束重叠。
	ism->SetGenerateOverlapEvents(false);
	// 阴影缓存(见.md"阴影缓存")：Static进静态缓存层；材质WPO(弯坡扭转)只依赖逐实例数据、不随时间变，
	// 设Rigid让引擎别因为WPO每帧作废它盖住的阴影页(默认Auto会)。
	ism->SetMobility(EComponentMobility::Static);
	ism->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
	ism->SetupAttachment(owner->GetRootComponent());
	ism->RegisterComponent();
	owner->AddInstanceComponent(ism);

	roadMeshInstances.Add(key, ism);
	return ism;
}

void UForeverRoadnetFrameworkComponent::BuildRoadInstances(Road* road, float trimStart, float trimEnd,
	TArray<FVector>& outVertices, TArray<int32>& outTriangles, TArray<FVector2D>& outUvs) {
	if (!road) return;

	float unit = road->GetUnit();
	if (unit <= 0.f) return;

	float totalLen = road->CalcDistance();
	if (totalLen <= 0.f) return;

	// 两端各收缩trimStart/trimEnd(地图单位)，tiling限制在[tLow,tHigh]，收缩掉的那截由路口mesh覆盖。
	// 收缩量不超过总长的45%，避免两端之和超过整条路长度导致tLow>=tHigh。
	float tLow = FMath::Clamp(trimStart / totalLen, 0.f, 0.45f);
	float tHigh = 1.f - FMath::Clamp(trimEnd / totalLen, 0.f, 0.45f);
	if (tHigh <= tLow) return;

	UInstancedStaticMeshComponent* ism = GetOrCreateRoadISM(road->GetMesh());
	if (!ism) return;

	// 开口按重叠合并成一段段簇，每簇记录落在哪一侧(forwardSide=side0)。同一个物理开口常有车行、人行各一条
	// RoadOpening(同t同宽)，合并后只处理一次，也避免重叠的cube z-fighting。
	struct FOpeningCluster { float tStart; float tEnd; bool side0; bool side1; };
	TArray<FOpeningCluster> clusters;
	{
		TArray<FOpeningCluster> raw;
		for (const RoadOpening& op : road->GetOpenings()) {
			float halfFrac = (op.width * 0.5f) / totalLen;
			raw.Add({ op.t - halfFrac, op.t + halfFrac, op.forwardSide, !op.forwardSide });
		}
		raw.Sort([](const FOpeningCluster& a, const FOpeningCluster& b) { return a.tStart < b.tStart; });
		for (const FOpeningCluster& c : raw) {
			if (clusters.Num() > 0 && c.tStart < clusters.Last().tEnd) {
				FOpeningCluster& last = clusters.Last();
				last.tEnd = FMath::Max(last.tEnd, c.tEnd);
				last.side0 |= c.side0;
				last.side1 |= c.side1;
			} else {
				clusters.Add(c);
			}
		}
	}

	// 按每段开口把[tLow,tHigh]切成互不重叠的保留区间，各自独立铺tiling，缺口精确等于开口的
	// [tStart,tEnd](不按固定unit分段判断，否则缺口宽度只能凑整到unit倍数，见.md)。
	TArray<TPair<float, float>> keepRanges;
	keepRanges.Add(TPair<float, float>(tLow, tHigh));
	for (const FOpeningCluster& cluster : clusters) {
		float opStart = cluster.tStart;
		float opEnd = cluster.tEnd;

		TArray<TPair<float, float>> next;
		for (const TPair<float, float>& range : keepRanges) {
			float rs = range.Key, re = range.Value;
			float os = FMath::Max(rs, opStart), oe = FMath::Min(re, opEnd);
			if (os >= oe) { next.Add(range); continue; }
			if (os > rs) next.Add(TPair<float, float>(rs, os));
			if (oe < re) next.Add(TPair<float, float>(oe, re));
		}
		keepRanges = next;
	}

	// 分段数量：缩放后的单节长度落在[ROAD_TILE_SCALE_MIN,ROAD_TILE_SCALE_MAX]*unit(0.75~1.5)内，取最接近rangeLen/unit的整数；
	// Connection::GetPoint(f)本身是弧长参数化的，按t=rangeStart+(rangeEnd-rangeStart)*k/n取点即等弧长分段。
	auto tileRange = [&](float rangeStart, float rangeEnd) {
		float rangeLen = totalLen * (rangeEnd - rangeStart);
		if (rangeLen <= 0.f) return;

		int nLow = FMath::CeilToInt(rangeLen / (ROAD_TILE_SCALE_MAX * unit));
		int nHigh = FMath::FloorToInt(rangeLen / (ROAD_TILE_SCALE_MIN * unit));
		int n = (nLow <= nHigh && nLow > 0) ? FMath::Clamp(FMath::RoundToInt(rangeLen / unit), nLow, nHigh) : 0;
		if (n <= 0) {
			// 这一段(比如两个开口之间、或端点和第一个开口之间剩下的那一小截)连一节
			// default_x_x_x实例都铺不出来(短于0.75*unit)——不留空隙，退化成贴RoadPlain材质的
			// 扁平cube填满，和道路开口一样处理。
			float centerT = (rangeStart + rangeEnd) * 0.5f;
			AppendFlatRoadCube(road, centerT, rangeLen, road->GetTotalWidth(), outVertices, outTriangles, outUvs);
			return;
		}

		float actualSegLen = rangeLen / n;

		for (int k = 0; k < n; k++) {
			float t0 = rangeStart + (rangeEnd - rangeStart) * static_cast<float>(k) / n;
			float t1 = rangeStart + (rangeEnd - rangeStart) * static_cast<float>(k + 1) / n;
			float tMid = (t0 + t1) * 0.5f;

			Node start = road->GetPoint(t0);
			Node end = road->GetPoint(t1);
			float dx, dy, dz;
			road->GetTangent(tMid, dx, dy, dz);

			FVector startW(start.GetX() * ROAD_WORLD_SCALE, start.GetY() * ROAD_WORLD_SCALE, start.GetZ() * ROAD_WORLD_SCALE);
			FVector endW(end.GetX() * ROAD_WORLD_SCALE, end.GetY() * ROAD_WORLD_SCALE, end.GetZ() * ROAD_WORLD_SCALE);
			FVector mid = (startW + endW) * 0.5f;

			FVector fwd = FVector(dx, dy, dz).GetSafeNormal();
			if (fwd.IsNearlyZero()) fwd = FVector::ForwardVector;
			// 水平朝向取切线，坡度取弦(首尾两点连线)：节两端正好落在曲线上，相邻两节在中轴线上的高度才严格相接
			// (用中点切线的坡度，竖向有曲率时两端高度会和曲线差一点，相邻节对不上)。
			{
				const float chordHorizontal = FMath::Sqrt(FMath::Square(endW.X - startW.X) + FMath::Square(endW.Y - startW.Y));
				const FVector2D tangentXY = FVector2D(fwd.X, fwd.Y).GetSafeNormal();
				if (chordHorizontal > 1e-3f && !tangentXY.IsNearlyZero()) {
					fwd = FVector(tangentXY.X, tangentXY.Y, (endW.Z - startW.Z) / chordHorizontal).GetSafeNormal();
				}
			}

			// 曲线上相邻两节朝向差delta，刚性的直段在外侧会张开一个楔形缝(内侧则互相重叠)。
			// 把内部接缝处每节的两端各沿自身轴向多伸 e=(W/2)*tan(delta/2)，外侧的角正好碰上，缝就合上了；
			// 路段首尾(靠路口/开口)的那一端不伸，免得戳进路口mesh或开口里。直路delta=0，e=0，不变。
			float extStart = 0.f, extEnd = 0.f;
			float twistK = 0.f, kappaCm = 0.f; // 扭转系数(1/cm)，见下面写入自定义数据2处
			{
				float ax, ay, az, bx, by, bz;
				road->GetTangent(t0, ax, ay, az);
				road->GetTangent(t1, bx, by, bz);
				FVector2D ta(ax, ay), tb(bx, by);
				ta = ta.GetSafeNormal(); tb = tb.GetSafeNormal();
				if (!ta.IsNearlyZero() && !tb.IsNearlyZero()) {
					float delta = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(ta, tb), -1.f, 1.f));
						// 既转弯又有坡度时，相邻两节(各自是水平横轴的刚性平面)在接缝线上高度差为 s*delta*w(w=离中轴的横向距离，
						// 两侧符号相反)，这就是"一侧前高后低、另一侧反过来"的台阶。要让两节在接缝处都回到水平截面，每节需要沿节长扭转：
						// z偏移 = s*kappa*x*y(x沿路、y横向，以本节中心为原点，单位cm)。kappa=带符号的偏航角变化率(右转为正，y=右手方向)，
						// s=坡度。单纯绕中轴线转一个角(roll)没用：相邻两节转一样的角，高度差原样保留。
						// 这里算 s*kappa(1/cm)，写进自定义数据2，材质WPO用 k*x*y(x、y为到实例中心的世界cm距离)作为Z偏移。
						{
							const float signedDelta = FMath::Atan2(ta.X * tb.Y - ta.Y * tb.X, FVector2D::DotProduct(ta, tb));
							const float horizontal = FMath::Sqrt(fwd.X * fwd.X + fwd.Y * fwd.Y);
							const float slope = horizontal > 1e-6f ? FMath::Clamp(fwd.Z / horizontal, -1.f, 1.f) : 0.f;
							kappaCm = FMath::Clamp(signedDelta, -0.6f, 0.6f) / (actualSegLen * ROAD_WORLD_SCALE);
							twistK = slope * kappaCm;
						}
					float e = FMath::Min(road->GetTotalWidth() * 0.5f * FMath::Tan(delta * 0.5f), actualSegLen * 0.5f);
					// 整条路的首尾若没连路口(不收缩)，也要伸：编辑器把一段曲线(贴合地形/隧道口等)切成很多条首尾相接的短路，路和路的交界处
					// 和节内接缝一样会张开楔形缝；这里按本节的曲率估计交界处的转角(相邻两条路是C1连续的)。连着路口的一端(收缩过)不伸；
					// 死胡同端点多伸的只有(W/2)*tan(delta/2)，很小。
					const bool bRoadStartFree = k == 0 && rangeStart <= 1e-6f && trimStart <= 1e-6f;
					const bool bRoadEndFree = k == n - 1 && rangeEnd >= 1.f - 1e-6f && trimEnd <= 1e-6f;
					if (k > 0 || bRoadStartFree) extStart = e;
					if (k < n - 1 || bRoadEndFree) extEnd = e;
				}
			}
			mid += fwd * ((extEnd - extStart) * 0.5f * ROAD_WORLD_SCALE);

			// 每节头抬高、尾压低ROAD_TILE_TILT(地图单位)：中心高度不变，整节微微倾斜，相邻两节重叠处(曲线内侧)
			// 后一节的头永远压在前一节的尾上面，不再共面z-fighting。
			const float tileLen = actualSegLen + extStart + extEnd;
			const FVector tiltedFwd = (fwd * tileLen + FVector(0.f, 0.f, -2.f * ROAD_TILE_TILT)).GetSafeNormal();
			FTransform xform(tiltedFwd.Rotation(), mid, FVector(tileLen / unit, 1.f, 1.f));
			int32 instanceIndex = ism->AddInstance(xform);
			FVector2D dirXY(fwd.X, fwd.Y);
			dirXY = dirXY.GetSafeNormal();
			if (dirXY.IsNearlyZero()) dirXY = FVector2D(1.f, 0.f);
			// 贴着路口的那一节：记下朝路口那条端边的两个角点(实例的真实端边，垂直于本节朝向)，路口多边形用它对齐。
			{
				const bool bAtStartJunction = k == 0 && trimStart > 1e-6f && rangeStart <= tLow + 1e-6f;
				const bool bAtEndJunction = k == n - 1 && trimEnd > 1e-6f && rangeEnd >= tHigh - 1e-6f;
				if (bAtStartJunction || bAtEndJunction) {
					const FVector2D right(-dirXY.Y, dirXY.X); // side0方向(右手边，+Y=南，同Core的perp0)
					const float halfW = road->GetTotalWidth() * 0.5f;
					const FVector2D midMap(mid.X / ROAD_WORLD_SCALE, mid.Y / ROAD_WORLD_SCALE);
					const FVector2D halfAlong = FVector2D(tiltedFwd.X, tiltedFwd.Y) * (tileLen * 0.5f);
					if (bAtStartJunction) {
						const FVector2D edge = midMap - halfAlong;
						junctionEdges.Add({ road, true }, { edge + right * halfW, edge - right * halfW });
					}
					if (bAtEndJunction) {
						const FVector2D edge = midMap + halfAlong;
						junctionEdges.Add({ road, false }, { edge + right * halfW, edge - right * halfW });
					}
				}
			}
			ism->SetCustomDataValue(instanceIndex, 0, dirXY.X, false);
			ism->SetCustomDataValue(instanceIndex, 1, dirXY.Y, false);
			ism->SetCustomDataValue(instanceIndex, 2, twistK, false);
			// 材质里的Object Position在ISM上返回的是组件原点而不是实例中心，所以把节中心直接传进去。
			ism->SetCustomDataValue(instanceIndex, 3, mid.X, false);
			ism->SetCustomDataValue(instanceIndex, 4, mid.Y, false);
			ism->SetCustomDataValue(instanceIndex, 5, kappaCm, false);
		}
		};

	for (const TPair<float, float>& range : keepRanges) {
		tileRange(range.Key, range.Value);
	}

	// 开口段只在一侧时：这侧换无人行道资产(单个实例拉伸到开口长度，开口一般不大不用重复)，缺的人行道区域补一块
	// 路面材质矩形，另一侧人行道保留。资产原点在它自己横断面的正中心，去掉side侧人行道(宽pedWidth)后中心比原来的
	// 路中心往另一侧挪pedWidth/2，所以实例要往相反方向(side0被去掉就往side1方向、反之亦然)补回这半个人行道宽。
	// 横断面布局见Map::ComputeLaneAnchorPosition：side0占[-shift, W/2]、side1占[-W/2, -shift]，人行道在各自最外侧，
	// 沿side0方向(右手垂线)为正。条件不满足(两侧都开口、该侧没人行道、资产没配/加载失败)返回false。
	auto placeSidewalkFreeSegment = [&](int side, float t0, float t1) -> bool {
		float pedWidth = 0.f;
		for (float w : road->GetPedestrianLanes(side)) pedWidth += w;
		if (pedWidth <= 0.f) return false;
		string freeMeshPath = road->GetSidewalkFreeMesh(side);
		if (freeMeshPath.empty()) return false;
		UInstancedStaticMeshComponent* freeIsm = GetOrCreateRoadISM(freeMeshPath);
		if (!freeIsm) return false;

		// 整段落在路口收缩区里，由路口mesh覆盖，什么都不用画。
		if (t1 <= t0) return true;

		float segLen = totalLen * (t1 - t0);
		float tMid = (t0 + t1) * 0.5f;
		Node start = road->GetPoint(t0);
		Node end = road->GetPoint(t1);
		float dx, dy, dz;
		road->GetTangent(tMid, dx, dy, dz);
		FVector startW(start.GetX() * ROAD_WORLD_SCALE, start.GetY() * ROAD_WORLD_SCALE, start.GetZ() * ROAD_WORLD_SCALE);
		FVector endW(end.GetX() * ROAD_WORLD_SCALE, end.GetY() * ROAD_WORLD_SCALE, end.GetZ() * ROAD_WORLD_SCALE);
		FVector mid = (startW + endW) * 0.5f;
		FVector fwd = FVector(dx, dy, dz).GetSafeNormal();
		if (fwd.IsNearlyZero()) fwd = FVector::ForwardVector;

		FVector2D perp0(-fwd.Y, fwd.X);
		perp0 = perp0.GetSafeNormal();
		float originShift = (side == 0 ? -1.f : 1.f) * pedWidth * 0.5f; // 资产中心相对路中心的横向位置(地图单位，沿side0方向为正)
		mid.X += perp0.X * originShift * ROAD_WORLD_SCALE;
		mid.Y += perp0.Y * originShift * ROAD_WORLD_SCALE;

		const FVector tiltedFwd = (fwd * segLen + FVector(0.f, 0.f, -2.f * ROAD_TILE_TILT)).GetSafeNormal(); // 同主tiling的头尾倾斜
		FTransform xform(tiltedFwd.Rotation(), mid, FVector(segLen / unit, 1.f, 1.f));
		int32 instanceIndex = freeIsm->AddInstance(xform);
		FVector2D dirXY(fwd.X, fwd.Y);
		dirXY = dirXY.GetSafeNormal();
		if (dirXY.IsNearlyZero()) dirXY = FVector2D(1.f, 0.f);
		freeIsm->SetCustomDataValue(instanceIndex, 0, dirXY.X, false);
		freeIsm->SetCustomDataValue(instanceIndex, 1, dirXY.Y, false);

		// 缺的人行道区域：贴最外缘，宽pedWidth、长segLen，补一块路面材质矩形。
		float stripCenter = (road->GetTotalWidth() - pedWidth) * 0.5f * (side == 0 ? 1.f : -1.f);
		AppendFlatRoadCube(road, tMid, segLen, pedWidth, outVertices, outTriangles, outUvs, stripCenter);
		return true;
	};

	for (const FOpeningCluster& cluster : clusters) {
		bool placed = false;
		if (cluster.side0 != cluster.side1) {
			placed = placeSidewalkFreeSegment(cluster.side0 ? 0 : 1, FMath::Max(cluster.tStart, tLow), FMath::Min(cluster.tEnd, tHigh));
		}
		if (!placed) {
			AppendFlatRoadCube(road, (cluster.tStart + cluster.tEnd) * 0.5f, (cluster.tEnd - cluster.tStart) * totalLen,
				road->GetTotalWidth(), outVertices, outTriangles, outUvs);
		}
	}
}

void UForeverRoadnetFrameworkComponent::AppendFlatRoadCube(Road* road, float centerT, float lengthAlongRoad, float crossWidth,
	TArray<FVector>& outVertices, TArray<int32>& outTriangles, TArray<FVector2D>& outUvs, float lateralOffset) {
	if (!road) return;
	if (crossWidth <= 0.f) crossWidth = 1.f;

	// 车道横断面以Connection连线为几何中心居中（见Source/Core/map/roadnet.md"车道居中"一节），
	// 所以按cx/cy±perp*halfWidth对称展开cube。
	Node center = road->GetPoint(centerT);
	float dx, dy, dz;
	road->GetTangent(centerT, dx, dy, dz);
	float len = FMath::Sqrt(dx * dx + dy * dy);
	if (len < 1e-6f) len = 1.f;
	float fwdX = dx / len, fwdY = dy / len;
	float perpX = fwdY, perpY = -fwdX;

	float halfLen = lengthAlongRoad * 0.5f;
	float halfWidth = crossWidth * 0.5f;
	// 这里的perp是side0方向(右手垂线)的反方向，沿side0偏移lateralOffset就是沿-perp挪。
	float cx = center.GetX() - perpX * lateralOffset, cy = center.GetY() - perpY * lateralOffset;

	// 高度：路面不一定在Z=0(山路、隧道)，cube前后两端各取路面在该点的真实高度，不能写死贴地，
	// 否则短缺口和开口在山上会漏在地下或悬空。
	float totalLen = road->CalcDistance();
	float halfFrac = totalLen > 1e-6f ? halfLen / totalLen : 0.f;
	float zBack = road->GetPoint(FMath::Clamp(centerT - halfFrac, 0.f, 1.f)).GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON;
	float zFront = road->GetPoint(FMath::Clamp(centerT + halfFrac, 0.f, 1.f)).GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON;

	FVector2D p00(cx - fwdX * halfLen - perpX * halfWidth, cy - fwdY * halfLen - perpY * halfWidth);
	FVector2D p10(cx + fwdX * halfLen - perpX * halfWidth, cy + fwdY * halfLen - perpY * halfWidth);
	FVector2D p11(cx + fwdX * halfLen + perpX * halfWidth, cy + fwdY * halfLen + perpY * halfWidth);
	FVector2D p01(cx - fwdX * halfLen + perpX * halfWidth, cy - fwdY * halfLen + perpY * halfWidth);

	int32 base = outVertices.Num();
	outVertices.Add(FVector(p00.X * ROAD_WORLD_SCALE, p00.Y * ROAD_WORLD_SCALE, zBack));
	outVertices.Add(FVector(p10.X * ROAD_WORLD_SCALE, p10.Y * ROAD_WORLD_SCALE, zFront));
	outVertices.Add(FVector(p11.X * ROAD_WORLD_SCALE, p11.Y * ROAD_WORLD_SCALE, zFront));
	outVertices.Add(FVector(p01.X * ROAD_WORLD_SCALE, p01.Y * ROAD_WORLD_SCALE, zBack));
	outUvs.Add(FVector2D(0, 0));
	outUvs.Add(FVector2D(1, 0));
	outUvs.Add(FVector2D(1, 1));
	outUvs.Add(FVector2D(0, 1));
	// 环绕顺序：UE(左手坐标系)要求从上方看是"顺时针"才是正面朝上，对照ForeverTerrainFrameworkComponent::BuildLevel的验证过的模式。
	outTriangles.Add(base); outTriangles.Add(base + 1); outTriangles.Add(base + 2);
	outTriangles.Add(base); outTriangles.Add(base + 2); outTriangles.Add(base + 3);
}

void UForeverRoadnetFrameworkComponent::BuildJunctionMeshes() {
	if (!map || !junctionMesh) return;

	// 贴地的路口和架空的路口(中心比地形高出JUNCTION_ELEVATED_HEIGHT以上，即桥上)各一份：前者不投影，后者照常投影。
	struct FJunctionBuffers {
		TArray<FVector> vertices;
		TArray<int32> triangles;
		TArray<FVector2D> uvs;
	};
	FJunctionBuffers ground, elevated;

	for (RoadJunction* junction : map->GetJunctions()) {
		const vector<RoadJunctionApproach>& approaches = junction->GetApproaches();
		if (approaches.size() < 2) continue;

		Intersection* node = junction->GetNode();
		if (!node) continue;
		FJunctionBuffers& buffer = node->GetZ() - map->SampleHeight(node->GetX(), node->GetY()) > JUNCTION_ELEVATED_HEIGHT ? elevated : ground;
		TArray<FVector>& vertices = buffer.vertices;
		TArray<int32>& triangles = buffer.triangles;
		TArray<FVector2D>& uvs = buffer.uvs;

		// 中心点/curb点各自取真实曲线高度(node->GetZ()/ap.curbZ，地图单位)：隧道场景下路口可能埋在
		// 地下，curb点沿不同road采样高度不一定相同(见roadnet.h curbZ注释)，扇形三角化允许顶点独立取高度。
		int32 centerIdx = vertices.Num();
		vertices.Add(FVector(node->GetX() * ROAD_WORLD_SCALE, node->GetY() * ROAD_WORLD_SCALE, node->GetZ() * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON));
		uvs.Add(FVector2D(0.5f, 0.5f));

		// 边界点序列：curbRight[0], curbLeft[0], curbRight[1], curbLeft[1], ...按approach.angle
		// (已经在RoadJunction::Build里排好序)——(right_i,left_i)是road i自己的"开口"宽度，
		// (left_i,right_{i+1})是road i与road i+1之间的"桥接"边，两类边交替围成路口多边形。
		TArray<int32> boundaryIdx;
		for (const RoadJunctionApproach& ap : approaches) {
			float curbWorldZ = ap.curbZ * ROAD_WORLD_SCALE + ROADNET_HEIGHT_EPSILON;
			// 开口边优先用贴着路口那一节路面的真实端边(BuildRoadInstances记录的)，曲线路上才不会和路面之间张开楔形缝；
			// 没记录(这一端是开口/没铺出路面)就用Core算的curb点。顺序约定同Core：起点端curbLeft=side0、curbRight=side1，终点端相反。
			std::pair<float, float> curbRight = ap.curbRight, curbLeft = ap.curbLeft;
			if (const TPair<FVector2D, FVector2D>* edge = junctionEdges.Find({ ap.road, ap.isStart })) {
				const FVector2D& side0 = edge->Key;
				const FVector2D& side1 = edge->Value;
				const FVector2D& leftPoint = ap.isStart ? side0 : side1;
				const FVector2D& rightPoint = ap.isStart ? side1 : side0;
				curbLeft = { static_cast<float>(leftPoint.X), static_cast<float>(leftPoint.Y) };
				curbRight = { static_cast<float>(rightPoint.X), static_cast<float>(rightPoint.Y) };
			}

			int32 rightIdx = vertices.Num();
			vertices.Add(FVector(curbRight.first * ROAD_WORLD_SCALE, curbRight.second * ROAD_WORLD_SCALE, curbWorldZ));
			uvs.Add(FVector2D(0.f, 0.f));
			boundaryIdx.Add(rightIdx);

			int32 leftIdx = vertices.Num();
			vertices.Add(FVector(curbLeft.first * ROAD_WORLD_SCALE, curbLeft.second * ROAD_WORLD_SCALE, curbWorldZ));
			uvs.Add(FVector2D(1.f, 1.f));
			boundaryIdx.Add(leftIdx);
		}

		// approaches按angle升序(标准数学逆时针)排列，boundaryIdx因此也是逆时针序——扇形三角化
		// 要反过来传(centerIdx,b,a)才是UE要的顺时针/正面朝上环绕，见AppendFlatRoadCube同一条注释。
		int32 m = boundaryIdx.Num();
		for (int32 i = 0; i < m; i++) {
			int32 a = boundaryIdx[i];
			int32 b = boundaryIdx[(i + 1) % m];
			triangles.Add(centerIdx); triangles.Add(b); triangles.Add(a);
		}
	}

	auto commit = [this](UProceduralMeshComponent* mesh, const FJunctionBuffers& buffer) {
		if (!mesh || buffer.triangles.Num() == 0) return;
		mesh->CreateMeshSection(0, buffer.vertices, buffer.triangles,
			TArray<FVector>(), buffer.uvs, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		if (junctionMaterial) mesh->SetMaterial(0, junctionMaterial);
	};
	commit(junctionMesh, ground);
	commit(junctionElevatedMesh, elevated);
}

