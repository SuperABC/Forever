#include "Element/BuildingElement.h"

#include "Element/AssetElement.h"
#include "Element/FurnitureCollision.h"
#include "Element/LampElement.h"
#include "Element/CompoundCollisionComponent.h"
#include "Framework/CoreGuard.h"
#include "Framework/ForeverAssetFrameworkComponent.h"

#include "Framework/ForeverBuildingFrameworkComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverPropFrameworkComponent.h"
#include "Framework/ForeverRoomLightFrameworkComponent.h"
#include "Framework/ForeverStoryFrameworkComponent.h"
#include "Player/ForeverPlayerController.h"
#include "UI/MeetOptionWidget.h"

#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

#include "map/map.h"
#include "map/building.h"
#include "map/cabin.h"
#include "map/front.h"
#include "map/room.h"
#include "map/zone.h"
#include "map/geometry.h"
#include "player/player.h"
#include "player/asset.h"
#include "story/event.h"

#include <algorithm>

#define BUILDING_WORLD_SCALE MapGeometry::kMapUnitCm
// Building没有真实高度数据，楼层cube统一从这个高度起算(相当于室外地坪grade)；它同时是地上1楼地板和地下1楼天花板共用的Z。
// 必须小于地形mesh自己的z-fighting偏移(HEIGHT_EPSILON 0.002地图单位 x BUILDING_WORLD_SCALE = 2.f)：否则地下室天花板会从地面里冒出来一截；
// 又必须大于0，与地形之间留1个世界单位间隙，避免共面z-fighting。这不是彻底修复：目前仍不采样building位置的真实地形高度，
// 只对"可建造的lot地形高度恒为0"成立，将来lot允许在非0高度地形上时需改成按位置采样SampleHeight()(见BuildingElement.md待办)。
#define BUILDING_HEIGHT_EPSILON 1.f
// 墙体厚度(地图单位)，照抄老工程BuildingBase.cpp::ConstructQuad里写死的0.01f。
#define BUILDING_WALL_THICKNESS MapGeometry::kWallThickness
// 天花板slab整体上移、地板slab整体下移的世界单位(cm)，避免slab顶/底面和墙顶/墙底共面z-fighting，见BuildFloorSection。
#define BUILDING_SLAB_Z_SHIFT MapGeometry::kSlabWorldShiftCm
// UE标准立方体静态网格(/Game/Asset/Core/Common/Mesh/Cube.Cube)的原生边长(cm)——AddCubeInstance/
// SpawnMesh用这个值把它缩放到目标尺寸，缩放系数=目标尺寸/这个原生边长。
#define BUILDING_CUBE_MESH_SIZE 100.f
// building碰撞盒在X/Y/Z三个方向各放大的量(地图单位)，和Room碰撞盒的-0.01配对，保证两者
// 贴合的边界不会因为完全重合而在Overlap判定上抖动。
#define BUILDING_COLLISION_MARGIN 0.01f
// Room碰撞盒四周和顶面各缩小的量(地图单位，0.005=5cm)，和上面BUILDING_COLLISION_MARGIN的+0.01错开，贴合边界不会完全重合。
// 物品离开房间按"原点出了这个盒子"判断，缩得越多，贴墙放的物品越容易被误判成出了房间，所以只缩5cm(2026-11-29从10cm改小)。
#define ROOM_COLLISION_MARGIN 0.005f
// Room碰撞盒底面只比地板高这么多(cm)，不缩ROOM_COLLISION_MARGIN那么多：放在地板上的小物品(汉堡)也要和盒子重叠，
// 才能在被推出房间时收到EndOverlap。和下一层房间盒顶面(缩了ROOM_COLLISION_MARGIN)之间仍隔着6cm。
#define ROOM_FLOOR_MARGIN_CM 1.f

// 地板/天花板slab的厚度(地图单位，照抄老工程Ceiling/Ground的0.02f)。铺slab、坡道的摆放高度、家具落在地板面上都要用。
static constexpr float kSlabThickness = MapGeometry::kSlabThickness;

using namespace std;

namespace {
	void BuildingAppendQuadDoubleSided(TArray<FVector>& vertices, TArray<int32>& triangles,
		const FVector& v00, const FVector& v10, const FVector& v11, const FVector& v01) {
		int32 base = vertices.Num();
		vertices.Add(v00); vertices.Add(v10); vertices.Add(v11); vertices.Add(v01);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 1);
		triangles.Add(base); triangles.Add(base + 3); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 1); triangles.Add(base + 2);
		triangles.Add(base); triangles.Add(base + 2); triangles.Add(base + 3);
	}

	// 按显式给出的中心/半尺寸(世界单位)/Z范围(世界单位)/rotation(弧度)画一个cube——远处LOD
	// (整栋一个box)专用。
	void BuildingAppendFlatBoxExplicit(TArray<FVector>& vertices, TArray<int32>& triangles,
		float cx, float cy, float hx, float hy, float zBottom, float zTop, float rotation) {
		float c = FMath::Cos(rotation);
		float s = FMath::Sin(rotation);

		auto RotatedCorner = [&](float relX, float relY, float z) {
			return FVector(cx + relX * c - relY * s, cy + relX * s + relY * c, z);
			};

		FVector v000 = RotatedCorner(-hx, -hy, zBottom);
		FVector v100 = RotatedCorner(hx, -hy, zBottom);
		FVector v110 = RotatedCorner(hx, hy, zBottom);
		FVector v010 = RotatedCorner(-hx, hy, zBottom);
		FVector v001 = RotatedCorner(-hx, -hy, zTop);
		FVector v101 = RotatedCorner(hx, -hy, zTop);
		FVector v111 = RotatedCorner(hx, hy, zTop);
		FVector v011 = RotatedCorner(-hx, hy, zTop);

		BuildingAppendQuadDoubleSided(vertices, triangles, v001, v101, v111, v011); // 顶
		BuildingAppendQuadDoubleSided(vertices, triangles, v010, v110, v100, v000); // 底
		BuildingAppendQuadDoubleSided(vertices, triangles, v000, v100, v101, v001);
		BuildingAppendQuadDoubleSided(vertices, triangles, v100, v110, v111, v101);
		BuildingAppendQuadDoubleSided(vertices, triangles, v110, v010, v011, v111);
		BuildingAppendQuadDoubleSided(vertices, triangles, v010, v000, v001, v011);
	}

	// 楼体子矩形的世界中心：building的GetPosX/PosY()是整个Quad的中心，楼体相对它有个未旋转局部坐标系下的偏移
	// (GetBodyOffsetX/Y())，要跟着building的rotation一起转。只给远处LOD(整栋一个box)用，楼层内任意点见ComputeWorldPosition。
	void ComputeBodyWorldCenter(const Building& building, float& outCx, float& outCy) {
		float cx = building.GetPosX() * BUILDING_WORLD_SCALE;
		float cy = building.GetPosY() * BUILDING_WORLD_SCALE;
		float rot = building.GetRotation();
		float c = FMath::Cos(rot), s = FMath::Sin(rot);
		float offX = building.GetBodyOffsetX() * BUILDING_WORLD_SCALE;
		float offY = building.GetBodyOffsetY() * BUILDING_WORLD_SCALE;
		outCx = cx + offX * c - offY * s;
		outCy = cy + offX * s + offY * c;
	}

	// 玩家到旋转后的楼体矩形(body)最近边的水平距离(UE世界单位)，在楼体轮廓内为0。
	// LOD按楼体边界算，不再按到building整块footprint中心的距离：大楼角落的玩家也应该离楼体很近。
	float BodyHorizontalBoundaryDistance(const Building& building, float worldX, float worldY) {
		float cx, cy;
		ComputeBodyWorldCenter(building, cx, cy);
		const float dx = worldX - cx, dy = worldY - cy;
		const float rot = building.GetRotation();
		const float c = FMath::Cos(rot), s = FMath::Sin(rot);
		const float localX = dx * c + dy * s;
		const float localY = -dx * s + dy * c;
		const float halfX = building.GetBodySizeX() * 0.5f * BUILDING_WORLD_SCALE;
		const float halfY = building.GetBodySizeY() * 0.5f * BUILDING_WORLD_SCALE;
		const float outX = FMath::Max(FMath::Abs(localX) - halfX, 0.f);
		const float outY = FMath::Max(FMath::Abs(localY) - halfY, 0.f);
		return FMath::Sqrt(outX * outX + outY * outY);
	}

	// 把Floor局部坐标(原点在楼体左下角，未旋转——Core侧Stair/Corridor/Room等InstanciateQuad()
	// 换算出来的坐标系，和Building::LocalToWorld同一套约定)转换成世界坐标(UE世界单位)——和
	// ComputeBodyWorldCenter是同一个公式，只是这里支持楼体内部任意一点，不止楼体中心。
	void ComputeWorldPosition(const Building& building, float localX, float localY,
		float& outWorldX, float& outWorldY) {
		float relX = localX - building.GetBodySizeX() * 0.5f + building.GetBodyOffsetX();
		float relY = localY - building.GetBodySizeY() * 0.5f + building.GetBodyOffsetY();
		float rot = building.GetRotation();
		float c = FMath::Cos(rot), s = FMath::Sin(rot);
		outWorldX = (building.GetPosX() + relX * c - relY * s) * BUILDING_WORLD_SCALE;
		outWorldY = (building.GetPosY() + relX * s + relY * c) * BUILDING_WORLD_SCALE;
	}

	// 整栋建筑的Z范围(世界单位)——最深地下室的底到最高楼层的顶，供远处LOD的单体cube使用。
	void ComputeFullZRange(const Building& building, float& outZBottom, float& outZTop) {
		const vector<float>& heights = building.GetFloorHeights();
		int32 basements = building.GetBasementCount();
		float totalBasementDepth = 0.f;
		for (int32 i = 0; i < basements; i++) totalBasementDepth += heights[i];
		float totalAboveHeight = 0.f;
		for (int32 i = basements; i < static_cast<int32>(heights.size()); i++) totalAboveHeight += heights[i];
		float grade = BUILDING_HEIGHT_EPSILON + building.GetGroundZ() * BUILDING_WORLD_SCALE; // 地坪世界高度(平台地块>0)
		outZBottom = grade - totalBasementDepth * BUILDING_WORLD_SCALE;
		outZTop = grade + totalAboveHeight * BUILDING_WORLD_SCALE;
	}

	// 一个开口(门/窗)在这一侧墙上的位置——x1/x2沿墙方向(局部坐标，相对这面墙起点horizBase的
	// 偏移量，不是绝对局部坐标)，y1/y2是离楼板的高度(世界单位)。门/窗对墙体开洞分段来说完全
	// 一样(都只是缺口)，这次不再摆窗户网格，不需要区分门/窗类型。
	// Stair/Ramp网格朝向 = building世界旋转 + 自己的局部direction(0-3，NORTH=0°/EAST=90°/SOUTH=180°/WEST=270°，已在模板解析时按face预旋转)。
	// WEST/EAST要交换sizeX/sizeY：旋转90°/270°后局部X/Y与世界X/Y互换，缩放必须按局部轴给，否则楼梯长宽比错。
	void ComputeDirectionalMeshTransform(int direction, float sizeX, float sizeY, float buildingRotation,
		float& outSizeX, float& outSizeY, float& outRotation) {
		const bool swapXY = direction == FACE_WEST || direction == FACE_EAST;
		outSizeX = swapXY ? sizeY : sizeX;
		outSizeY = swapXY ? sizeX : sizeY;
		outRotation = buildingRotation + FMath::DegreesToRadians(MapGeometry::FaceYawDegrees(direction));
	}

	// 电梯轿厢单步推进：状态(z, v)，v带符号(向上为正)，目标可随时改。每个子步：
	// 1) 速度背离目标：以加速度a减速，过零后自然反向加速；
	// 2) 速度朝向目标且剩余距离不够以a刹停：按v²/(2*剩余)精确减速刚好停在目标(所需减速度超过1.5a说明来不及，就按a刹车冲过再折返)；
	// 3) 否则以a加速到不超过cruiseSpeed。速度只在这里累积，所以中途改目标速度始终连续。返回是否已到站(z=targetZ、v=0)。
	bool StepCabin(float& z, float& v, float targetZ, float cruiseSpeed, float accel, float deltaSeconds) {
		constexpr float kArriveDistance = 0.5f;
		int32 steps = FMath::Max(1, FMath::CeilToInt(deltaSeconds * 60.f));
		float h = deltaSeconds / steps;
		for (int32 i = 0; i < steps; i++) {
			float rem = targetZ - z;
			float d = rem >= 0.f ? 1.f : -1.f;
			float remAbs = FMath::Abs(rem);
			if (remAbs <= kArriveDistance && FMath::Abs(v) <= accel * h * 3.f) {
				z = targetZ;
				v = 0.f;
				return true;
			}

			float toward = v * d;
			if (toward < 0.f) {
				v += d * accel * h;
			}
			else if (remAbs <= toward * toward / (2.f * accel)) {
				float need = toward * toward / (2.f * FMath::Max(remAbs, KINDA_SMALL_NUMBER));
				float decel = need <= accel * 1.5f ? need : accel;
				float newToward = toward - decel * h;
				v = d * FMath::Max(newToward, 0.f);
			}
			else {
				v = d * FMath::Min(toward + accel * h, cruiseSpeed);
			}

			float prevRem = rem;
			z += v * h;
			// 一步里正好穿过目标且速度已经很小：直接吸附到站，避免在目标两侧抖。
			if ((targetZ - z) * prevRem <= 0.f && FMath::Abs(v) <= accel * h * 3.f) {
				z = targetZ;
				v = 0.f;
				return true;
			}
		}
		return false;
	}

	// 电梯门口触发盒的深度(地图单位)：从井道开口平面往外2米。
	constexpr float kElevatorFrontDepth = 0.2f;
	// 电梯门口触发盒的宽(相对开口宽)比例，居中缩。
	constexpr float kElevatorMarkerScale = 0.8f;
	// 轿厢内触发盒的宽(相对轿厢宽)/高(相对层高)比例，底贴轿厢地板。
	constexpr float kElevatorInnerScale = 0.8f;
	// 轿厢内触发盒沿开口方向的深度(相对轿厢进深)，从轿厢门平面往里。
	constexpr float kElevatorInnerDepthScale = 0.5f;
}

ABuildingElement::ABuildingElement() {
	PrimaryActorTick.bCanEverTick = true;

	elementRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ElementRoot"));
	RootComponent = elementRoot;
	// 这个Actor整个生命周期都不会移动(纯粹是"这栋楼的组件挂载点")，见
	// AForeverFrameworkActor::sceneRoot同一条Mobility注释。
	elementRoot->SetMobility(EComponentMobility::Static);
}

void ABuildingElement::Init(Building* inBuilding, UForeverBuildingFrameworkComponent* inFramework) {
	building = inBuilding;
	framework = inFramework;
	if (!building) return;
	elementsByBuilding.Add(building, this);

	nearFloorCount = building->GetBasementCount() + building->GetLayerCount();
	nearComponentsByFloor.SetNum(nearFloorCount);
	nearFurnitureCollisionByFloor.SetNum(nearFloorCount);

	RegisterSceneProps();

	// 名字快照在这里烘焙好，Overlap回调绝不解引用building——和EndPlay处理同一套安全原则。
	buildingNameOnly = building->GetName();
	zoneNameOnly = building->GetParentZone() ? building->GetParentZone()->GetName() : std::string();

	// 外壳(墙/地板/天花板)由Tick在世界生成完后排进队列建出来；进出建筑/房间的检测盒随近处LOD
	// 生成和销毁(见BuildTriggers/BuildFloorExtras/ClearNearSections)，Init里不建。
	// 0层建筑(只有自定义模型/植被，没有楼体)没有外壳，也没有进出检测盒(高度为0)，见BuildingElement.md"自定义模型"一节。
}

TMap<const Building*, TWeakObjectPtr<ABuildingElement>> ABuildingElement::elementsByBuilding;

Building* ABuildingElement::FindBuildingOfBox(UPrimitiveComponent* box) const {
	return (box && box == collisionBox.Get()) ? building : nullptr;
}

ABuildingElement* ABuildingElement::FindForBuilding(const Building* inBuilding) {
	const TWeakObjectPtr<ABuildingElement>* found = elementsByBuilding.Find(inBuilding);
	return found ? found->Get() : nullptr;
}

void ABuildingElement::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	if (building) {
		const TWeakObjectPtr<ABuildingElement>* found = elementsByBuilding.Find(building);
		if (found && found->Get() == this) elementsByBuilding.Remove(building);
	}
	building = nullptr;
	if (framework.IsValid() && !scenePropIds.IsEmpty()) {
		const AForeverFrameworkActor* actor = Cast<AForeverFrameworkActor>(framework->GetOwner());
		if (UForeverPropFrameworkComponent* props = actor ? actor->GetPropFramework() : nullptr) for (int32 id : scenePropIds) props->RemoveProp(id);
	}
	scenePropIds.Empty();
	// ElevatorCabin*/ElevatorFront*随Map一起失效——Overlap/Refresh回调都先判building。
	for (FElevatorCabin& cabin : cabins) cabin.cabin = nullptr;
	for (FElevatorFront& front : fronts) front.front = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ABuildingElement::BuildShell() {
	// 整栋楼所有楼层一次建完，实例都排进框架组件合并的ISM；全城最后一栋建完时框架一次性提交。
	for (int32 i = 0; i < nearFloorCount; i++) BuildFloorSection(i, /*shell=*/true, /*extras=*/false);
	BuildOpenAirFurniture();
	if (framework.IsValid()) framework->NotifyShellBuilt();
}

void ABuildingElement::BuildCollisionBox() {
	if (!building) return;

	// 水平=body矩形(和远处LOD灰box同一个框)，垂直=整栋楼Z范围，三个方向各+0.01(地图单位)——
	// 和Room碰撞盒的-0.01配对，两者贴合的边界不会因为完全重合而在Overlap判定上抖动。
	float cx, cy;
	ComputeBodyWorldCenter(*building, cx, cy);
	float margin = BUILDING_COLLISION_MARGIN * BUILDING_WORLD_SCALE;
	float hx = building->GetBodySizeX() * 0.5f * BUILDING_WORLD_SCALE + margin;
	float hy = building->GetBodySizeY() * 0.5f * BUILDING_WORLD_SCALE + margin;
	float zBottom, zTop;
	ComputeFullZRange(*building, zBottom, zTop);
	zBottom -= margin;
	zTop += margin;
	float cz = (zBottom + zTop) * 0.5f;
	float hz = (zTop - zBottom) * 0.5f;

	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	box->SetBoxExtent(FVector(hx, hy, hz));
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetupAttachment(elementRoot);
	box->SetMobility(EComponentMobility::Static);
	box->SetWorldLocation(FVector(cx, cy, cz));
	box->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(building->GetRotation()), 0.f));
	box->OnComponentBeginOverlap.AddDynamic(this, &ABuildingElement::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &ABuildingElement::OnOverlapEnd);
	box->RegisterComponent();

	collisionBox = box;
	box->UpdateOverlaps(); // 运行中才建的盒子：玩家已经站在里面时主动刷新一次重叠，补发BeginOverlap
}

namespace {
	UForeverStoryFrameworkComponent* FindBuildingStoryFramework(UWorld* world) {
		AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
			UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
		return framework ? framework->GetStoryFramework() : nullptr;
	}

	// 进出事件只发给这栋建筑自己的Script：按名字现查(碰撞盒回调里只烘焙了名字，不持有Building*)。
	Script* FindBuildingScript(UWorld* world, const std::string& buildingName) {
		AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
			UGameplayStatics::GetActorOfClass(world, AForeverFrameworkActor::StaticClass()));
		Map* map = framework ? framework->GetMap() : nullptr;
		Building* building = map ? map->GetBuilding(buildingName) : nullptr;
		return building ? building->GetScript() : nullptr;
	}
}

void ABuildingElement::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnOverlapBegin")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn) return;
	if (UForeverStoryFrameworkComponent* storyFramework = FindBuildingStoryFramework(GetWorld())) {
		EnterBuildingEvent event(zoneNameOnly, buildingNameOnly);
		storyFramework->BroadcastPlayerLocation(event, "building", buildingNameOnly, /*entering=*/true,
			FindBuildingScript(GetWorld(), buildingNameOnly));
	}
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnOverlapEnd")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn) return;
	if (UForeverStoryFrameworkComponent* storyFramework = FindBuildingStoryFramework(GetWorld())) {
		LeaveBuildingEvent event(zoneNameOnly, buildingNameOnly);
		storyFramework->BroadcastPlayerLocation(event, "building", buildingNameOnly, /*entering=*/false,
			FindBuildingScript(GetWorld(), buildingNameOnly));
	}
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::BuildRoomCollisionBoxes(int32 onlyLevel) {
	if (!building) return;

	// Room局部矩形按Building::LocalToWorld换算世界中心+building旋转，垂直范围是Room所在楼层的Z范围，
	// 四周和顶面各缩ROOM_COLLISION_MARGIN(5cm)，与building碰撞盒的各+0.01错开，贴合边界不会因完全重合而在Overlap判定上抖动。
	const vector<float>& floorHeights = building->GetFloorHeights();
	int32 basements = building->GetBasementCount();
	float margin = ROOM_COLLISION_MARGIN * BUILDING_WORLD_SCALE;

	for (Room* room : building->GetRooms()) {
		if (!room) continue;

		int32 level = room->GetLayer();
		if (level != onlyLevel) continue;
		int32 idx = basements + level;
		if (idx < 0 || idx >= static_cast<int32>(floorHeights.size())) continue;
		float floorHeight = floorHeights[idx];

		float hx = room->GetSizeX() * 0.5f * BUILDING_WORLD_SCALE - margin;
		float hy = room->GetSizeY() * 0.5f * BUILDING_WORLD_SCALE - margin;
		float floorBaseZ = building->GetFloorWorldZ(level);
		float zBottom = BUILDING_HEIGHT_EPSILON + floorBaseZ * BUILDING_WORLD_SCALE + ROOM_FLOOR_MARGIN_CM;
		float zTop = BUILDING_HEIGHT_EPSILON + (floorBaseZ + floorHeight) * BUILDING_WORLD_SCALE - margin;
		if (hx <= 0.f || hy <= 0.f || zTop <= zBottom) continue; // 房间/楼层太薄，缩小后变成非法尺寸

		float wx, wy;
		ComputeWorldPosition(*building, room->GetPosX(), room->GetPosY(), wx, wy);
		float cz = (zBottom + zTop) * 0.5f;
		float hz = (zTop - zBottom) * 0.5f;

		UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
		box->SetBoxExtent(FVector(hx, hy, hz));
		box->SetCollisionProfileName(TEXT("Trigger"));
		box->SetupAttachment(elementRoot);
		box->SetMobility(EComponentMobility::Static);
		box->SetWorldLocation(FVector(wx, wy, cz));
		box->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(building->GetRotation()), 0.f));
		box->OnComponentBeginOverlap.AddDynamic(this, &ABuildingElement::OnRoomOverlapBegin);
		box->OnComponentEndOverlap.AddDynamic(this, &ABuildingElement::OnRoomOverlapEnd);
		box->RegisterComponent();

		roomBoxLabels.Add(box, room);
		box->UpdateOverlaps(); // 同building盒：补发玩家已站在里面的BeginOverlap
		DetachAssetsOutside(room, box);
	}
}

bool ABuildingElement::IsInsideBox(const UBoxComponent* box, const FVector& point) {
	const FVector local = box->GetComponentTransform().InverseTransformPosition(point);
	const FVector extent = box->GetUnscaledBoxExtent();
	return FMath::Abs(local.X) <= extent.X && FMath::Abs(local.Y) <= extent.Y && FMath::Abs(local.Z) <= extent.Z;
}

UForeverAssetFrameworkComponent* ABuildingElement::FindAssetFramework() const {
	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	return frameworkActor ? frameworkActor->GetAssetFramework() : nullptr;
}

void ABuildingElement::DetachAssetsOutside(Room* room, const UBoxComponent* box) {
	// 盒子没建的时候被推出房间的物品收不到EndOverlap：盒子建好时按Core里这个房间持有的物品的位置补判一次，
	// 不在盒子里的转成直接放在场景里的物品。位置向物品组件要(有实体取实体的实际位置，Core的摆位那时还没写回)。
	UForeverAssetFrameworkComponent* assets = FindAssetFramework();
	if (!assets || room->GetAssets().empty()) return;
	TArray<Asset*> outside; // 先收集：转出去会改Room::assets
	for (const auto& [name, asset] : room->GetAssets()) {
		if (!asset || asset->IsFixture()) continue;
		FVector location;
		if (assets->GetCurrentLocation(asset, location) && !IsInsideBox(box, location)) outside.Add(asset);
	}
	for (Asset* asset : outside) assets->DetachFromRoom(asset, room);
}

void ABuildingElement::OnRoomOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnRoomOverlapBegin")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn) return;
	Room** roomPtr = roomBoxLabels.Find(OverlappedComponent);
	if (!roomPtr || !*roomPtr) return;
	Room* room = *roomPtr;

	// 真实物理位置——不是老工程的剧情/场景语义，见Source/Core/player/asset.md、
	// player.h"武器只挂肩膀"一节旁边的说明。同时碰着两个房间(站在门口)时算后进的那个，离开时的处理见OnRoomOverlapEnd。
	if (AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		if (Player* player = frameworkActor->GetPlayer()) {
			player->SetCurrentRoom(room);
		}
		if (UForeverStoryFrameworkComponent* storyFramework = frameworkActor->GetStoryFramework()) {
			EnterRoomEvent event(zoneNameOnly, buildingNameOnly, room->GetName());
			storyFramework->BroadcastPlayerLocation(event, "room", room->GetName(), /*entering=*/true, room->GetScript());
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::OnRoomOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnRoomOverlapEnd")
	// 物品被推/踢出了房间：所有权从Room::assets转给Player::worldAssets(直接放在场景里，不属于任何房间)。
	if (AAssetElement* element = Cast<AAssetElement>(OtherActor)) {
		// 只认物品本体(根网格)；它自己的选项触发盒也会和房间盒重叠。物品流式销毁时UE也补发EndOverlap，不算。
		if (OtherComp != element->GetRootComponent() || element->IsActorBeingDestroyed()) return;
		UBoxComponent* box = Cast<UBoxComponent>(OverlappedComponent);
		Room** roomPtr = roomBoxLabels.Find(OverlappedComponent);
		if (!box || !roomPtr || !*roomPtr || !element->GetAsset()) return;
		// 房间盒随近处LOD销毁时UE也补发EndOverlap：物品原点还在盒子里就不是真的出去了。
		if (IsInsideBox(box, element->GetActorLocation())) return;
		if (UForeverAssetFrameworkComponent* assets = FindAssetFramework()) assets->DetachFromRoom(element->GetAsset(), *roomPtr);
		return;
	}
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn) return;
	Room** roomPtr = roomBoxLabels.Find(OverlappedComponent);
	if (!roomPtr || !*roomPtr) return;
	Room* room = *roomPtr;

	if (AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()))) {
		if (Player* player = frameworkActor->GetPlayer()) {
			// 人有宽度，过门时先碰到新房间、后离开旧房间：离开的不是当前房间就不动；离开的是当前房间(探头又退回来)，
			// 换成身体还碰着的另一个房间，一个都没有才算不在房间里。
			if (player->GetCurrentRoom() == room) {
				Room* remaining = nullptr;
				for (const auto& [box, other] : roomBoxLabels) {
					if (box != OverlappedComponent && box && box->IsOverlappingActor(pawn)) { remaining = other; break; }
				}
				player->SetCurrentRoom(remaining);
			}
		}
		if (UForeverStoryFrameworkComponent* storyFramework = frameworkActor->GetStoryFramework()) {
			LeaveRoomEvent event(zoneNameOnly, buildingNameOnly, room->GetName());
			storyFramework->BroadcastPlayerLocation(event, "room", room->GetName(), /*entering=*/false, room->GetScript());
		}
	}
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::AddCubeInstance(float centerX, float centerY, float centerZ,
	float sizeX, float sizeY, float sizeZ, float rotation, UMaterialInterface* material) {
	if (!framework.IsValid() || !building) return;
	// 不在这里建组件：实例交给框架组件全城合并的ISM，等全部建筑的外壳排完一次性提交。
	FTransform worldTransform(
		FRotator(0.f, FMath::RadiansToDegrees(rotation), 0.f),
		FVector(centerX, centerY, centerZ),
		FVector(sizeX / BUILDING_CUBE_MESH_SIZE, sizeY / BUILDING_CUBE_MESH_SIZE,
			sizeZ / BUILDING_CUBE_MESH_SIZE));
	framework->QueueShellCube(this, FVector2D(building->GetPosX(), building->GetPosY()), worldTransform, ShellFrame(rotation), material);
}

void ABuildingElement::AddBoxInstance(float centerX, float centerY, float centerZ,
	float sizeX, float sizeY, float sizeZ, float rotation, const FBoxMaterialKey& key) {
	// 六面同一种材质的走单材质Cube：池子少、绘制段少。
	if (key.IsUniform()) {
		AddCubeInstance(centerX, centerY, centerZ, sizeX, sizeY, sizeZ, rotation, key.slots[0]);
		return;
	}
	if (!framework.IsValid() || !building) return;
	// 同AddCubeInstance。Box同样约定边长BUILDING_CUBE_MESH_SIZE。
	FTransform worldTransform(
		FRotator(0.f, FMath::RadiansToDegrees(rotation), 0.f),
		FVector(centerX, centerY, centerZ),
		FVector(sizeX / BUILDING_CUBE_MESH_SIZE, sizeY / BUILDING_CUBE_MESH_SIZE,
			sizeZ / BUILDING_CUBE_MESH_SIZE));
	framework->QueueShellBox(this, FVector2D(building->GetPosX(), building->GetPosY()), worldTransform, ShellFrame(rotation), key);
}

FBoxMaterialKey ABuildingElement::ResolveBox(const SurfaceStyle* style, UMaterialInstanceDynamic* fallback) const {
	FBoxMaterialKey key;
	for (int32 side = 0; side < SURFACE_SIDE_COUNT; side++) {
		key.slots[side] = style ? framework->ResolveSurface(style->materials[side], fallback) : fallback;
	}
	return key;
}

FShellFrame ABuildingElement::ShellFrame(float rotation) const {
	FShellFrame frame;
	frame.cosR = FMath::Cos(rotation);
	frame.sinR = FMath::Sin(rotation);
	float wx, wy;
	ComputeWorldPosition(*building, 0.f, 0.f, wx, wy);
	frame.origin = FVector(wx, wy, BUILDING_HEIGHT_EPSILON + building->GetGroundZ() * BUILDING_WORLD_SCALE);
	return frame;
}

UStaticMeshComponent* ABuildingElement::SpawnMesh(float centerX, float centerY, float centerZ,
	float sizeX, float sizeY, float sizeZ, float rotation, UStaticMesh* mesh, UMaterialInterface* material,
	bool isMovable) {
	if (!mesh) return nullptr;

	UStaticMeshComponent* comp = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	comp->SetStaticMesh(mesh);
	comp->SetupAttachment(elementRoot);
	// isMovable只有电梯轿厢会传true(每帧都要SetWorldLocation播动画)；楼梯/坡道摆好之后不再
	// 移动，必须是Static——和SpawnCube同一个理由，都要在RegisterComponent()之前设好
	// mobility+world transform。
	comp->SetMobility(isMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	comp->SetGenerateOverlapEvents(false);
	comp->SetWorldLocation(FVector(centerX, centerY, centerZ));
	comp->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(rotation), 0.f));
	// 楼梯/坡道/轿厢资产约定包围盒是边长BUILDING_CUBE_MESH_SIZE(100，和SpawnCube的单位立方体
	// Cube.Cube同一个换算基准)的正方体——同一份"资产层面统一缩放"的约定，保证以后换成
	// 不同美术资产，只要包围盒同样是这个单位大小就能直接互相替换，不用改代码。
	comp->SetWorldScale3D(FVector(sizeX / BUILDING_CUBE_MESH_SIZE, sizeY / BUILDING_CUBE_MESH_SIZE,
		sizeZ / BUILDING_CUBE_MESH_SIZE));
	if (material) comp->SetMaterial(0, material);
	comp->RegisterComponent();
	AddInstanceComponent(comp);
	return comp;
}

void ABuildingElement::BuildWallsForElement(float floorBaseZ, float floorHeight,
	float elemCenterX, float elemCenterY, float elemSizeX, float elemSizeY,
	bool wallWest, bool wallEast, bool wallNorth, bool wallSouth,
	const unordered_map<int, vector<array<float, 8>>>& doors,
	const unordered_map<int, vector<array<float, 8>>>& windows,
	UMaterialInstanceDynamic* wallMaterial, const SurfaceStyle* styles) {
	// floorBaseZ是Building::GetFloorWorldZ(level)的值：地图单位、含地块平台高度(GetGroundZ)的楼层底部
	// 高度(basements为负、地上楼层为正，见building.h)，不含BUILDING_HEIGHT_EPSILON这个纯
	// 渲染层的"避免和地形共面z-fighting"偏移——这里换算世界Z时要把grade偏移加回来，和
	// ComputeFullZRange同一套约定。
	float rotation = building->GetRotation();
	float floorBottomWorldZ = BUILDING_HEIGHT_EPSILON + floorBaseZ * BUILDING_WORLD_SCALE;
	float floorTopWorldZ = BUILDING_HEIGHT_EPSILON + (floorBaseZ + floorHeight) * BUILDING_WORLD_SCALE;

	const auto wallFaces = MapGeometry::MakeWallFaces(elemCenterX, elemCenterY, elemSizeX, elemSizeY);
	struct FFaceInfo { bool enabled; int32 dir; };
	const FFaceInfo faces[4] = {
		{ wallWest, FACE_WEST }, { wallEast, FACE_EAST }, { wallNorth, FACE_NORTH }, { wallSouth, FACE_SOUTH },
	};

	for (const FFaceInfo& entry : faces) {
		if (!entry.enabled) continue;
		const int32 dir = entry.dir;
		const MapGeometry::WallFace& face = wallFaces[dir];
		if (face.horizSpan <= 0.f) continue;

		vector<MapGeometry::WallOpening> openings;
		auto collect = [&](const unordered_map<int, vector<array<float, 8>>>& holes) {
			auto it = holes.find(dir);
			if (it == holes.end()) return;
			for (const array<float, 8>& p : it->second) {
				openings.push_back(MapGeometry::DecodeWallOpening(p, face, floorHeight));
			}
			};
		collect(doors);
		collect(windows);

		// 按沿墙方向的localX/localY(alongY决定跨墙坐标固定用acrossFixed，沿墙坐标用segCenter)
		// 生成一段墙体cube，zBot/zTop是世界坐标——照抄老工程BuildingBase.cpp::ConstructQuad
		// 的makePos/makeSize思路，只是这次每段都是独立组件，不是往同一个PMC里追加顶点。
		// 六个面各自的材质，整面墙共用同一份：门窗洞口切出的每一段(过梁、窗台)都继承它。
		const FBoxMaterialKey wallKey = ResolveBox(styles ? &styles[dir] : nullptr, wallMaterial);

		auto spawnWallBox = [&](float segStart, float segEnd, float zBot, float zTop) {
			if (segEnd <= segStart || zTop <= zBot) return;
			float segCenter = (segStart + segEnd) * 0.5f;
			float segLen = segEnd - segStart;
			// 西/北边的墙往+方向、东/南边的墙往-方向，即朝元素内部偏移。
			// 偏移量=1/4墙厚：相邻元素共用的边上两堵墙中心错开半个墙厚、部分重叠但不共面，材质不同时不会z-fighting。
			float inward = (dir == FACE_WEST || dir == FACE_NORTH ? 1.f : -1.f) * MapGeometry::kWallInset;
			float across = face.acrossFixed + inward;
			float localX = face.alongY ? across : segCenter;
			float localY = face.alongY ? segCenter : across;
			float wx, wy;
			ComputeWorldPosition(*building, localX, localY, wx, wy);
			float sizeXWorld = (face.alongY ? BUILDING_WALL_THICKNESS : segLen) * BUILDING_WORLD_SCALE;
			float sizeYWorld = (face.alongY ? segLen : BUILDING_WALL_THICKNESS) * BUILDING_WORLD_SCALE;
			float wz = (zBot + zTop) * 0.5f;
			float sizeZWorld = zTop - zBot;
			AddBoxInstance(wx, wy, wz, sizeXWorld, sizeYWorld, sizeZWorld, rotation, wallKey);
			};

		if (openings.empty()) {
			spawnWallBox(face.horizBase, face.horizBase + face.horizSpan, floorBottomWorldZ, floorTopWorldZ);
			continue;
		}

		sort(openings.begin(), openings.end(),
			[](const MapGeometry::WallOpening& a, const MapGeometry::WallOpening& b) { return a.x1 < b.x1; });

		float prevX = 0.f;
		for (const MapGeometry::WallOpening& opening : openings) {
			float segW = opening.x1 - prevX;
			if (segW > 0.f) {
				spawnWallBox(face.horizBase + prevX, face.horizBase + opening.x1, floorBottomWorldZ, floorTopWorldZ);
			}
			// y1/y2照抄老工程BuildingBase.cpp::ConstructQuad::processFace的约定——从天花板往下
			// 量，不是从地板往上量：y1是"开口顶到天花板"这段实心墙(过梁/门楣)的厚度，直接贴着
			// 天花板往下铺；y2是"开口底到天花板"的距离，(floorHeight-y2)才是"开口底到地板"这段
			// 实心墙(门槛/窗台)的厚度，贴着地板往上铺。
			if (opening.y1 > 0.f) {
				spawnWallBox(face.horizBase + opening.x1, face.horizBase + opening.x2,
					floorTopWorldZ - opening.y1 * BUILDING_WORLD_SCALE, floorTopWorldZ);
			}
			float thresholdH = floorHeight - opening.y2;
			if (thresholdH > 0.f) {
				spawnWallBox(face.horizBase + opening.x1, face.horizBase + opening.x2,
					floorBottomWorldZ, floorBottomWorldZ + thresholdH * BUILDING_WORLD_SCALE);
			}
			prevX = opening.x2;
		}
		float trailingW = face.horizSpan - prevX;
		if (trailingW > 0.f) {
			spawnWallBox(face.horizBase + prevX, face.horizBase + face.horizSpan, floorBottomWorldZ, floorTopWorldZ);
		}
		// 窗户这次不摆任何网格——窗户资产有问题，用户明确要求直接删掉窗户显示逻辑，只保留
		// 开洞几何(和门一样，只是墙上的一个缺口，不生成任何东西)。
	}
}

void ABuildingElement::BuildFloorSection(int32 floorIndex, bool shell, bool extras) {
	if (!building || !framework.IsValid()) return;
	if (floorIndex < 0 || floorIndex >= nearFloorCount) return;

	int32 level = floorIndex - building->GetBasementCount();
	const Floor* floor = building->GetFloor(level);
	if (!floor) return;

	// floorBaseZ(地图单位，含地块平台高度、不含BUILDING_HEIGHT_EPSILON这个纯渲染层偏移)直接
	// 用Core侧现成的GetFloorWorldZ()(=GetGroundZ()+GetFloorBaseZ())，不用像ComputeFullZRange那样另外反推。
	float floorBaseZ = building->GetFloorWorldZ(level);
	float floorHeight = building->GetFloorHeights()[floorIndex];

	// 材质/网格：按mod在AssignFloor里给这一层指定的FloorAssetSpec，留空用框架组件的默认值。
	UMaterialInstanceDynamic* wallMaterial = framework->GetDefaultWallMaterial();
	UMaterialInstanceDynamic* floorMaterial = framework->GetDefaultFloorMaterial();
	UMaterialInstanceDynamic* ceilingMaterial = framework->GetDefaultCeilingMaterial();
	UStaticMesh* stairMesh = framework->GetDefaultStairMesh();
	UStaticMesh* rampMesh = framework->GetDefaultRampMesh();
	// 这一层的FloorAssetSpec::buildShell==false(外观由AddDecoration的成品模型提供，整栋楼就是一个模型)：
	// 不构造墙壁(含楼梯/坡道/电梯井道墙)、地板、天花板，楼梯/坡道网格照常摆，见
	// BuildingElement.md"buildShell"一节。
	bool buildShell = true;
	if (const FloorLayoutSpec* spec = building->GetFloorSpec(level)) {
		const FloorAssetSpec& assets = spec->assets;
		wallMaterial = framework->ResolveMaterial(assets.wallMaterial, wallMaterial);
		floorMaterial = framework->ResolveMaterial(assets.floorMaterial, floorMaterial);
		ceilingMaterial = framework->ResolveMaterial(assets.ceilingMaterial, ceilingMaterial);
		stairMesh = framework->ResolveMesh(assets.stairMeshPath, stairMesh);
		rampMesh = framework->ResolveMesh(assets.rampMeshPath, rampMesh);
		buildShell = assets.buildShell;
	}

	float rotation = building->GetRotation();
	auto& slot = nearComponentsByFloor[floorIndex];
	if (extras) BuildRoomCollisionBoxes(level);

	// 楼梯/坡道：井道墙体(和corridor/single/row同一套BuildWallsForElement，属于外壳)+按该层资产指定的
	// 3D网格摆一个实体(extras，只近处)；电梯只有井道墙体，不摆网格(轿厢和门口触发盒单独由BuildElevatorsForBuilding
	// 处理)。
	const bool buildWalls = shell && buildShell;
	for (const Stair& stair : floor->GetStairs()) {
		if (buildWalls) BuildWallsForElement(floorBaseZ, floorHeight, stair.GetPosX(), stair.GetPosY(),
			stair.GetSizeX(), stair.GetSizeY(),
			stair.GetWall(FACE_WEST), stair.GetWall(FACE_EAST), stair.GetWall(FACE_NORTH), stair.GetWall(FACE_SOUTH),
			{}, {}, wallMaterial, stair.GetWallStyles());
		float wx, wy;
		ComputeWorldPosition(*building, stair.GetPosX(), stair.GetPosY(), wx, wy);
		float wz = floorBaseZ * BUILDING_WORLD_SCALE + BUILDING_HEIGHT_EPSILON;
		// 楼梯网格按.layout模板里Stair实际声明的footprint尺寸缩放(X/Y)，Z缩放到整层高度
		// (楼梯本来就是连接上下相邻楼层的)——地图单位换算成世界单位后再传给SpawnMesh；朝向
		// 除了building自身的世界旋转，还要叠加这个楼梯自己的局部direction。
		if (!extras) continue;
		float meshSizeX, meshSizeY, meshRotation;
		ComputeDirectionalMeshTransform(stair.GetDirection(), stair.GetSizeX(), stair.GetSizeY(), rotation,
			meshSizeX, meshSizeY, meshRotation);
		if (UStaticMeshComponent* comp = SpawnMesh(wx, wy, wz,
			meshSizeX * BUILDING_WORLD_SCALE, meshSizeY * BUILDING_WORLD_SCALE,
			floorHeight * BUILDING_WORLD_SCALE, meshRotation, stairMesh, nullptr)) {
			slot.Add(comp);
		}
	}
	for (const Ramp& ramp : floor->GetRamps()) {
		if (buildWalls) BuildWallsForElement(floorBaseZ, floorHeight, ramp.GetPosX(), ramp.GetPosY(),
			ramp.GetSizeX(), ramp.GetSizeY(),
			ramp.GetWall(FACE_WEST), ramp.GetWall(FACE_EAST), ramp.GetWall(FACE_NORTH), ramp.GetWall(FACE_SOUTH),
			{}, {}, wallMaterial, ramp.GetWallStyles());
		float wx, wy;
		ComputeWorldPosition(*building, ramp.GetPosX(), ramp.GetPosY(), wx, wy);
		// 坡道整体抬高到地板面：地板slab的上表面比楼层底高(kSlabThickness - BUILDING_SLAB_Z_SHIFT)，坡道从楼层底起算的话
		// 低端比本层地板面低一个板厚、高端比上一层地板面也低一个板厚，车上下坡两头都要过一道坎(2026-12-06，所有建筑的坡道都这样摆)。
		float wz = floorBaseZ * BUILDING_WORLD_SCALE + BUILDING_HEIGHT_EPSILON + kSlabThickness * BUILDING_WORLD_SCALE - BUILDING_SLAB_Z_SHIFT;
		// 同上：坡道网格按Ramp实际声明的footprint尺寸(X/Y)+整层高度(Z)缩放，朝向叠加自己的
		// 局部direction。
		if (!extras) continue;
		float meshSizeX, meshSizeY, meshRotation;
		ComputeDirectionalMeshTransform(ramp.GetDirection(), ramp.GetSizeX(), ramp.GetSizeY(), rotation,
			meshSizeX, meshSizeY, meshRotation);
		if (UStaticMeshComponent* comp = SpawnMesh(wx, wy, wz,
			meshSizeX * BUILDING_WORLD_SCALE, meshSizeY * BUILDING_WORLD_SCALE,
			floorHeight * BUILDING_WORLD_SCALE, meshRotation, rampMesh, nullptr)) {
			slot.Add(comp);
		}
	}
	for (const Elevator& elevator : floor->GetElevators()) {
		if (buildWalls) BuildWallsForElement(floorBaseZ, floorHeight, elevator.GetPosX(), elevator.GetPosY(),
			elevator.GetSizeX(), elevator.GetSizeY(),
			elevator.GetWall(FACE_WEST), elevator.GetWall(FACE_EAST), elevator.GetWall(FACE_NORTH), elevator.GetWall(FACE_SOUTH),
			{}, {}, wallMaterial, elevator.GetWallStyles());
	}
	for (const Corridor& corridor : floor->GetCorridors()) {
		if (buildWalls) BuildWallsForElement(floorBaseZ, floorHeight, corridor.GetPosX(), corridor.GetPosY(),
			corridor.GetSizeX(), corridor.GetSizeY(),
			corridor.GetWall(FACE_WEST), corridor.GetWall(FACE_EAST), corridor.GetWall(FACE_NORTH), corridor.GetWall(FACE_SOUTH),
			corridor.GetDoors(), corridor.GetWindows(), wallMaterial, corridor.GetWallStyles());
	}
	// 槽位实例化成Room后门/窗/朝向已转移到Room身上，槽位数据不再是最新的，且一个row槽位会被ArrangeRow切成多个Room，
	// 所以遍历building->GetRooms()按GetLayer()==level筛选，不直接用Floor::GetSingles()/GetRows()。
	for (Room* room : building->GetRooms()) {
		if (!room || room->GetLayer() != level) continue;
		if (buildWalls) BuildWallsForElement(floorBaseZ, floorHeight, room->GetPosX(), room->GetPosY(),
			room->GetSizeX(), room->GetSizeY(),
			true, true, true, true, // Single/Row隐含四面都有墙
			room->GetDoors(), room->GetWindows(), wallMaterial, room->GetWallStyles());
	}

	// 门不在这里建——门由ForeverDoorFrameworkComponent按玩家距离独立流式加载，和建筑LOD无关，
	// 见ForeverDoorFrameworkComponent.md。门洞本身仍然由上面的BuildWallsForElement照常挖出。

	// 地板/天花板：老工程两层独立薄slab的做法——地板贴地坪往上一点点，天花板贴楼层顶往下
	// 一点点，中间留一条很窄的缝，避免和上/下相邻楼层的对应slab共面z-fighting。
	constexpr float kMinSlabSize = 1.f; // 世界单位(cm)：地板/天花板矩形任一边小于它就当作退化，不摆
	float floorBottomWorld = BUILDING_HEIGHT_EPSILON + floorBaseZ * BUILDING_WORLD_SCALE;
	float floorTopWorld = BUILDING_HEIGHT_EPSILON + (floorBaseZ + floorHeight) * BUILDING_WORLD_SCALE;
	if (buildWalls) for (const Ground& ground : floor->GetGrounds()) {
		float wx, wy;
		ComputeWorldPosition(*building, ground.GetPosX(), ground.GetPosY(), wx, wy);
		float wz = floorBottomWorld + kSlabThickness * 0.5f * BUILDING_WORLD_SCALE - BUILDING_SLAB_Z_SHIFT;
		float sizeX = ground.GetSizeX() * BUILDING_WORLD_SCALE, sizeY = ground.GetSizeY() * BUILDING_WORLD_SCALE;
		float sizeZ = kSlabThickness * BUILDING_WORLD_SCALE;
		if (sizeX <= kMinSlabSize || sizeY <= kMinSlabSize) continue; // 零宽/零高的矩形不摆：缩放为0的BlockAll cube会留下看不见却挡路的薄片
		AddBoxInstance(wx, wy, wz, sizeX, sizeY, sizeZ, rotation, ResolveBox(&ground.GetStyle(), floorMaterial));
	}
	if (buildWalls) for (const Ceiling& ceiling : floor->GetCeilings()) {
		float wx, wy;
		ComputeWorldPosition(*building, ceiling.GetPosX(), ceiling.GetPosY(), wx, wy);
		float wz = floorTopWorld - kSlabThickness * 0.5f * BUILDING_WORLD_SCALE + BUILDING_SLAB_Z_SHIFT;
		float sizeX = ceiling.GetSizeX() * BUILDING_WORLD_SCALE, sizeY = ceiling.GetSizeY() * BUILDING_WORLD_SCALE;
		float sizeZ = kSlabThickness * BUILDING_WORLD_SCALE;
		if (sizeX <= kMinSlabSize || sizeY <= kMinSlabSize) continue; // 同地板
		AddBoxInstance(wx, wy, wz, sizeX, sizeY, sizeZ, rotation, ResolveBox(&ceiling.GetStyle(), ceilingMaterial));
	}

	// 1楼：把楼体(body)与building整块quad之间的回形空隙用4块cube铺上mod指定的材质，高度/厚度同1楼地面。
	const std::string& gapPath = building->GetGapMaterialPath();
	if (shell && level == 0 && !gapPath.empty()) {
		// 在building quad中心的未旋转局部系里：quad半宽半高、楼体矩形。
		float quadHalfX = building->GetSizeX() * 0.5f, quadHalfY = building->GetSizeY() * 0.5f;
		float bodyX0 = building->GetBodyOffsetX() - building->GetBodySizeX() * 0.5f;
		float bodyX1 = building->GetBodyOffsetX() + building->GetBodySizeX() * 0.5f;
		float bodyY0 = building->GetBodyOffsetY() - building->GetBodySizeY() * 0.5f;
		float bodyY1 = building->GetBodyOffsetY() + building->GetBodySizeY() * 0.5f;
		float c = FMath::Cos(rotation), s = FMath::Sin(rotation);
		// 高度/厚度与1楼地面完全一致(下表面0cm、上表面20cm)。
		float wz = floorBottomWorld + kSlabThickness * 0.5f * BUILDING_WORLD_SCALE - BUILDING_SLAB_Z_SHIFT;
		float sizeZ = kSlabThickness * BUILDING_WORLD_SCALE;
		UMaterialInterface* gapMaterial = framework->ResolveMaterial(gapPath, floorMaterial);
		// 局部矩形[x0,x1]x[y0,y1]一块cube；左右两条占满quad高度，上下两条只占楼体宽度，四块不重叠。
		auto addGapStrip = [&](float x0, float x1, float y0, float y1) {
			if (x1 - x0 <= 0.f || y1 - y0 <= 0.f) return;
			float lx = (x0 + x1) * 0.5f, ly = (y0 + y1) * 0.5f;
			float wx = (building->GetPosX() + lx * c - ly * s) * BUILDING_WORLD_SCALE;
			float wy = (building->GetPosY() + lx * s + ly * c) * BUILDING_WORLD_SCALE;
			AddCubeInstance(wx, wy, wz, (x1 - x0) * BUILDING_WORLD_SCALE, (y1 - y0) * BUILDING_WORLD_SCALE,
				sizeZ, rotation, gapMaterial);
		};
		addGapStrip(-quadHalfX, bodyX0, -quadHalfY, quadHalfY);
		addGapStrip(bodyX1, quadHalfX, -quadHalfY, quadHalfY);
		addGapStrip(bodyX0, bodyX1, -quadHalfY, bodyY0);
		addGapStrip(bodyX0, bodyX1, bodyY1, quadHalfY);
	}

}

void ABuildingElement::BuildElevatorsForBuilding() {
	if (!building || !framework.IsValid()) return;
	float rotation = building->GetRotation();
	const vector<float>& floorHeights = building->GetFloorHeights();
	int32 basements = building->GetBasementCount();

	const vector<ElevatorCabin*>& coreCabins = building->GetElevatorCabins();
	for (int32 cabinIndex = 0; cabinIndex < static_cast<int32>(coreCabins.size()); cabinIndex++) {
		ElevatorCabin* coreCabin = coreCabins[cabinIndex];
		if (!coreCabin) continue;
		if (coreCabin->GetSpecIndex() < 0 || coreCabin->GetSpecIndex() >= static_cast<int32>(building->GetElevators().size())) continue;
		const ElevatorSpec& spec = building->GetElevators()[coreCabin->GetSpecIndex()];
		int32 minIdx = basements + spec.minFloor;
		int32 floorCount = static_cast<int32>(floorHeights.size());
		if (minIdx < 0 || minIdx >= floorCount) continue;

		const Floor* floor = building->GetFloor(spec.minFloor);
		if (!floor) continue;
		const vector<Elevator>& elevators = floor->GetElevators();
		if (spec.shaftIndex < 0 || spec.shaftIndex >= static_cast<int32>(elevators.size())) continue;
		const Elevator& elevator = elevators[spec.shaftIndex];

		// 轿厢mesh和楼梯/坡道同一个约定([0,1]单位包围盒，按实际尺寸缩放+按方向旋转)，
		// 直接复用ComputeDirectionalMeshTransform；Z缩放用轿厢最低楼层(minFloor)的层高。
		float meshSizeX, meshSizeY, meshRotation;
		ComputeDirectionalMeshTransform(elevator.GetDirection(), elevator.GetSizeX(), elevator.GetSizeY(),
			rotation, meshSizeX, meshSizeY, meshRotation);

		float wx, wy;
		ComputeWorldPosition(*building, elevator.GetPosX(), elevator.GetPosY(), wx, wy);

		float minFloorHeight = floorHeights[minIdx];
		// 轿厢从Core记录的当前高度生成(LOD重建/运行中都不会跳回最低层)。
		float cabinZ = coreCabin->GetCurrentZ() * BUILDING_WORLD_SCALE + BUILDING_HEIGHT_EPSILON;

		UStaticMesh* cabinMesh = framework->ResolveMesh(spec.cabinMeshPath, framework->GetDefaultCabinMesh());
		// isMovable=true——轿厢要随行程SetWorldLocation，必须是Movable。
		// 水平方向缩到kCabinScale：轿厢的侧面和井道墙面重合会z-fighting，缩一点点错开。
		constexpr float kCabinScale = 0.95f;
		// 竖直方向不按层高比例缩，而是固定留kCabinFloorLift(UE单位，cm)：轿厢底面比楼层地板面高这么多，顶面比天花板低这么多，
		// 避免和地板/天花板共面z-fighting；层高很高时也只抬几厘米，玩家走得进去(原先按层高的5%抬，层高6米就抬30cm，迈不上去)。
		// 地板面本身已经含BUILDING_HEIGHT_EPSILON(1cm)，轿厢底面实际比地板面高kCabinFloorLift+1cm。
		constexpr float kCabinFloorLift = 2.f;
		float cabinMeshZOffset = kCabinFloorLift;
		float cabinMeshHeight = FMath::Max(minFloorHeight * BUILDING_WORLD_SCALE - 2.f * kCabinFloorLift, 1.f);
		UStaticMeshComponent* comp = SpawnMesh(wx, wy, cabinZ + cabinMeshZOffset,
			meshSizeX * BUILDING_WORLD_SCALE * kCabinScale, meshSizeY * BUILDING_WORLD_SCALE * kCabinScale,
			cabinMeshHeight,
			meshRotation, cabinMesh, nullptr, /*isMovable=*/true);
		if (!comp) continue;

		FElevatorCabin cabin;
		cabin.cabin = coreCabin;
		cabin.comp = comp;
		cabin.meshZOffset = cabinMeshZOffset;
		cabin.worldX = wx;
		cabin.worldY = wy;
		cabin.rotation = meshRotation;

		// 交互快照(Overlap回调只读这份)。
		cabin.interactNameOnly = UTF8_TO_TCHAR(coreCabin->GetInteractName().c_str());
		cabin.hasScript = coreCabin->GetScript() != nullptr;
		for (const std::string& option : coreCabin->GetOptions()) cabin.cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));

		// 轿厢内触发盒：宽和高取轿厢的kElevatorInnerScale，沿开口方向的深度取轿厢进深的
		// kElevatorInnerDepthScale并贴着轿厢门平面(和正面触发盒之间不留缝)——玩家走到轿厢最里面时不弹楼层选项，免得挡视线。在building局部坐标里按开口方向算，
		// 和正面触发盒同一套。跟着轿厢移动。
		float innerHeight = minFloorHeight * kElevatorInnerScale * BUILDING_WORLD_SCALE;
		cabin.innerHalfZ = innerHeight * 0.5f;
		{
			float innerLocalX = elevator.GetPosX(), innerLocalY = elevator.GetPosY();
			float innerSizeX = elevator.GetSizeX() * kElevatorInnerScale, innerSizeY = elevator.GetSizeY() * kElevatorInnerScale;
			switch (elevator.GetDirection()) {
			case FACE_WEST:  innerSizeX = elevator.GetSizeX() * kElevatorInnerDepthScale; innerLocalX -= (elevator.GetSizeX() - innerSizeX) * 0.5f; break;
			case FACE_EAST:  innerSizeX = elevator.GetSizeX() * kElevatorInnerDepthScale; innerLocalX += (elevator.GetSizeX() - innerSizeX) * 0.5f; break;
			case FACE_NORTH: innerSizeY = elevator.GetSizeY() * kElevatorInnerDepthScale; innerLocalY -= (elevator.GetSizeY() - innerSizeY) * 0.5f; break;
			default:         innerSizeY = elevator.GetSizeY() * kElevatorInnerDepthScale; innerLocalY += (elevator.GetSizeY() - innerSizeY) * 0.5f; break; // FACE_SOUTH
			}
			ComputeWorldPosition(*building, innerLocalX, innerLocalY, cabin.innerX, cabin.innerY);
			cabin.innerTrigger = SpawnElevatorTrigger(cabin.innerX, cabin.innerY, cabinZ + cabin.innerHalfZ,
				innerSizeX * BUILDING_WORLD_SCALE, innerSizeY * BUILDING_WORLD_SCALE, innerHeight,
				rotation, /*isMovable=*/true, /*isFront=*/false);
		}

		cabins.Add(cabin);

		// 门口触发盒：一个贯穿这台电梯所有可达楼层的盒子，用最低层(minFloor)那口井定位，在开口(Elevator::GetDirection()
		// 那一侧，模板里没有墙的一面)外放：宽=开口宽×kElevatorMarkerScale(居中)、深kElevatorFrontDepth(2米，贴着开口
		// 平面)、高从最低层层底到最高层层顶。各层门口共用这一个盒子(所以各层门口的选项相同)，见Core/map/front.md。
		const vector<ElevatorFront*>& coreFronts = building->GetElevatorFronts();
		ElevatorFront* coreFront = cabinIndex < static_cast<int32>(coreFronts.size()) ? coreFronts[cabinIndex] : nullptr;
		int32 maxIdx = basements + spec.maxFloor;
		if (!coreFront || maxIdx < minIdx || maxIdx >= floorCount) continue;
		float halfX = elevator.GetSizeX() * 0.5f, halfY = elevator.GetSizeY() * 0.5f;
		float localX = elevator.GetPosX(), localY = elevator.GetPosY();
		float boxSizeX = elevator.GetSizeX() * kElevatorMarkerScale, boxSizeY = elevator.GetSizeY() * kElevatorMarkerScale;
		switch (elevator.GetDirection()) {
		case FACE_WEST:  localX -= halfX + kElevatorFrontDepth * 0.5f; boxSizeX = kElevatorFrontDepth; break;
		case FACE_EAST:  localX += halfX + kElevatorFrontDepth * 0.5f; boxSizeX = kElevatorFrontDepth; break;
		case FACE_NORTH: localY -= halfY + kElevatorFrontDepth * 0.5f; boxSizeY = kElevatorFrontDepth; break;
		default:         localY += halfY + kElevatorFrontDepth * 0.5f; boxSizeY = kElevatorFrontDepth; break; // FACE_SOUTH
		}
		float fx, fy;
		ComputeWorldPosition(*building, localX, localY, fx, fy);
		float bottomZ = building->GetFloorWorldZ(spec.minFloor);
		float topZ = building->GetFloorWorldZ(spec.maxFloor) + floorHeights[maxIdx];
		float fz = (bottomZ + topZ) * 0.5f * BUILDING_WORLD_SCALE + BUILDING_HEIGHT_EPSILON;

		FElevatorFront front;
		front.front = coreFront;
		front.interactNameOnly = UTF8_TO_TCHAR(coreFront->GetInteractName().c_str());
		front.hasScript = coreFront->GetScript() != nullptr;
		for (const std::string& option : coreFront->GetOptions()) front.cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
		front.trigger = SpawnElevatorTrigger(fx, fy, fz, boxSizeX * BUILDING_WORLD_SCALE, boxSizeY * BUILDING_WORLD_SCALE,
			(topZ - bottomZ) * BUILDING_WORLD_SCALE, rotation, /*isMovable=*/false, /*isFront=*/true);
		fronts.Add(front);
	}
}

UBoxComponent* ABuildingElement::SpawnElevatorTrigger(float centerX, float centerY, float centerZ,
	float sizeX, float sizeY, float sizeZ, float rotation, bool isMovable, bool isFront) {
	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	box->SetBoxExtent(FVector(sizeX * 0.5f, sizeY * 0.5f, sizeZ * 0.5f));
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetupAttachment(elementRoot);
	// 轿厢内的触发盒跟着轿厢SetWorldLocation，必须是Movable(移动时UE会自动更新Overlap)。
	box->SetMobility(isMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	box->SetWorldLocation(FVector(centerX, centerY, centerZ));
	box->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(rotation), 0.f));
	if (isFront) {
		box->OnComponentBeginOverlap.AddDynamic(this, &ABuildingElement::OnFrontOverlapBegin);
		box->OnComponentEndOverlap.AddDynamic(this, &ABuildingElement::OnFrontOverlapEnd);
	}
	else {
		box->OnComponentBeginOverlap.AddDynamic(this, &ABuildingElement::OnCabinOverlapBegin);
		box->OnComponentEndOverlap.AddDynamic(this, &ABuildingElement::OnCabinOverlapEnd);
	}
	box->RegisterComponent();
	AddInstanceComponent(box);
	return box;
}

ABuildingElement::FElevatorCabin* ABuildingElement::FindElevatorCabinByTrigger(const UPrimitiveComponent* trigger) {
	if (!trigger) return nullptr;
	for (FElevatorCabin& cabin : cabins) {
		if (cabin.innerTrigger == trigger) return &cabin;
	}
	return nullptr;
}

ABuildingElement::FElevatorFront* ABuildingElement::FindElevatorFrontByTrigger(const UPrimitiveComponent* trigger) {
	if (!trigger) return nullptr;
	for (FElevatorFront& front : fronts) {
		if (front.trigger == trigger) return &front;
	}
	return nullptr;
}

void ABuildingElement::ShowElevatorOptions(const FElevatorInteract& interact) {
	if (!interact.hasScript || interact.cachedOptions.Num() == 0) return;
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	UMeetOptionWidget* meetOption = playerController ? playerController->GetMeetOptionWidget() : nullptr;
	if (!meetOption) return;
	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	for (int32 idx = 0; idx < interact.cachedOptions.Num(); idx++) {
		meetOption->AddOption(frameworkActor, interact.cachedOptions[idx], interact.interactNameOnly, idx);
	}
}

void ABuildingElement::HideElevatorOptions(const FElevatorInteract& interact) {
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	if (UMeetOptionWidget* meetOption = playerController ? playerController->GetMeetOptionWidget() : nullptr) {
		meetOption->RemoveName(interact.interactNameOnly);
	}
}

bool ABuildingElement::IsPlayerPawn(const AActor* actor) const {
	return actor && actor == UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
}

// UE在广播Begin/EndOverlap之前就已经更新了组件的重叠列表，所以回调里IsOverlappingActor就是事件之后的状态。
// 按"当前Pawn是否压着"判定而不是计数：同一个Pawn多个组件进出、操控切换时旧Pawn的End被过滤都不会让状态错位。
void ABuildingElement::SyncElevatorCabin(FElevatorCabin& cabin) {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const bool bInside = building && pawn && cabin.innerTrigger && cabin.innerTrigger->IsOverlappingActor(pawn);
	if (bInside == cabin.bShown) return;
	cabin.bShown = bInside;
	if (bInside) ShowElevatorOptions(cabin);
	else HideElevatorOptions(cabin);
}

void ABuildingElement::SyncElevatorFront(FElevatorFront& front) {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const bool bInside = building && pawn && front.trigger && front.trigger->IsOverlappingActor(pawn);
	// 先按玩家脚底高度算出所在楼层写进门口脚本的self.floor，再弹选项：点击选项一定晚于这里，脚本响应时读到的就是这一层。
	if (bInside && front.front) {
		float feetZ = (pawn->GetActorLocation().Z - pawn->GetSimpleCollisionHalfHeight() - BUILDING_HEIGHT_EPSILON)
			/ BUILDING_WORLD_SCALE;
		front.front->SetPlayerFloor(building->GetLevelAtZ(feetZ));
	}
	if (bInside == front.bShown) return;
	front.bShown = bInside;
	if (bInside) ShowElevatorOptions(front);
	else HideElevatorOptions(front);
}

void ABuildingElement::SyncElevatorOptionsForPlayer() {
	for (auto& [key, weakElement] : elementsByBuilding) {
		ABuildingElement* element = weakElement.Get();
		if (!element || !element->building) continue;
		for (FElevatorCabin& cabin : element->cabins) element->SyncElevatorCabin(cabin);
		for (FElevatorFront& front : element->fronts) element->SyncElevatorFront(front);
	}
}

// 只有玩家Pawn的事件、或者选项正弹着时(可能是操控切换前留下的)才重新判定，市民/车辆进出不做多余的事。
void ABuildingElement::OnCabinOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnCabinOverlapBegin")
	FElevatorCabin* cabin = FindElevatorCabinByTrigger(OverlappedComponent);
	if (cabin && (cabin->bShown || IsPlayerPawn(OtherActor))) SyncElevatorCabin(*cabin);
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::OnCabinOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnCabinOverlapEnd")
	FElevatorCabin* cabin = FindElevatorCabinByTrigger(OverlappedComponent);
	if (cabin && (cabin->bShown || IsPlayerPawn(OtherActor))) SyncElevatorCabin(*cabin);
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::OnFrontOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnFrontOverlapBegin")
	FElevatorFront* front = FindElevatorFrontByTrigger(OverlappedComponent);
	if (front && (front->bShown || IsPlayerPawn(OtherActor))) SyncElevatorFront(*front);
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::OnFrontOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("ABuildingElement::OnFrontOverlapEnd")
	FElevatorFront* front = FindElevatorFrontByTrigger(OverlappedComponent);
	if (front && (front->bShown || IsPlayerPawn(OtherActor))) SyncElevatorFront(*front);
	CORE_BOUNDARY_GUARD_END
}

void ABuildingElement::RefreshElevatorCabinOptions(const ElevatorCabin* coreCabin) {
	if (!building || !coreCabin) return;
	for (FElevatorCabin& cabin : cabins) {
		if (cabin.cabin != coreCabin) continue;
		cabin.hasScript = coreCabin->GetScript() != nullptr;
		cabin.cachedOptions.Reset();
		for (const std::string& option : coreCabin->GetOptions()) cabin.cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
		// 玩家正压着触发盒：整组换掉(原来没有选项时屏幕上没有这个名字，ReplaceOptions会直接跳过，
		// 所以这里先收起再重新弹出)。
		if (cabin.bShown) {
			HideElevatorOptions(cabin);
			ShowElevatorOptions(cabin);
		}
	}
}

void ABuildingElement::RefreshElevatorFrontOptions(const ElevatorFront* coreFront) {
	if (!building || !coreFront) return;
	for (FElevatorFront& front : fronts) {
		if (front.front != coreFront) continue;
		front.hasScript = coreFront->GetScript() != nullptr;
		front.cachedOptions.Reset();
		for (const std::string& option : coreFront->GetOptions()) front.cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
		// 同RefreshElevatorCabinOptions。
		if (front.bShown) {
			HideElevatorOptions(front);
			ShowElevatorOptions(front);
		}
	}
}

void ABuildingElement::ClearNearSections() {
	// 进出建筑/房间的检测盒：销毁时UE补发EndOverlap(玩家还在里面时发出离开事件)，回调只读烘焙好的名字/roomBoxLabels，
	// 所以先销毁盒子再清roomBoxLabels。
	for (auto& [box, room] : roomBoxLabels) {
		if (!box) continue;
		RemoveInstanceComponent(box);
		box->DestroyComponent();
	}
	roomBoxLabels.Empty();
	if (collisionBox) {
		RemoveInstanceComponent(collisionBox);
		collisionBox->DestroyComponent();
		collisionBox = nullptr;
	}
	// 墙体/地板/天花板(外壳)是全城合并的ISM，常驻不清；这里只清近处专有的楼梯/坡道网格、电梯轿厢、自定义模型。
	// 楼梯/坡道网格(SpawnMesh产出)不在ISM改造范围内，逐个销毁。
	for (TArray<TObjectPtr<UStaticMeshComponent>>& floorComponents : nearComponentsByFloor) {
		for (UStaticMeshComponent* comp : floorComponents) {
			if (!comp) continue;
			RemoveInstanceComponent(comp);
			comp->DestroyComponent();
		}
		floorComponents.Empty();
	}
	// 先解绑Overlap回调再销毁(销毁时UE会补发EndOverlap，那时cabins/fronts正在清空)；玩家还压着
	// 触发盒的话在这里显式收起选项。
	auto destroyElevatorComponent = [this](UPrimitiveComponent* comp) {
		if (!comp) return;
		comp->OnComponentBeginOverlap.RemoveAll(this);
		comp->OnComponentEndOverlap.RemoveAll(this);
		RemoveInstanceComponent(comp);
		comp->DestroyComponent();
		};
	for (FElevatorCabin& cabin : cabins) {
		if (cabin.bShown) HideElevatorOptions(cabin);
		destroyElevatorComponent(cabin.comp);
		destroyElevatorComponent(cabin.innerTrigger);
	}
	cabins.Empty();
	for (FElevatorFront& front : fronts) {
		if (front.bShown) HideElevatorOptions(front);
		destroyElevatorComponent(front.trigger);
	}
	fronts.Empty();
	if (UForeverRoomLightFrameworkComponent* roomLights = GetRoomLights()) roomLights->RemoveLamps(this);
	for (FModProp& prop : nearProps) prop.Destroy();
	nearProps.Empty();
	for (auto& pair : nearFurnitureISM) {
		if (UInstancedStaticMeshComponent* ism = pair.Value) {
			RemoveInstanceComponent(ism);
			ism->DestroyComponent();
		}
	}
	nearFurnitureISM.Empty();
	for (int32 i = 0; i < nearFurnitureCollisionByFloor.Num(); i++) DeleteFurnitureCollision(i);
}

float ABuildingElement::GetFurnitureBaseZ(int32 level) const {
	// Core的家具z从层底起算；地板slab的上表面比层底高出板厚减去下移量，建了外壳的楼层要抬这么多，家具才站在地板上。
	const FloorLayoutSpec* spec = building ? building->GetFloorSpec(level) : nullptr;
	const bool hasSlab = !spec || spec->assets.buildShell;
	return BUILDING_HEIGHT_EPSILON + (hasSlab ? kSlabThickness * BUILDING_WORLD_SCALE - BUILDING_SLAB_Z_SHIFT : 0.f);
}

FTransform ABuildingElement::FurnitureTransform(const DecorationInstance& item, float baseZ) {
	return FTransform(FRotator(item.pitch, FMath::RadiansToDegrees(item.yaw), item.roll),
		FVector(item.x * BUILDING_WORLD_SCALE, item.y * BUILDING_WORLD_SCALE, baseZ + item.z * BUILDING_WORLD_SCALE),
		FVector(item.scaleX, item.scaleY, item.scaleZ));
}

void ABuildingElement::BuildOpenAirFurniture() {
	if (!building || !framework.IsValid()) return;
	const FVector2D cell(building->GetPosX(), building->GetPosY());
	for (Room* room : building->GetRooms()) {
		if (!room || !room->IsOpenAir()) continue;
		const float baseZ = GetFurnitureBaseZ(room->GetLayer());
		for (const DecorationInstance& item : room->GetFurniture()) {
			// 骨骼网格和Actor不能合并常驻，跟近处LOD走(GatherFloorFurniture)。
			if (framework->ResolveAsset(item.assetPath, item.animPath).IsStaticMesh()) framework->QueueShellProp(this, cell, FurnitureTransform(item, baseZ), UTF8_TO_TCHAR(item.assetPath.c_str()));
		}
	}
	// 室外常驻摆件(DecorationSpec::outdoor：花坛、长椅)：同样跟外壳一起合并、一直显示。站在1楼地面/空隙铺地的上表面上。
	const float raise = kSlabThickness * BUILDING_WORLD_SCALE - BUILDING_SLAB_Z_SHIFT;
	for (const DecorationInstance& item : building->GetDecorations()) {
		if (!item.outdoor || !framework->ResolveAsset(item.assetPath, item.animPath).IsStaticMesh()) continue;
		framework->QueueShellProp(this, cell, FTransform(FRotator(item.pitch, FMath::RadiansToDegrees(item.yaw), item.roll),
			FVector(item.x * BUILDING_WORLD_SCALE, item.y * BUILDING_WORLD_SCALE, BUILDING_HEIGHT_EPSILON + raise + item.z * BUILDING_WORLD_SCALE),
			FVector(item.scaleX, item.scaleY, item.scaleZ)), UTF8_TO_TCHAR(item.assetPath.c_str()));
	}
	// 窗(Building::BuildWindows按模板里窗洞的标签和mod的windowSpecs算好了位置和缩放)：同样常驻，远处也看得见，碰撞用资产自带的。
	const std::vector<DecorationInstance>& windows = building->GetWindowInstances();
	for (size_t i = 0; i < windows.size(); i++) {
		const DecorationInstance& item = windows[i];
		if (item.assetPath.empty()) continue;
		framework->QueueShellProp(this, cell, FTransform(FRotator(0.f, FMath::RadiansToDegrees(item.yaw), 0.f),
			FVector(item.x * BUILDING_WORLD_SCALE, item.y * BUILDING_WORLD_SCALE, BUILDING_HEIGHT_EPSILON + item.z * BUILDING_WORLD_SCALE),
			FVector(item.scaleX, item.scaleY, item.scaleZ)), UTF8_TO_TCHAR(item.assetPath.c_str()), building->GetWindowRoom(i), building, static_cast<int32>(i));
	}
}

UForeverRoomLightFrameworkComponent* ABuildingElement::GetRoomLights() const {
	const AForeverFrameworkActor* actor = framework.IsValid() ? Cast<AForeverFrameworkActor>(framework->GetOwner()) : nullptr;
	return actor ? actor->GetRoomLightFramework() : nullptr;
}

void ABuildingElement::GatherFloorFurniture(int32 floorIndex, TMap<FString, TArray<FTransform>>& transformsByMesh, TArray<TPair<FModAsset, FTransform>>* props, TArray<FRoomLampPlacement>* lamps) const {
	if (!building || !framework.IsValid()) return;
	const int32 level = floorIndex - building->GetBasementCount();
	const float baseZ = GetFurnitureBaseZ(level);
	const std::vector<float>& floorHeights = building->GetFloorHeights();
	const float floorBottom = BUILDING_HEIGHT_EPSILON + building->GetFloorWorldZ(level) * BUILDING_WORLD_SCALE;
	const float floorTop = floorBottom + (floorIndex < static_cast<int32>(floorHeights.size()) ? floorHeights[floorIndex] : 0.4f) * BUILDING_WORLD_SCALE;
	auto add = [&](const std::string& assetPath, const std::string& animPath, const FTransform& transform, bool bStaticElsewhere, const Room* room) {
		const FModAsset asset = framework->ResolveAsset(assetPath, animPath);
		if (asset.IsStaticMesh()) { if (!bStaticElsewhere) transformsByMesh.FindOrAdd(UTF8_TO_TCHAR(assetPath.c_str())).Add(transform); }
		else if (asset.kind == EModAssetKind::Actor && asset.actorClass->IsChildOf(ALampElement::StaticClass())) { if (lamps) lamps->Add({ asset.actorClass, transform, room, floorBottom, floorTop }); }
		else if (asset.IsValid() && props) props->Emplace(asset, transform);
	};
	for (Room* room : building->GetRooms()) {
		if (!room || room->GetLayer() != level) continue;
		// 露天房间的静态网格家具跟外壳一起常驻(BuildOpenAirFurniture)，不在近处LOD里；骨骼网格和Actor仍在。
		for (const DecorationInstance& item : room->GetFurniture()) add(item.assetPath, item.animPath, FurnitureTransform(item, baseZ), room->IsOpenAir(), room);
	}
}

TArray<int32> ABuildingElement::GetFurnitureFloors() const {
	// 有家具或固定物品的楼层(floorIndex=basements+level)；露天房间的静态网格家具跟外壳常驻，不算。
	TArray<int32> result;
	if (!building) return result;
	TSet<int32> levels;
	for (Room* room : building->GetRooms()) {
		if (!room) continue;
		bool hasFurniture = !room->GetFurniture().empty();
		if (hasFurniture && room->IsOpenAir()) {
			hasFurniture = framework.IsValid() && std::any_of(room->GetFurniture().begin(), room->GetFurniture().end(),
				[this](const DecorationInstance& item) { return !framework->ResolveAsset(item.assetPath, item.animPath).IsStaticMesh(); });
		}
		if (hasFurniture) levels.Add(room->GetLayer());
	}
	for (int32 i = 0; i < nearFloorCount; i++) if (levels.Contains(i - building->GetBasementCount())) result.Add(i);
	return result;
}

void ABuildingElement::BuildRoomFurniture(int32 floorIndex) {
	if (!building || !framework.IsValid()) return;
	// 先按mesh聚合这一层所有房间的家具，再每种mesh一次AddInstances(批量，只重建一次树)。
	TMap<FString, TArray<FTransform>> transformsByMesh;
	TArray<TPair<FModAsset, FTransform>> props;
	TArray<FRoomLampPlacement> lamps;
	GatherFloorFurniture(floorIndex, transformsByMesh, &props, &lamps);
	if (UForeverRoomLightFrameworkComponent* roomLights = GetRoomLights()) roomLights->AddLamps(this, elementRoot, lamps);
	for (const auto& [asset, transform] : props) nearProps.Add(ModProp::Place(this, elementRoot, asset, transform));

	for (auto& pair : transformsByMesh) {
		TObjectPtr<UInstancedStaticMeshComponent>* found = nearFurnitureISM.Find(pair.Key);
		UInstancedStaticMeshComponent* ism = found ? found->Get() : nullptr;
		if (!ism) {
			UStaticMesh* mesh = framework->ResolveMesh(TCHAR_TO_UTF8(*pair.Key), nullptr);
			if (!mesh) {
				UE_LOG(LogTemp, Warning, TEXT("ABuildingElement::BuildRoomFurniture: failed to load mesh %s"), *pair.Key);
				continue;
			}
			ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
			ism->SetStaticMesh(mesh);
			ism->SetupAttachment(elementRoot);
			ism->SetMobility(EComponentMobility::Static);
			// 只画不碰：碰撞是这层家具的组合碰撞体(BuildFurnitureCollision，只在家具碰撞距离内)。原来每个实例一个物理体，
			// 高速路过时一帧新建几百个、拆的时候一帧销毁上千个(2026-12-19，OPTIMIZATION.md方案A)。
			// 碰撞是凸包/三角网的网格(mod资产可能这样)放不进组合体，照旧每个实例自己带碰撞，和改之前一样。
			if (UCompoundCollisionComponent::Classify(mesh) == UCompoundCollisionComponent::ESupport::Fallback) FurnitureCollision::Apply(ism); // 挡人/物理物体/射线/相机
			else ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ism->SetGenerateOverlapEvents(false);
			ism->SetCastShadow(framework->GetIndoorFurnitureShadow());
			ism->RegisterComponent();
			AddInstanceComponent(ism);
			nearFurnitureISM.Add(pair.Key, ism);
		}
		ism->AddInstances(pair.Value, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
	}
}

void ABuildingElement::BuildFurnitureCollision(int32 floorIndex) {
	if (!framework.IsValid() || !nearFurnitureCollisionByFloor.IsValidIndex(floorIndex)) return;
	DeleteFurnitureCollision(floorIndex);
	TMap<FString, TArray<FTransform>> transformsByMesh;
	GatherFloorFurniture(floorIndex, transformsByMesh, nullptr, nullptr); // 骨骼网格和Actor自己带碰撞，灯不挡人
	TArray<FCompoundCollisionItem> items;
	for (const auto& [path, transforms] : transformsByMesh) {
		const UStaticMesh* mesh = framework->ResolveMesh(TCHAR_TO_UTF8(*path), nullptr);
		if (!mesh) continue;
		for (const FTransform& t : transforms) items.Add({ mesh, t });
	}
	// 只收放得进组合体的网格；凸包/三角网碰撞的网格由家具ISM自己带碰撞(BuildRoomFurniture)。
	for (UCompoundCollisionComponent* body : UCompoundCollisionComponent::BuildPacked(this, elementRoot, items,
		[](UCompoundCollisionComponent* body) { FurnitureCollision::ApplyBlockingResponse(body); }, UCompoundCollisionComponent::kFurnitureMaxExtent)) {
		nearFurnitureCollisionByFloor[floorIndex].Add(body);
	}
}

void ABuildingElement::DeleteFurnitureCollision(int32 floorIndex) {
	if (!nearFurnitureCollisionByFloor.IsValidIndex(floorIndex)) return;
	for (const TWeakObjectPtr<UCompoundCollisionComponent>& body : nearFurnitureCollisionByFloor[floorIndex]) {
		if (UCompoundCollisionComponent* comp = body.Get()) {
			RemoveInstanceComponent(comp);
			comp->DestroyComponent();
		}
	}
	nearFurnitureCollisionByFloor[floorIndex].Empty();
}

void ABuildingElement::DeleteFloorNear(int32 floorIndex) {
	// 拆除分帧(2026-12-19)：一层一条，拆这层的房间检测盒、楼梯/坡道网格、家具碰撞；其余(建筑检测盒、电梯、自定义模型、家具ISM)在DeleteNearRest。
	if (!building) return;
	const int32 level = floorIndex - building->GetBasementCount();
	// 和ClearNearSections同一个顺序：先销毁盒子(UE补发EndOverlap，回调要查roomBoxLabels)，再从表里删。
	TArray<UPrimitiveComponent*> boxes;
	for (const auto& [box, room] : roomBoxLabels) if (room && room->GetLayer() == level) boxes.Add(box);
	for (UPrimitiveComponent* box : boxes) {
		if (!box) continue;
		RemoveInstanceComponent(box);
		box->DestroyComponent();
	}
	for (UPrimitiveComponent* box : boxes) roomBoxLabels.Remove(box);
	if (nearComponentsByFloor.IsValidIndex(floorIndex)) {
		for (UStaticMeshComponent* comp : nearComponentsByFloor[floorIndex]) {
			if (!comp) continue;
			RemoveInstanceComponent(comp);
			comp->DestroyComponent();
		}
		nearComponentsByFloor[floorIndex].Empty();
	}
	DeleteFurnitureCollision(floorIndex);
}

float ABuildingElement::GetLodDistance(const FVector& pawnWorldLocation) const {
	if (!building) return 0.f;
	const FVector pawnMapPos = pawnWorldLocation / BUILDING_WORLD_SCALE;
	const float horizontal = BodyHorizontalBoundaryDistance(*building, pawnWorldLocation.X, pawnWorldLocation.Y) / BUILDING_WORLD_SCALE;
	const float bottom = building->GetFloorWorldZ(-building->GetBasementCount());
	const float top = building->GetFloorWorldZ(building->GetLayerCount());
	const float outside = FMath::Max3(0.f, static_cast<float>(pawnMapPos.Z) - top, bottom - static_cast<float>(pawnMapPos.Z));
	return FMath::Sqrt(horizontal * horizontal + FMath::Square(outside * UForeverBuildingFrameworkComponent::kLodHeightWeight));
}

void ABuildingElement::EnqueueNearBuild(bool withFurnitureCollision) {
	// 先建这栋楼的进出检测盒。
	floorTierOpQueue.Enqueue({ ELodOpType::BuildTriggers, -1 });
	// 楼梯/坡道网格和房间检测盒按层建，只排真有楼梯/坡道/房间的楼层(外壳的墙已经在了)。
	TSet<int32> levelsWithRooms;
	for (Room* room : building->GetRooms()) if (room) levelsWithRooms.Add(room->GetLayer());
	for (int32 i = 0; i < nearFloorCount; i++) {
		const int32 level = i - building->GetBasementCount();
		const Floor* floor = building->GetFloor(level);
		if (!floor) continue;
		if (floor->GetStairs().empty() && floor->GetRamps().empty() && !levelsWithRooms.Contains(level)) continue;
		floorTierOpQueue.Enqueue({ ELodOpType::BuildFloorExtras, i });
	}
	// 自定义模型单独一条操作，不跟楼层/门一起建，但和楼层同一个优先级(楼层级队列)。
	if (!building->GetDecorations().empty()) floorTierOpQueue.Enqueue({ ELodOpType::BuildDecorations, -1 });
	// 房间家具按层建(每层一条，只排有家具或固定物品的楼层)，只画不碰；在家具碰撞距离内的话每层再排一条碰撞。
	const TArray<int32> furnitureFloors = GetFurnitureFloors();
	for (int32 i : furnitureFloors) floorTierOpQueue.Enqueue({ ELodOpType::BuildRoomFurniture, i });
	if (withFurnitureCollision) {
		for (int32 i : furnitureFloors) floorTierOpQueue.Enqueue({ ELodOpType::BuildFurnitureCollision, i });
		bFurnitureCollision = true;
	}
	floorTierOpQueue.Enqueue({ ELodOpType::BuildElevatorCabins, -1 });
	floorTierOpQueue.Enqueue({ ELodOpType::FinishNear, -1 });
	bBuildingTowardNear = true;
	transitionPending = true;
	framework->NotifyLodTransitionStarted();
}

void ABuildingElement::EnqueueNearTeardown(bool countTransition) {
	for (int32 i = 0; i < nearFloorCount; i++) floorTierOpQueue.Enqueue({ ELodOpType::DeleteFloorNear, i });
	floorTierOpQueue.Enqueue({ ELodOpType::DeleteNearRest, -1 });
	transitionPending = true;
	if (countTransition) framework->NotifyLodTransitionStarted();
}

void ABuildingElement::EnqueueFurnitureCollision(bool build) {
	const TArray<int32> furnitureFloors = GetFurnitureFloors();
	for (int32 i : furnitureFloors) floorTierOpQueue.Enqueue({ build ? ELodOpType::BuildFurnitureCollision : ELodOpType::DeleteFurnitureCollision, i });
	floorTierOpQueue.Enqueue({ ELodOpType::FinishTransition, -1 });
	bFurnitureCollision = build;
	transitionPending = true;
	framework->NotifyLodTransitionStarted();
}

FTransform ABuildingElement::DecorationTransform(const DecorationInstance& decoration) {
	// 世界摆位Core已经按建筑朝向换算好；Z和楼层同一个地面基准(BUILDING_HEIGHT_EPSILON)。
	// 缩放是资产原尺寸的倍数，不像楼梯那样按单位立方体拟合(SpawnMesh的约定不适用)。
	return FTransform(FRotator(decoration.pitch, FMath::RadiansToDegrees(decoration.yaw), decoration.roll),
		FVector(decoration.x * BUILDING_WORLD_SCALE, decoration.y * BUILDING_WORLD_SCALE, BUILDING_HEIGHT_EPSILON + decoration.z * BUILDING_WORLD_SCALE),
		FVector(decoration.scaleX, decoration.scaleY, decoration.scaleZ));
}

// 装饰里的Actor是不是自己定了显示距离(继承ASceneElement并填了loadDistance)：是的话不跟这栋楼的近处LOD。
static bool HasOwnRange(const FModAsset& asset) {
	return asset.kind == EModAssetKind::Actor && ASceneElement::GetRange(asset.actorClass).bCustom;
}

void ABuildingElement::RegisterSceneProps() {
	if (!building || !framework.IsValid()) return;
	const AForeverFrameworkActor* actor = Cast<AForeverFrameworkActor>(framework->GetOwner());
	UForeverPropFrameworkComponent* props = actor ? actor->GetPropFramework() : nullptr;
	if (!props) return;
	for (const DecorationInstance& decoration : building->GetDecorations()) {
		const FModAsset asset = framework->ResolveAsset(decoration.assetPath, decoration.animPath);
		if (HasOwnRange(asset)) scenePropIds.Add(props->AddProp(asset, DecorationTransform(decoration)));
	}
}

void ABuildingElement::BuildDecorations() {
	if (!building || !framework.IsValid()) return;
	for (const DecorationInstance& decoration : building->GetDecorations()) {
		const FModAsset asset = framework->ResolveAsset(decoration.assetPath, decoration.animPath);
		if (decoration.outdoor && asset.IsStaticMesh()) continue; // 室外常驻的跟外壳一起建，见BuildOpenAirFurniture
		if (HasOwnRange(asset)) continue;                          // 自己定了距离的Actor归摆件组件，见RegisterSceneProps
		nearProps.Add(ModProp::Place(this, elementRoot, asset, DecorationTransform(decoration)));
	}
}

void ABuildingElement::ExecuteLodOp(const FLodOp& op) {
	switch (op.type) {
	case ELodOpType::BuildShell:
		BuildShell();
		transitionPending = false;
		if (framework.IsValid()) framework->NotifyLodTransitionFinished();
		break;
	case ELodOpType::BuildTriggers:
		if (nearFloorCount > 0) BuildCollisionBox();
		break;
	case ELodOpType::DeleteFloorNear:
		DeleteFloorNear(op.floorIndex);
		break;
	case ELodOpType::DeleteNearRest:
		ClearNearSections();
		currentLod = ELod::Far;
		bFurnitureCollision = false;
		transitionPending = false;
		if (framework.IsValid()) framework->NotifyLodTransitionFinished();
		break;
	case ELodOpType::BuildFurnitureCollision:
		BuildFurnitureCollision(op.floorIndex);
		break;
	case ELodOpType::DeleteFurnitureCollision:
		DeleteFurnitureCollision(op.floorIndex);
		break;
	case ELodOpType::FinishTransition:
		transitionPending = false;
		if (framework.IsValid()) framework->NotifyLodTransitionFinished();
		break;
	case ELodOpType::BuildFloorExtras:
		BuildFloorSection(op.floorIndex, /*shell=*/false, /*extras=*/true);
		break;
	case ELodOpType::BuildElevatorCabins:
		BuildElevatorsForBuilding();
		break;
	case ELodOpType::FinishNear:
		currentLod = ELod::Near;
		transitionPending = false;
		bBuildingTowardNear = false;
		if (framework.IsValid()) framework->NotifyLodTransitionFinished();
		break;
	case ELodOpType::BuildDecorations:
		BuildDecorations();
		break;
	case ELodOpType::BuildRoomFurniture:
		BuildRoomFurniture(op.floorIndex);
		break;
	}
}

void ABuildingElement::Tick(float DeltaTime) {
	Super::Tick(DeltaTime);
	CORE_GUARD_BEGIN("ABuildingElement::Tick")

	if (!building || !framework.IsValid()) return;

	// 世界还在分阶段生成：先不做LOD切换(见AForeverFrameworkActor::BeginPlay)。
	if (!framework->IsWorldGenerationDone()) return;

	// 电梯行程放在最前面：不依赖玩家Pawn，也不管LOD(远景下电梯照样到站)。
	UpdateCabins(DeltaTime);
	// 站在门槛上乘电梯时，玩家一直和贯穿各层的门口触发盒重叠，不会补发Overlap事件，
	// 但脚下高度每帧在变：对正在显示选项的门口每帧按当前脚底高度重算self.floor。
	for (FElevatorFront& front : fronts) {
		if (front.bShown) SyncElevatorFront(front);
	}

	// 外壳(整栋楼的墙/地板/天花板)：世界生成完后每栋建一次，常驻不拆，所以远处LOD不再随距离加载/卸载任何东西。
	// 排进队列期间算"转场中"(世界冻结/IsLodSettled据此等全城外壳建完)，不做近远判定。
	if (!bShellQueued) {
		bShellQueued = true;
		if (nearFloorCount > 0) {
			floorTierOpQueue.Enqueue({ ELodOpType::BuildShell, -1 });
			transitionPending = true;
			framework->NotifyLodTransitionStarted();
		}
	}

	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);

	// 近处LOD等game_start广播完(开局剧情把玩家交给某个市民)才开始：生成阶段刚结束时玩家还是过渡用的DefaultPawn，
	// 这时只建外壳("加载场景外壳")，见AForeverFrameworkActor.md"分阶段生成"。
	if (pawn && framework->IsGameStarted()) {
		const float dist = GetLodDistance(pawn->GetActorLocation());
		// 两级LOD(外壳/近处)，迟滞区间：远->近阈值小(默认8)，近->远阈值大(默认16)，防止玩家在临界距离
		// 附近小范围来回走动时反复建/删楼梯/电梯/模型的组件。家具碰撞另有一档更近的距离(默认4/8)。
		if (!transitionPending) {
			if (currentLod == ELod::Far && dist <= framework->GetLodNearEnterDistance()) {
				EnqueueNearBuild(dist <= framework->GetFurnitureCollisionEnterDistance());
			}
			else if (currentLod == ELod::Near && dist > framework->GetLodFarExitDistance()) {
				EnqueueNearTeardown(/*countTransition=*/true);
			}
			else if (currentLod == ELod::Near && !bFurnitureCollision && dist <= framework->GetFurnitureCollisionEnterDistance()) {
				EnqueueFurnitureCollision(true);
			}
			else if (currentLod == ELod::Near && bFurnitureCollision && dist > framework->GetFurnitureCollisionExitDistance()) {
				EnqueueFurnitureCollision(false);
			}
		}
		else if (bBuildingTowardNear && dist > framework->GetLodFarExitDistance()) {
			// 还在建就已经走远了(高速路过)：剩下的建造不做了，直接拆。已经建出来的部分由拆除清掉；
			// 这一串的转场计数还没结束，拆除的最后一条(DeleteNearRest)负责结束它。
			floorTierOpQueue.Empty();
			bBuildingTowardNear = false;
			EnqueueNearTeardown(/*countTransition=*/false);
		}
	}

	// 每个操作都要先问框架组件要一份全地图共享的预算，耗尽就下一帧再继续。必须先判断队列是否为空再消耗预算，
	// 否则"这一帧无事可做"的building也会白吃预算。
	// 外壳操作走自己的预算，其余近处操作走按时间算的LOD预算(TryConsumeLodOpBudget)。
	FLodOp next;
	while (floorTierOpQueue.Peek(next)) {
		const bool granted = next.type == ELodOpType::BuildShell ? framework->TryConsumeShellBudget() : framework->TryConsumeLodOpBudget();
		if (!granted) break;
		FLodOp op;
		floorTierOpQueue.Dequeue(op);
		ExecuteLodOp(op);
	}
	CORE_GUARD_END
}

void ABuildingElement::UpdateCabins(float deltaSeconds) {
	// Core的ElevatorCabin记录当前高度/速度/目标楼层，这里每帧用StepCabin积分并写回，到站时把currentLevel
	// 更新成目标楼层。高度在Core里是地图单位，这里换算成UE单位积分再换回去。
	for (ElevatorCabin* cabin : building->GetElevatorCabins()) {
		if (!cabin || !cabin->IsMoving()) continue;
		cabin->Advance(deltaSeconds);
		float targetZ = building->GetFloorWorldZ(cabin->GetTargetLevel());
		float cruise = framework->GetCabinCruiseSpeed();
		float accel = cruise / FMath::Max(framework->GetCabinEaseSeconds(), 0.01f);
		float worldZ = cabin->GetCurrentZ() * BUILDING_WORLD_SCALE;
		float worldV = cabin->GetVelocity() * BUILDING_WORLD_SCALE;
		bool arrived = cruise <= 0.f || StepCabin(worldZ, worldV, targetZ * BUILDING_WORLD_SCALE, cruise, accel, deltaSeconds);
		if (arrived) cabin->Arrive(targetZ);
		else {
			cabin->SetCurrentZ(worldZ / BUILDING_WORLD_SCALE);
			cabin->SetVelocity(worldV / BUILDING_WORLD_SCALE);
		}
	}

	if (currentLod != ELod::Near) return;
	for (FElevatorCabin& cabin : cabins) {
		if (!cabin.cabin || !cabin.comp) continue;
		float z = cabin.cabin->GetCurrentZ() * BUILDING_WORLD_SCALE + BUILDING_HEIGHT_EPSILON;
		if (FMath::IsNearlyEqual(z, cabin.lastSyncedZ, 0.01f)) continue; // 没动就不碰组件，见FElevatorCabin::lastSyncedZ
		cabin.lastSyncedZ = z;
		cabin.comp->SetWorldLocation(FVector(cabin.worldX, cabin.worldY, z + cabin.meshZOffset));
		FVector innerLocation(cabin.innerX, cabin.innerY, z + cabin.innerHalfZ);
		if (cabin.innerTrigger) cabin.innerTrigger->SetWorldLocation(innerLocation);
	}

}
