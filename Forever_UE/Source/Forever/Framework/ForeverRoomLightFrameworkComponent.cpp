#include "Framework/ForeverRoomLightFrameworkComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

#include "Element/LampElement.h"

#include "common/utility.h"
#include "map/map.h"
#include "map/room.h"
#include "map/room_light.h"

using namespace std;

UForeverRoomLightFrameworkComponent::UForeverRoomLightFrameworkComponent() {
	PrimaryComponentTick.bCanEverTick = false;
}

void UForeverRoomLightFrameworkComponent::UpdateRoomLights(Map* map, const Time& gameTime, double latitudeDegrees, bool darkWeather, const Citizen* controlled, Room* playerRoom, float deltaTime) {
	if (!map) return;
	changed.clear();
	map->GetRoomLights().Update(*map, gameTime, latitudeDegrees, darkWeather, controlled, playerRoom, changed);
	for (const Room* room : changed) {
		PushLamps(room);
		PushWindows(room);
	}
	selectTimer += deltaTime;
	if (selectTimer >= selectInterval || playerRoom != lastPlayerRoom || !changed.empty()) {
		selectTimer = 0.f;
		lastPlayerRoom = playerRoom;
		SelectRealLights(playerRoom);
	}
	FadeRealLights(deltaTime);
}

const UForeverRoomLightFrameworkComponent::FLampTemplate* UForeverRoomLightFrameworkComponent::GetTemplate(UClass* lampClass) {
	if (const TUniquePtr<FLampTemplate>* found = templates.Find(lampClass)) return found->Get();
	TUniquePtr<FLampTemplate> lamp = MakeUnique<FLampTemplate>();
	FActorSpawnParameters params;
	params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	params.ObjectFlags |= RF_Transient;
	if (ALampElement* actor = GetWorld()->SpawnActor<ALampElement>(lampClass, FVector(0.f, 0.f, 500000.f), FRotator::ZeroRotator, params)) {
		TInlineComponentArray<UStaticMeshComponent*> components;
		actor->GetComponents(components);
		for (const UStaticMeshComponent* component : components) {
			if (!component->GetStaticMesh()) continue;
			FLampPart& part = lamp->parts.AddDefaulted_GetRef();
			part.mesh = component->GetStaticMesh();
			for (int32 slot = 0; slot < component->GetNumMaterials(); slot++) part.materials.Add(component->GetMaterial(slot));
			part.relative = component->GetComponentTransform().GetRelativeTransform(actor->GetActorTransform());
			part.castShadow = actor->meshSettings.castShadow;
		}
		lamp->lights = actor->GetLightSettings();
		actor->Destroy();
	}
	return templates.Add(lampClass, MoveTemp(lamp)).Get();
}

void UForeverRoomLightFrameworkComponent::AddLamps(AActor* owner, USceneComponent* root, const TArray<FRoomLampPlacement>& lamps) {
	if (!owner || lamps.IsEmpty()) return;
	FOwnerLamps& owned = owners.FindOrAdd(owner);
	TMap<const FLampPart*, TArray<FTransform>> transforms;
	TMap<const FLampPart*, TArray<const Room*>> rooms;
	TSet<const Room*> touched;
	for (const FRoomLampPlacement& placement : lamps) {
		const FLampTemplate* lamp = GetTemplate(placement.lampClass);
		if (!lamp || !placement.room) continue;
		lampsByRoom.FindOrAdd(placement.room).lamps.Add({ nextLampId++, lamp, placement.transform, placement.floorBottom, placement.floorTop });
		for (const FLampPart& part : lamp->parts) {
			transforms.FindOrAdd(&part).Add(part.relative * placement.transform);
			rooms.FindOrAdd(&part).Add(placement.room);
		}
		owned.rooms.Add(placement.room);
		touched.Add(placement.room);
	}
	for (const auto& [part, list] : transforms) {
		UInstancedStaticMeshComponent* ism = owned.meshes.FindRef(part).Get();
		if (!ism) {
			ism = NewObject<UInstancedStaticMeshComponent>(owner, NAME_None, RF_Transient);
			ism->SetStaticMesh(part->mesh.Get());
			for (int32 slot = 0; slot < part->materials.Num(); slot++) ism->SetMaterial(slot, part->materials[slot].Get());
			ism->SetupAttachment(root);
			ism->SetMobility(EComponentMobility::Static);
			ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ism->SetGenerateOverlapEvents(false);
			ism->SetCastShadow(part->castShadow);
			ism->NumCustomDataFloats = 1; // 亮度，灯罩材质用PerInstanceCustomData读
			ism->RegisterComponent();
			owner->AddInstanceComponent(ism);
			owned.meshes.Add(part, ism);
		}
		const int32 first = ism->GetInstanceCount();
		ism->AddInstances(list, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		const TArray<const Room*>& partRooms = rooms[part];
		for (int32 i = 0; i < list.Num(); i++) lampsByRoom[partRooms[i]].glows.Add({ ism, first + i, 0 });
	}
	for (const Room* room : touched) PushLamps(room);
	selectTimer = selectInterval;
}

void UForeverRoomLightFrameworkComponent::RemoveLamps(const AActor* owner) {
	FOwnerLamps owned;
	if (!owners.RemoveAndCopyValue(owner, owned)) return;
	for (const Room* room : owned.rooms) lampsByRoom.Remove(room);
	for (const auto& [part, weak] : owned.meshes) {
		if (UInstancedStaticMeshComponent* ism = weak.Get()) {
			if (AActor* actor = ism->GetOwner()) actor->RemoveInstanceComponent(ism);
			ism->DestroyComponent();
		}
	}
	selectTimer = selectInterval; // 下一帧重新挑，用着真光源的灯会淡出
}

void UForeverRoomLightFrameworkComponent::AddWindow(const Room* room, UInstancedStaticMeshComponent* ism, int32 instance, int32 dataIndex, bool bPushNow) {
	if (!room || !ism) return;
	windowsByRoom.FindOrAdd(room).Add({ ism, instance, dataIndex });
	// 中途加进来的(窗被打碎后换上的发光假窗)：马上写上房间现在的亮度，不等下一次亮度变化。
	if (bPushNow) ism->SetCustomDataValue(instance, dataIndex, litRooms.Contains(room) ? 0.f : room->GetLightBrightness());
}

float UForeverRoomLightFrameworkComponent::WindowSeed(const Room* room) {
	if (!room) return 1.f;
	const float random = static_cast<float>(hash<string>()(room->GetAddress()) % 997) / 997.f;
	return room->IsResidence() ? random : random + 1.f;
}

void UForeverRoomLightFrameworkComponent::PushLamps(const Room* room) {
	const FRoomLamps* lamps = lampsByRoom.Find(room);
	if (!lamps) return;
	for (const FGlow& glow : lamps->glows) {
		if (UInstancedStaticMeshComponent* ism = glow.ism.Get()) ism->SetCustomDataValue(glow.instance, glow.dataIndex, room->GetLightBrightness());
	}
}

void UForeverRoomLightFrameworkComponent::PushWindows(const Room* room) {
	const TArray<FGlow>* windows = windowsByRoom.Find(room);
	if (!windows) return;
	const float value = litRooms.Contains(room) ? 0.f : room->GetLightBrightness();
	for (const FGlow& glow : *windows) {
		if (UInstancedStaticMeshComponent* ism = glow.ism.Get()) ism->SetCustomDataValue(glow.instance, glow.dataIndex, value);
	}
}

void UForeverRoomLightFrameworkComponent::SelectRealLights(const Room* playerRoom) {
	const APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn) return;
	const FVector viewer = pawn->GetActorLocation();

	struct FCandidate { const FRoomLamp* lamp; const Room* room; double score; };
	TArray<FCandidate> candidates;
	for (const auto& [room, lamps] : lampsByRoom) {
		if (room->GetLightBrightness() <= 0.f) continue;
		for (const FRoomLamp& lamp : lamps.lamps) {
			if (lamp.lamp->lights.IsEmpty() || viewer.Z < lamp.floorBottom || viewer.Z >= lamp.floorTop) continue;
			double distance = FVector::Dist2D(viewer, lamp.transform.GetLocation());
			if (room != playerRoom && distance > neighborDistance) continue;
			// 已经亮着的灯占一点便宜，免得玩家站在两盏灯正中间时来回换。
			if (slots.ContainsByPredicate([&](const FSlot& slot) { return slot.lampId == lamp.id; })) distance -= 100.0;
			candidates.Add({ &lamp, room, distance + (room == playerRoom ? 0.0 : 1e6) });
		}
	}
	candidates.Sort([](const FCandidate& a, const FCandidate& b) { return a.score < b.score; });
	candidates.SetNum(FMath::Min(candidates.Num(), maxRealLights));

	for (FSlot& slot : slots) slot.wanted = false;
	TArray<const FCandidate*> wanting;
	for (const FCandidate& candidate : candidates) {
		if (FSlot* slot = slots.FindByPredicate([&](const FSlot& s) { return s.lampId == candidate.lamp->id; })) slot->wanted = true;
		else wanting.Add(&candidate);
	}
	// 名额满了就等退场的淡完再上(下一次挑)。
	for (const FCandidate* candidate : wanting) if (slots.Num() < maxRealLights) AcquireSlot(*candidate->lamp, candidate->room);
}

void UForeverRoomLightFrameworkComponent::AcquireSlot(const FRoomLamp& lamp, const Room* room) {
	AActor* owner = GetOwner();
	FSlot& slot = slots.AddDefaulted_GetRef();
	slot.lampId = lamp.id;
	slot.room = room;
	slot.lamp = lamp.lamp;
	const float scale = static_cast<float>(lamp.transform.GetScale3D().X); // 灯放大几倍，照得就远几倍，光强按平方变(发光面积)
	slot.power = scale * scale;
	for (const FLampLightSettings& settings : lamp.lamp->lights) {
		ULightComponent* light = ALampElement::CreateLight(owner, settings);
		const FTransform placed = FTransform(settings.relativeRotation, settings.relativeLocation) * lamp.transform;
		light->SetWorldLocationAndRotation(placed.GetLocation(), placed.GetRotation());
		if (ULocalLightComponent* local = Cast<ULocalLightComponent>(light)) local->SetAttenuationRadius(settings.attenuationRadius * scale);
		light->SetIntensity(0.f);
		light->SetVolumetricScatteringIntensity(0.f); // 不进体积雾：室内看不出来，省GPU
		light->RegisterComponent();
		slot.lights.Add(light);
	}
	if (!litRooms.Contains(room)) {
		litRooms.Add(room);
		PushWindows(room);
	}
}

void UForeverRoomLightFrameworkComponent::FadeRealLights(float deltaTime) {
	const float step = fadeSeconds > 0.f ? deltaTime / fadeSeconds : 1.f;
	bool released = false;
	for (int32 i = slots.Num() - 1; i >= 0; i--) {
		FSlot& slot = slots[i];
		const float target = slot.wanted ? slot.room->GetLightBrightness() : 0.f;
		if (slot.level != target) {
			slot.level = FMath::FInterpConstantTo(slot.level, target, 1.f, step);
			for (int32 k = 0; k < slot.lights.Num(); k++) {
				if (ULightComponent* light = slot.lights[k].Get()) light->SetIntensity(slot.lamp->lights[k].intensity * slot.power * slot.level);
			}
		}
		if (slot.wanted || slot.level > 0.f) continue;
		for (const TWeakObjectPtr<ULightComponent>& light : slot.lights) if (light.IsValid()) light->DestroyComponent();
		const Room* room = slot.room;
		slots.RemoveAtSwap(i);
		released = true;
		if (!slots.ContainsByPredicate([room](const FSlot& other) { return other.room == room; })) {
			litRooms.Remove(room);
			PushWindows(room);
		}
	}
	if (released) selectTimer = selectInterval; // 空出名额，下一帧补上等着的灯
}
