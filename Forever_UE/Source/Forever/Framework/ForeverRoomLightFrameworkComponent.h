#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"

#include "Element/LampElement.h"

#include <vector>

#include "ForeverRoomLightFrameworkComponent.generated.h"

class Citizen;
class Map;
class Room;
class Time;
class UInstancedStaticMeshComponent;
class ULightComponent;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;

// 房间里摆的一盏灯(家具的资产是继承ALampElement的蓝图)，建筑近处LOD建一层家具时交过来。
struct FRoomLampPlacement {
	UClass* lampClass = nullptr;
	FTransform transform;        // 世界
	const Room* room = nullptr;
	float floorBottom = 0.f, floorTop = 0.f; // 这一层的高度范围(cm)，真光源只给玩家同一层的灯
};

// 房间灯光的画面：每个房间多亮由Core算(Source/Core/map/room_light.md)，这里把亮度推给灯罩、窗户和真光源。
// 灯不生成Actor：外形合并成ISM，真光源只给玩家附近的几盏。详见ForeverRoomLightFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverRoomLightFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverRoomLightFrameworkComponent();

	// 每帧由AForeverFrameworkActor::Tick调用：推进Core的房间亮度，把变了的推给灯罩和窗户，再分配真光源。
	// controlled是玩家操控的市民，playerRoom是玩家所在房间，都可为空。
	void UpdateRoomLights(Map* map, const Time& gameTime, double latitudeDegrees, bool darkWeather, const Citizen* controlled, Room* playerRoom, float deltaTime);

	// 一栋楼近处LOD建出/拆掉房间里的灯。ISM挂在root上、归owner所有。
	void AddLamps(AActor* owner, USceneComponent* root, const TArray<FRoomLampPlacement>& lamps);
	void RemoveLamps(const AActor* owner);

	// 登记一扇窗：常驻外壳ISM里的第instance个实例，亮度写进逐实例数据dataIndex。
	void AddWindow(const Room* room, UInstancedStaticMeshComponent* ism, int32 instance, int32 dataIndex, bool bPushNow = false);
	// 每个房间固定的随机数，窗户材质用它定明暗、色温、拉不拉窗帘：住宅0~1，其它房间1~2(不拉窗帘)。
	static float WindowSeed(const Room* room);

	// 现在有几盏灯用着真光源(测试用)。
	int32 GetRealLightCount() const { return slots.Num(); }

	// 同时最多几盏灯有真光源(带阴影)。先给玩家所在房间的灯，有剩再给同一层附近亮着灯的房间，都是近的先。
	UPROPERTY(EditAnywhere, Category = "RoomLight")
	int32 maxRealLights = 8;

	// 别的房间的灯，离玩家超过这个水平距离(cm)不给真光源。
	UPROPERTY(EditAnywhere, Category = "RoomLight")
	float neighborDistance = 2000.f;

	// 真光源淡入淡出的秒数。
	UPROPERTY(EditAnywhere, Category = "RoomLight")
	float fadeSeconds = 0.3f;

	// 隔多少秒重新挑一次哪些灯有真光源；玩家换了房间马上挑。
	UPROPERTY(EditAnywhere, Category = "RoomLight")
	float selectInterval = 0.2f;

private:
	// 一种灯蓝图的外形和光源，第一次见到时临时生成一个来读。
	struct FLampPart {
		TWeakObjectPtr<UStaticMesh> mesh;
		TArray<TWeakObjectPtr<UMaterialInterface>> materials;
		FTransform relative;
		bool castShadow = true;
	};
	struct FLampTemplate {
		TArray<FLampPart> parts;
		TArray<FLampLightSettings> lights;
	};
	struct FGlow { // 一个ISM实例的亮度写在哪
		TWeakObjectPtr<UInstancedStaticMeshComponent> ism;
		int32 instance = 0, dataIndex = 0;
	};
	struct FRoomLamp {
		int32 id = 0;
		const FLampTemplate* lamp = nullptr;
		FTransform transform;
		float floorBottom = 0.f, floorTop = 0.f;
	};
	struct FRoomLamps {
		TArray<FRoomLamp> lamps;
		TArray<FGlow> glows;
	};
	struct FOwnerLamps {
		TMap<const FLampPart*, TWeakObjectPtr<UInstancedStaticMeshComponent>> meshes;
		TSet<const Room*> rooms;
	};
	struct FSlot { // 一盏有真光源的灯
		int32 lampId = 0;
		const Room* room = nullptr;
		const FLampTemplate* lamp = nullptr;
		TArray<TWeakObjectPtr<ULightComponent>> lights;
		float power = 1.f; // 灯放大后的光强倍数
		float level = 0.f;
		bool wanted = true;
	};

	const FLampTemplate* GetTemplate(UClass* lampClass);
	void PushWindows(const Room* room);
	void PushLamps(const Room* room);
	void SelectRealLights(const Room* playerRoom);
	void FadeRealLights(float deltaTime);
	void AcquireSlot(const FRoomLamp& lamp, const Room* room);

	TMap<TWeakObjectPtr<UClass>, TUniquePtr<FLampTemplate>> templates;
	TMap<const Room*, FRoomLamps> lampsByRoom;
	TMap<const Room*, TArray<FGlow>> windowsByRoom;
	TMap<const AActor*, FOwnerLamps> owners;
	TArray<FSlot> slots;
	TSet<const Room*> litRooms; // 有真光源的房间：窗玻璃不发光，直接看见屋里
	std::vector<Room*> changed;
	const Room* lastPlayerRoom = nullptr;
	float selectTimer = 0.f;
	int32 nextLampId = 1;
};
