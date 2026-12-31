#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Containers/Queue.h"
#include "Framework/ForeverBuildingFrameworkComponent.h"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "Element/ModProp.h"
#include "Mod/ModAssetSubsystem.h"

#include "BuildingElement.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UCompoundCollisionComponent;
class UBoxComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UMaterialInterface;
class ElevatorCabin;
class ElevatorFront;
class UMaterialInstanceDynamic;
class Building;
class Floor;
class Room;
struct SurfaceStyle;
struct FRoomLampPlacement;
struct FHitResult;
class UForeverBuildingFrameworkComponent;

// 每栋building一个独立Actor：近/远LOD组件、碰撞盒、电梯全部挂在这栋楼自己的Actor上(避免全地图共用一个owner时碰撞体焊接开销拖累)，
// LOD切换状态机在自己的Tick里跑，只共享框架组件的全局LOD操作预算，详见BuildingElement.md。
UCLASS()
class FOREVER_API ABuildingElement : public AActor
{
	GENERATED_BODY()

public:
	ABuildingElement();

	// 由GenerateBuildings()在SpawnActor之后立刻调用一次：绑定Building和framework(材质/网格解析缓存与共享配置都在framework上)，
	// 烘焙名字快照并登记场景摆件；Init不建外壳/检测盒，外壳由BuildShell建，进出盒随近处LOD生成。
	void Init(Building* inBuilding, UForeverBuildingFrameworkComponent* inFramework);

	virtual void Tick(float DeltaTime) override;

	// 置空building：关卡卸载时Core的Map可能先被delete，Actor之间EndPlay顺序不保证，只需保证自己EndPlay后Tick不再解引用building。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 电梯轿厢/门口的交互选项在运行中变了(add_option/remove_option，由AForeverFrameworkActor::
	// RefreshInteractOptions调用)：重新烘焙快照；玩家正压着它的触发盒时同步换掉屏幕上的选项。
	void RefreshElevatorCabinOptions(const ElevatorCabin* cabin);
	void RefreshElevatorFrontOptions(const ElevatorFront* front);
	static ABuildingElement* FindForBuilding(const Building* building);
	// 玩家切换操控(上下车/换人)后调用：所有楼的电梯触发盒按新Pawn重新判定选项弹不弹。
	// 换Pawn不会产生新的Begin/EndOverlap，不补判的话旧Pawn留下的选项会一直挂着。
	static void SyncElevatorOptionsForPlayer();

	// 这个碰撞盒是不是本栋楼某个Room的进入/离开检测盒，是则返回那个Room，否则nullptr。
	// 供玩家切换操控后按"当前重叠的盒子"重新判定所在房间用，不依赖进入/离开事件。
	Room* FindRoomOfBox(UPrimitiveComponent* box) const {
		Room* const* found = roomBoxLabels.Find(box);
		return found ? *found : nullptr;
	}

	// 这个碰撞盒是不是本栋楼整体的进入/离开检测盒，是则返回这栋楼，否则nullptr。
	// 供AForeverFrameworkActor::DescribeLocation按世界坐标反查所在建筑用。
	Building* FindBuildingOfBox(UPrimitiveComponent* box) const;

private:
	// Far=只有外壳(墙/地板/天花板)；Near=外壳+楼梯/坡道/轿厢/自定义模型。
	enum class ELod : uint8 { Far, Near };

	enum class ELodOpType : uint8 {
		BuildShell,          // 开局一次：整栋楼所有楼层的墙/地板/天花板(远近都有，常驻不拆)，用外壳预算
		BuildTriggers,       // 远->近，第1步：这栋楼的进出检测盒
		DeleteFloorNear,     // 近->远，每层一条：这层的房间检测盒、楼梯/坡道网格、家具碰撞(拆除分帧，2026-12-19)
		DeleteNearRest,      // 近->远，最后一条：建筑检测盒、电梯、自定义模型、家具ISM，执行完才更新currentLod
		BuildFloorExtras,    // 远->近，每层一条(只排有楼梯/坡道/房间的楼层)：楼梯/坡道网格+这层各房间的进出检测盒
		BuildElevatorCabins, // 远->近，所有BuildFloorExtras之后、FinishNear之前
		FinishNear,          // 远->近，最后一步(执行完才更新currentLod)
		BuildDecorations,    // 远->近，所有BuildFloorExtras之后、BuildElevatorCabins之前
		BuildRoomFurniture,  // 远->近，每层一条(只排有家具的楼层)，BuildDecorations之后、BuildElevatorCabins之前：只画不碰
		BuildFurnitureCollision,  // 每层一条：这层家具的碰撞(组合碰撞体)，只给家具碰撞距离内的楼建
		DeleteFurnitureCollision, // 每层一条：拆这层家具的碰撞
		FinishTransition,    // 只建/拆家具碰撞的那一串的最后一条：结束转场
	};

	struct FLodOp {
		ELodOpType type = ELodOpType::BuildShell;
		int32 floorIndex = -1; // 仅BuildFloorExtras/BuildRoomFurniture使用
	};

	// 电梯轿厢/门口共有的交互快照：interactNameOnly/cachedOptions是烘焙好的快照，弹出/收起选项只读它们，
	// 不解引用Core对象——和ADoorElement同一套安全原则。
	struct FElevatorInteract {
		FString interactNameOnly;
		TArray<FString> cachedOptions;
		bool hasScript = false;
		// 选项当前是否弹着。不计数：每次都按"当前操控的Pawn是否压着触发盒"重新判定(SyncElevator*)，
		// 否则开车进来、下车走开时车的EndOverlap已经不算玩家，计数停在1，选项永远不收。
		bool bShown = false;
	};

	// 一台电梯轿厢的近处LOD表现——只在currentLod==Near时存在，随ClearNearSections一起清空。
	// 轿厢的状态(所在楼层/行程)在Core的ElevatorCabin里，这里只按它摆放轿厢网格；innerTrigger是跟着轿厢移动的
	// 轿厢内触发盒，见Core/map/cabin.md。
	struct FElevatorCabin : FElevatorInteract {
		ElevatorCabin* cabin = nullptr;
		TObjectPtr<UStaticMeshComponent> comp;
		TObjectPtr<UBoxComponent> innerTrigger;
		float innerX = 0.f, innerY = 0.f; // 轿厢内触发盒的世界XY(靠门那一半的中心，不是轿厢中心)
		float worldX = 0.f, worldY = 0.f, rotation = 0.f;
		float innerHalfZ = 0.f; // 轿厢内触发盒半高，中心=轿厢底+这个值
		float meshZOffset = 0.f; // 轿厢mesh相对轿厢底的抬高(UE单位)，触发盒不受影响
		// 上一次同步到组件的轿厢高度(UE单位)。轿厢没动就不再SetWorldLocation：每次SetWorldLocation
		// 即使位置没变也会让组件重新做一遍碰撞重叠更新，近处楼多、电梯多时实测占游戏线程16毫秒。
		float lastSyncedZ = TNumericLimits<float>::Lowest();
	};

	// 一台电梯门口的近处LOD表现：一个贯穿这台电梯所有可达楼层的触发盒(开口外，厚kElevatorFrontDepth)，
	// 玩家进入时先按脚底高度把所在楼层写进门口脚本的self.floor再弹选项，见Core/map/front.md。
	struct FElevatorFront : FElevatorInteract {
		ElevatorFront* front = nullptr;
		TObjectPtr<UBoxComponent> trigger;
	};

	UBoxComponent* SpawnElevatorTrigger(float centerX, float centerY, float centerZ,
		float sizeX, float sizeY, float sizeZ, float rotation, bool isMovable, bool isFront);
	FElevatorCabin* FindElevatorCabinByTrigger(const UPrimitiveComponent* trigger);
	FElevatorFront* FindElevatorFrontByTrigger(const UPrimitiveComponent* trigger);
	void ShowElevatorOptions(const FElevatorInteract& interact);
	void HideElevatorOptions(const FElevatorInteract& interact);
	bool IsPlayerPawn(const AActor* actor) const;
	// 按当前操控的Pawn是否和触发盒重叠，弹出/收起这个实体的选项(门口弹出前先写self.floor)。
	void SyncElevatorCabin(FElevatorCabin& cabin);
	void SyncElevatorFront(FElevatorFront& front);

	UFUNCTION()
	void OnCabinOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnCabinOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);
	UFUNCTION()
	void OnFrontOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnFrontOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 当前存在的Element(按Building*查)，供RefreshElevator*Options的调用方找到电梯所在的那栋楼。
	static TMap<const Building*, TWeakObjectPtr<ABuildingElement>> elementsByBuilding;

	// 推进这栋楼所有电梯的行程(不管LOD，远景下电梯也会到站)，到站写回Core；近处时同步轿厢位置。
	void UpdateCabins(float deltaSeconds);

	// 一层楼的建造分两部分：shell=墙(含楼梯/坡道/电梯井道墙)/地板/天花板/一楼回形缝(远近都显示，常驻)，
	// extras=楼梯/坡道网格+这一层各房间的进出检测盒(只近处)。flush=是否立刻把暂存的ISM实例批量提交(BuildShell逐层调用，最后统一提交一次)。
	void BuildFloorSection(int32 floorIndex, bool shell, bool extras);
	// 整栋楼所有楼层的外壳，一次建完。
	void BuildShell();
	void BuildElevatorsForBuilding();
	// mod用AddDecoration指定的自定义模型(Building::GetDecorations()，世界摆位Core已经按朝向
	// 换算好)，近处LOD专属，ClearNearSections一并清理。
	void BuildDecorations();
	// 这一层(floorIndex=basements+level)所有房间的家具(Room::GetFurniture()，世界摆位Core已算好)：
	// 按mesh聚合进每栋楼每种mesh一个的ISM(跨楼层复用，无碰撞)，近处LOD专属，ClearNearSections一并销毁。
	void BuildRoomFurniture(int32 floorIndex);
	// 露天房间(Room::IsOpenAir)的家具：随外壳排进框架合并的常驻ISM，不随距离拆。
	void BuildOpenAirFurniture();
	// 这一层家具z=0对应的世界高度(地板面)。
	float GetFurnitureBaseZ(int32 level) const;
	static FTransform FurnitureTransform(const struct DecorationInstance& item, float baseZ);
	// 近处LOD的距离(地图单位)：玩家到楼体(body)最近边界的水平距离(楼体内为0)，加上到楼的高度范围(最低层底~楼顶)以外的高度差×kLodHeightWeight。
	// 人在楼里时高度差是0；飞机在几百米高空时脚下的楼不会进近处(原来只算水平距离，飞过的楼都要全套建一遍)。
	float GetLodDistance(const FVector& pawnWorldLocation) const;
	// 远->近的整串操作；withFurnitureCollision=这时已经在家具碰撞距离内，顺带建家具碰撞。
	void EnqueueNearBuild(bool withFurnitureCollision);
	// 近->远的整串操作(按层拆，最后DeleteNearRest)。countTransition=false时不再调NotifyLodTransitionStarted(取消正在建的那一串时，那次的计数还没结束)。
	void EnqueueNearTeardown(bool countTransition);
	// 只建/拆家具碰撞的一串(楼已经是近处)。
	void EnqueueFurnitureCollision(bool build);
	// 这一层(floorIndex)要建家具/固定物品的楼层号集合里有没有它；静态网格：路径->这层的实例变换；
	// 骨骼网格和Actor放进outProps(不要就传nullptr)。
	class UForeverRoomLightFrameworkComponent* GetRoomLights() const;
	// 继承ALampElement的Actor是灯，单独放进outLamps(为空就不收)，不当普通Actor摆。
	void GatherFloorFurniture(int32 floorIndex, TMap<FString, TArray<FTransform>>& outTransformsByMesh, TArray<TPair<FModAsset, FTransform>>* outProps, TArray<FRoomLampPlacement>* outLamps) const;
	void BuildFurnitureCollision(int32 floorIndex);
	void DeleteFurnitureCollision(int32 floorIndex);
	void DeleteFloorNear(int32 floorIndex);
	void ClearNearSections();
	void ExecuteLodOp(const FLodOp& op);

	// building进入/离开检测用的碰撞盒。水平=body矩形，垂直=整栋楼Z范围，三个方向各+0.01
	// (地图单位)，和Room碰撞盒的各-0.01配对，两者贴合的边界不会因为完全重合而在Overlap判定
	// 上抖动。进入近处时(BuildTriggers)创建，离开近处时(ClearNearSections)销毁。
	void BuildCollisionBox();

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 某一层所有Room的进入/离开检测碰撞盒，随这一层的BuildFloorExtras创建，离开近处时统一销毁。
	void BuildRoomCollisionBoxes(int32 level);
	// 房间盒刚建好：Core里这个房间持有的可移动物品，此刻位置不在盒子里的(盒子没建时被推出去的)转成直接放在场景里的物品。
	void DetachAssetsOutside(Room* room, const UBoxComponent* box);
	// 世界坐标点在不在盒子里(盒子局部坐标和未缩放的半尺寸比)。
	static bool IsInsideBox(const UBoxComponent* box, const FVector& point);
	class UForeverAssetFrameworkComponent* FindAssetFramework() const;

	UFUNCTION()
	void OnRoomOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnRoomOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	// 墙体/地板/天花板cube不再是这栋楼自己的组件：外壳开局建一次就不再增删，实例排进框架组件里全城合并的ISM
	// (UForeverBuildingFrameworkComponent::QueueShellCube/QueueShellBox)，见BuildingElement.md。
	void AddCubeInstance(float centerX, float centerY, float centerZ,
		float sizeX, float sizeY, float sizeZ, float rotation, UMaterialInterface* material);
	void AddBoxInstance(float centerX, float centerY, float centerZ,
		float sizeX, float sizeY, float sizeZ, float rotation, const FBoxMaterialKey& key);
	// 一个盒子六个面的材质：面上没指定的用fallback。
	FBoxMaterialKey ResolveBox(const SurfaceStyle* style, UMaterialInstanceDynamic* fallback) const;
	// 这栋楼的贴图坐标系(朝向+楼体角点)，写进外壳实例的自定义数据。
	FShellFrame ShellFrame(float rotation) const;

	// 按目标尺寸缩放摆放一个网格实体，供楼梯/坡道/电梯轿厢这类有真实3D资产的元素用。isMovable
	// 只有电梯轿厢会传true。
	UStaticMeshComponent* SpawnMesh(float centerX, float centerY, float centerZ,
		float sizeX, float sizeY, float sizeZ, float rotation, UStaticMesh* mesh, UMaterialInterface* material,
		bool isMovable = false);

	// 逐段生成墙体cube，门/窗开口处不生成任何东西。styles是4项(下标=墙朝向)的SurfaceStyle，可为nullptr(=都没标签)。
	void BuildWallsForElement(float floorBaseZ, float floorHeight,
		float elemCenterX, float elemCenterY, float elemSizeX, float elemSizeY,
		bool wallWest, bool wallEast, bool wallNorth, bool wallSouth,
		const std::unordered_map<int, std::vector<std::array<float, 8>>>& doors,
		const std::unordered_map<int, std::vector<std::array<float, 8>>>& windows,
		UMaterialInstanceDynamic* wallMaterial, const SurfaceStyle* styles = nullptr);

	Building* building = nullptr;
	TWeakObjectPtr<UForeverBuildingFrameworkComponent> framework;

	UPROPERTY()
	TObjectPtr<USceneComponent> elementRoot;

	ELod currentLod = ELod::Far;
	bool transitionPending = false;
	// 队列里正在排的是远->近那一串(还没到FinishNear)：这时玩家已经走远可以取消，直接改排拆除。
	bool bBuildingTowardNear = false;
	// 家具碰撞已建好或已排进队列(家具碰撞距离内)。
	bool bFurnitureCollision = false;
	// 有家具/固定物品的楼层(floorIndex)，远->近和建家具碰撞时都按它排。
	TArray<int32> GetFurnitureFloors() const;
	bool bShellQueued = false; // 外壳的BuildShell已排进队列(只排一次)
	int32 nearFloorCount = 0; // basements+layers，BuildShell/BuildFloorExtras按floorIndex 0..nearFloorCount-1处理

	// 近处这栋building当前占用的楼梯/坡道3D网格组件(SpawnMesh产出，网格/材质各不相同、
	// 数量少，不纳入ISM改造)，按floorIndex分组，方便ClearNearSections整栋清空。墙体/
	// 地板/天花板cube走框架组件合并的外壳ISM，不经过这个数组。
	TArray<TArray<TObjectPtr<UStaticMeshComponent>>> nearComponentsByFloor;
	// 电梯轿厢，近处LOD专属，ClearNearSections时一并清空。
	TArray<FElevatorCabin> cabins;
	TArray<FElevatorFront> fronts;
	// 自定义模型(BuildDecorations产出)，近处LOD专属，ClearNearSections时销毁。
	// 家具/固定物品里的骨骼网格和Actor(BuildRoomFurniture产出)也放在这里。
	TArray<FModProp> nearProps;
	// 装饰里自己定了显示距离的Actor(ASceneElement)：不跟近处LOD，Init时登记给摆件组件，这里是登记的id。
	TArray<int32> scenePropIds;
	void RegisterSceneProps();
	static FTransform DecorationTransform(const struct DecorationInstance& decoration);
	// 房间家具ISM(BuildRoomFurniture产出)：key=mesh路径，近处LOD专属，ClearNearSections时销毁。碰撞用网格资产自带的简单碰撞。
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> nearFurnitureISM;
	// 家具的碰撞(组合碰撞体，UCompoundCollisionComponent::BuildPacked)，按floorIndex分组，只在家具碰撞距离内存在。
	// 不进UPROPERTY数组(嵌套TArray不能反射)：组件由Actor的组件树(AddInstanceComponent)持有。
	TArray<TArray<TWeakObjectPtr<UCompoundCollisionComponent>>> nearFurnitureCollisionByFloor;

	// 近/远LOD切换的操作队列，每帧按框架组件的全局预算出队，见Tick()/TryConsumeLodOpBudget。
	TQueue<FLodOp> floorTierOpQueue;

	UPROPERTY()
	TObjectPtr<UBoxComponent> collisionBox;
	// 进出建筑事件用的名字快照(building->GetName()/所在园区的GetName()，不在园区里为空)。
	std::string buildingNameOnly;
	std::string zoneNameOnly;

	// Room碰撞盒对应组件指针 -> 这个盒子对应哪个Room*——一栋楼有多个Room，不能像building
	// 自己的碰撞盒那样只用一个FString，需要按组件查表。回调里同时用它反查Room*(更新
	// Player::SetCurrentRoom，见Source/Core/player/player.h"武器只挂肩膀"一节旁边的房间
	// 物理绑定)和现场用room->GetAddress()生成调试文本(不预先烘焙字符串)。不能标
	// UPROPERTY——Room*是Core层类型，不是UObject/USTRUCT，UHT反射不认；GC安全性不受影响，
	// 这些UPrimitiveComponent由Actor自己的组件树持有，见类注释同类说明。
	TMap<UPrimitiveComponent*, Room*> roomBoxLabels;
};
