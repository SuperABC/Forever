#include "UI/InventoryTransfer.h"

#include "Framework/ForeverAssetFrameworkComponent.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverStoryFrameworkComponent.h"

#include "player/player.h"
#include "player/asset.h"
#include "map/room.h"

namespace {

	struct RSource {
		EInvZone zone = EInvZone::Container;
		Asset* asset = nullptr;
		Asset* parent = nullptr;
	};
	struct RDest {
		EInvZone zone = EInvZone::Container;
		Asset* container = nullptr;
	};

	// asset是不是container的祖先(或就是它)：把容器拖进自己/自己的后代会成环。
	bool ContainsRecursive(const Asset* asset, const Asset* target) {
		if (asset == target) return true;
		for (const auto& [name, content] : asset->GetContents()) {
			if (ContainsRecursive(content, target)) return true;
		}
		return false;
	}

	// 目标规则，见InventoryWidget.h/计划里的表。slotAsset的占用也在这里查。
	bool CanPlace(Player* player, const RDest& dest, Asset* asset, FString& error) {
		switch (dest.zone) {
		case EInvZone::LeftShoulder:
		case EInvZone::RightShoulder:
			if (!asset->IsWeapon()) { error = TEXT("肩膀上只能放武器"); return false; }
			break;
		case EInvZone::LeftHand:
		case EInvZone::RightHand:
			if (asset->GetMobility() != AssetMobility::Object && asset->GetMobility() != AssetMobility::Fixture) { error = TEXT("这个物品拿不起来"); return false; }
			if (asset->IsTwoHanded() && (player->GetLeftHand() || player->GetRightHand())) { error = TEXT("这件东西要两只手都空着才能拿"); return false; }
			break;
		case EInvZone::Back:
			if (asset->GetMobility() != AssetMobility::Object || !asset->GetBackpack()) { error = TEXT("后背只能放背包"); return false; }
			break;
		case EInvZone::Container:
			if (!dest.container || !dest.container->IsContainer()) { error = TEXT("没有选中容器"); return false; }
			break;
		case EInvZone::Room:
			if (!dest.container && !player->GetCurrentRoom()) { error = TEXT("当前不在房间内"); return false; }
			break;
		case EInvZone::Nearby:
			break;
		}

		if (InventoryTransfer::IsSlot(dest.zone)) {
			if (player->GetByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(dest.zone)))) { error = TEXT("该位置已有物品"); return false; }
		}
		if (dest.container && ContainsRecursive(asset, dest.container)) { error = TEXT("不能把容器放进它自己里面"); return false; }
		return true;
	}

	// 目标列表(容器内容/房间根/附近根)里同type且非容器的物品，用于合并堆叠。
	Asset* FindMergeTarget(Player* player, UForeverAssetFrameworkComponent* assetFramework, FVector pawnLocation,
		const RDest& dest, Asset* asset) {
		if (!asset->IsStackable() || asset->IsContainer() || InventoryTransfer::IsSlot(dest.zone)) return nullptr;

		auto matches = [&](Asset* candidate) {
			return candidate && candidate != asset && candidate->GetCount() > 0 && candidate->IsStackable() && !candidate->IsContainer()
				&& !candidate->IsFixture() && candidate->GetType() == asset->GetType();
		};
		if (dest.container) {
			for (const auto& [name, content] : dest.container->GetContents()) if (matches(content)) return content;
		} else if (dest.zone == EInvZone::Room) {
			if (Room* room = player->GetCurrentRoom()) {
				for (const auto& [name, content] : room->GetAssets()) if (matches(content)) return content;
			}
		} else if (dest.zone == EInvZone::Nearby) {
			// 和面板的"附近"列表用同一个 CollectNearby(以玩家为中心的10米球)，不能把全城同名物品并进来。
			TArray<Asset*> nearby;
			if (assetFramework) assetFramework->CollectNearby(pawnLocation, InventoryTransfer::NearbyRadiusCm, nearby);
			for (Asset* candidate : nearby) if (matches(candidate)) return candidate;
		}
		return nullptr;
	}

	Player::WorldAssetTransform MakeTransform(FVector location) {
		// Core里的地面摆位是地图单位(1=1000 UE单位)。之后SpawnWorldAsset还会按实际生成点再写一次。
		Player::WorldAssetTransform transform;
		transform.x = static_cast<float>(location.X / 1000.0);
		transform.y = static_cast<float>(location.Y / 1000.0);
		transform.z = static_cast<float>(location.Z / 1000.0);
		return transform;
	}

	bool Place(Player* player, const RDest& dest, Asset* asset, FVector pawnLocation) {
		if (InventoryTransfer::IsSlot(dest.zone)) {
			return player->AddByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(dest.zone)), asset);
		}
		if (dest.container) return dest.container->AddContent(asset);
		if (dest.zone == EInvZone::Room) {
			Room* room = player->GetCurrentRoom();
			if (!room) return false;
			room->AddAsset(asset);
			return true;
		}
		if (dest.zone == EInvZone::Nearby) return player->AddWorldAsset(asset, MakeTransform(pawnLocation));
		return false;
	}

	// 把asset从源位置摘下来(不delete)。nearbyEntry用来在回滚时原样放回附近根。
	bool Detach(Player* player, const RSource& source, Player::WorldAsset& nearbyEntry) {
		Asset* asset = source.asset;
		if (InventoryTransfer::IsSlot(source.zone)) {
			return player->RemoveByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(source.zone))) == asset;
		}
		if (source.parent) return source.parent->RemoveContent(asset->GetName()) == asset;
		if (source.zone == EInvZone::Room) {
			Room* room = player->GetCurrentRoom();
			return room && room->RemoveAsset(asset->GetName()) == asset;
		}
		if (source.zone == EInvZone::Nearby) {
			auto it = player->GetWorldAssets().find(asset->GetName());
			if (it == player->GetWorldAssets().end()) return false;
			nearbyEntry = it->second;
			return player->RemoveWorldAsset(asset->GetName()) == asset;
		}
		return false;
	}

	// 回滚：把整个摘下来的asset放回源位置。
	void Reattach(Player* player, const RSource& source, const Player::WorldAsset& nearbyEntry) {
		Asset* asset = source.asset;
		if (InventoryTransfer::IsSlot(source.zone)) {
			player->AddByPath(TCHAR_TO_UTF8(*InventoryTransfer::SlotPath(source.zone)), asset);
		} else if (source.parent) {
			source.parent->AddContent(asset);
		} else if (source.zone == EInvZone::Room) {
			if (Room* room = player->GetCurrentRoom()) room->AddAsset(asset);
		} else if (source.zone == EInvZone::Nearby) {
			player->AddWorldAsset(asset, asset->GetGround()); // 摆位一直记在物品自己身上
		}
	}

	// get_asset/lose_asset事件：地面区(房间/附近)->身上区(肩/手/背/容器)是获得(成功或失败)，身上区->地面区是
	// 失去(只会成功)，同类区之间不发。事件发给这件资产自己的脚本(sender传空)，容器会连里面的东西一起发，
	// 并在左上角显示，见UForeverStoryFrameworkComponent::NotifyAssetEvent。
	void NotifyTransfer(UForeverAssetFrameworkComponent* assetFramework, const RSource& source, const RDest& dest,
		Asset* asset, bool bSuccess) {
		AForeverFrameworkActor* framework = assetFramework ? Cast<AForeverFrameworkActor>(assetFramework->GetOwner()) : nullptr;
		UForeverStoryFrameworkComponent* story = framework ? framework->GetStoryFramework() : nullptr;
		if (!story || !asset) return;

		auto isGround = [](EInvZone zone) { return zone == EInvZone::Room || zone == EInvZone::Nearby; };
		auto isBody = [](EInvZone zone) { return InventoryTransfer::IsSlot(zone) || zone == EInvZone::Container; };
		if (isGround(source.zone) && isBody(dest.zone)) {
			story->NotifyAssetEvent(asset, /*bGet=*/true, bSuccess ? "success" : "fail", nullptr);
		}
		else if (isBody(source.zone) && isGround(dest.zone) && bSuccess) {
			story->NotifyAssetEvent(asset, /*bGet=*/false, "success", nullptr);
		}
	}

	// 源/目标是房间根或附近根的物品才有对应的世界Actor。
	bool HasWorldActor(EInvZone zone, Asset* container) {
		return !container && (zone == EInvZone::Room || zone == EInvZone::Nearby);
	}

	bool IsShoulder(EInvZone zone) {
		return zone == EInvZone::LeftShoulder || zone == EInvZone::RightShoulder;
	}

	// 把武器asset拖到已有武器occupant的肩膀上：两把互换，肩上的武器放到asset原来的位置(同一个槽位/容器/房间/附近)。
	// 摘下两件→校验occupant能不能放到asset的原位置→各自放好；任一步失败整体回滚。
	bool SwapShoulderWeapon(Player* player, UForeverAssetFrameworkComponent* assetFramework, FVector pawnLocation,
		const RSource& source, const RDest& dest, Asset* occupant, FString& OutError) {
		Asset* asset = source.asset;
		if (asset->GetCount() != 1 || occupant->GetCount() != 1) { OutError = TEXT("成堆的武器不能互换"); return false; }

		const RDest sourceDest{ source.zone, source.parent };
		const RSource occupantSource{ dest.zone, occupant, nullptr };

		Player::WorldAsset nearbyEntry;
		if (!Detach(player, source, nearbyEntry)) { OutError = TEXT("无法取出物品"); return false; }
		Player::WorldAsset ignored;
		if (!Detach(player, occupantSource, ignored)) {
			Reattach(player, source, nearbyEntry);
			OutError = TEXT("无法取出肩上的武器");
			return false;
		}

		auto rollback = [&](bool occupantPlaced) {
			if (occupantPlaced) Detach(player, RSource{ source.zone, occupant, source.parent }, ignored);
			Reattach(player, occupantSource, ignored);
			Reattach(player, source, nearbyEntry);
		};

		FString error;
		if (!CanPlace(player, sourceDest, occupant, error)) {
			rollback(false);
			OutError = TEXT("肩上的武器放不到这里：") + error;
			return false;
		}
		if (!Place(player, sourceDest, occupant, pawnLocation)) {
			rollback(false);
			OutError = TEXT("肩上的武器放不下(位置已被占用或空间不足)");
			return false;
		}
		if (!Place(player, dest, asset, pawnLocation)) {
			rollback(true);
			OutError = TEXT("放不下(位置已被占用或空间不足)");
			return false;
		}

		if (HasWorldActor(source.zone, source.parent) && assetFramework) assetFramework->DestroyWorldAsset(asset);
		if (HasWorldActor(sourceDest.zone, sourceDest.container) && assetFramework) assetFramework->SpawnWorldAsset(occupant, pawnLocation);
		NotifyTransfer(assetFramework, source, dest, asset, true);
		NotifyTransfer(assetFramework, occupantSource, sourceDest, occupant, true);
		return true;
	}

} // namespace

namespace InventoryTransfer {

	bool IsSlot(EInvZone zone) {
		return zone == EInvZone::LeftShoulder || zone == EInvZone::RightShoulder ||
			zone == EInvZone::LeftHand || zone == EInvZone::RightHand || zone == EInvZone::Back;
	}

	FString SlotPath(EInvZone zone) {
		switch (zone) {
		case EInvZone::LeftShoulder: return TEXT("leftShoulder");
		case EInvZone::RightShoulder: return TEXT("rightShoulder");
		case EInvZone::LeftHand: return TEXT("left");
		case EInvZone::RightHand: return TEXT("right");
		case EInvZone::Back: return TEXT("back");
		default: return FString();
		}
	}

	Asset* FindLiveAsset(Player* player, const FString& name) {
		if (!player || name.IsEmpty()) return nullptr;
		const std::string nameUtf8 = TCHAR_TO_UTF8(*name);
		Asset* found = player->FindAssetByName(nameUtf8);
		if (found && found->GetCount() > 0) return found;
		Room* room = player->GetCurrentRoom();
		if (!room) return nullptr;
		auto it = room->GetAssets().find(nameUtf8);
		if (it != room->GetAssets().end() && it->second && it->second->GetCount() > 0) return it->second;
		for (const auto& [rootName, root] : room->GetAssets()) {
			if (!root) continue;
			Asset* descendant = root->FindDescendant(nameUtf8);
			if (descendant && descendant->GetCount() > 0) return descendant;
		}
		return nullptr;
	}

	bool ResolveSource(Player* player, const FInvSource& source, Asset*& outAsset, Asset*& outParent) {
		outAsset = nullptr;
		outParent = nullptr;
		if (!player || source.assetName.IsEmpty()) return false;
		const std::string assetName = TCHAR_TO_UTF8(*source.assetName);
		if (IsSlot(source.zone)) {
			outAsset = player->GetByPath(TCHAR_TO_UTF8(*SlotPath(source.zone)));
			return outAsset && outAsset->GetName() == assetName && outAsset->GetCount() > 0;
		}
		if (!source.parentName.IsEmpty()) {
			outParent = FindLiveAsset(player, source.parentName);
			if (!outParent || !outParent->IsContainer()) return false;
			auto it = outParent->GetContents().find(assetName);
			if (it == outParent->GetContents().end() || !it->second || it->second->GetCount() <= 0) {
				outAsset = nullptr;
				outParent = nullptr;
				return false;
			}
			outAsset = it->second;
			return true;
		}
		if (source.zone == EInvZone::Room) {
			Room* room = player->GetCurrentRoom();
			if (!room) return false;
			auto it = room->GetAssets().find(assetName);
			if (it == room->GetAssets().end() || !it->second || it->second->GetCount() <= 0) return false;
			outAsset = it->second;
			return true;
		}
		if (source.zone == EInvZone::Nearby) {
			auto it = player->GetWorldAssets().find(assetName);
			if (it == player->GetWorldAssets().end() || !it->second.asset || it->second.asset->GetCount() <= 0) return false;
			outAsset = it->second.asset;
			return true;
		}
		return false;
	}

	bool Transfer(Player* player, UForeverAssetFrameworkComponent* assetFramework, FVector pawnLocation,
		const FInvSource& inSource, const FInvDest& inDest, bool all, FString& OutError) {
		OutError.Empty();
		if (!player) return false;
		RSource source;
		source.zone = inSource.zone;
		if (!ResolveSource(player, inSource, source.asset, source.parent)) {
			OutError = TEXT("物品已不存在或已离开原位置");
			return false;
		}
		Asset* asset = source.asset;
		RDest dest;
		dest.zone = inDest.zone;
		if (!inDest.containerName.IsEmpty()) {
			dest.container = FindLiveAsset(player, inDest.containerName);
			if (!dest.container || !dest.container->IsContainer()) {
				OutError = TEXT("目标容器已不存在");
				return false;
			}
		}
		if (asset->IsFixture() && (dest.zone == EInvZone::Room || dest.zone == EInvZone::Nearby)) {
			OutError = TEXT("固定物品只能通过摆放放下");
			return false;
		}

		// 同一区域内拖拽视为无操作(同一个槽位、同一个列表/容器视图)。
		if (source.zone == dest.zone && (IsSlot(source.zone) || source.parent == dest.container)) return false;

		// 目标肩膀已有武器：互换而不是报"该位置已有物品"。
		if (IsShoulder(dest.zone) && asset->IsWeapon()) {
			Asset* occupant = player->GetByPath(TCHAR_TO_UTF8(*SlotPath(dest.zone)));
			if (occupant && occupant != asset) {
				return SwapShoulderWeapon(player, assetFramework, pawnLocation, source, dest, occupant, OutError);
			}
		}
		if (!CanPlace(player, dest, asset, OutError)) { NotifyTransfer(assetFramework, source, dest, asset, false); return false; }

		int total = asset->GetCount();
		int amount = all ? total : FMath::Min(1, total);
		if (amount <= 0) return false;
		if ((dest.zone == EInvZone::LeftHand || dest.zone == EInvZone::RightHand) && amount != 1) {
			OutError = TEXT("手里只能拿1个物品(不按Ctrl拖拽可只拿1个)");
			NotifyTransfer(assetFramework, source, dest, asset, false);
			return false;
		}

		bool sourceHasActor = HasWorldActor(source.zone, source.parent);
		bool destHasActor = HasWorldActor(dest.zone, dest.container);

		// 目标里有同type的非容器物品：合并堆叠。
		if (Asset* target = FindMergeTarget(player, assetFramework, pawnLocation, dest, asset)) {
			if (dest.container && asset->GetSize() * amount > dest.container->GetSpace()) {
				OutError = TEXT("容器空间不足");
				NotifyTransfer(assetFramework, source, dest, asset, false);
				return false;
			}
			target->SetCount(target->GetCount() + amount);
			// 合并进目标之前先发事件：整个堆叠合并时这件资产马上被销毁。
			NotifyTransfer(assetFramework, source, dest, asset, true);
			if (amount < total) {
				asset->SetCount(total - amount);
			} else {
				Player::WorldAsset ignored;
				Detach(player, source, ignored);
				if (sourceHasActor && assetFramework) assetFramework->DestroyWorldAsset(asset);
				player->DestroyAsset(asset);
			}
			return true;
		}

		Asset* moving = asset;
		bool whole = amount >= total;
		if (!whole) {
			moving = player->SplitAsset(asset, amount);
			if (!moving) { OutError = TEXT("拆分失败"); NotifyTransfer(assetFramework, source, dest, asset, false); return false; }
		}

		Player::WorldAsset nearbyEntry;
		if (whole && !Detach(player, source, nearbyEntry)) { OutError = TEXT("无法取出物品"); NotifyTransfer(assetFramework, source, dest, asset, false); return false; }

		if (!Place(player, dest, moving, pawnLocation)) {
			if (whole) {
				Reattach(player, source, nearbyEntry);
			} else {
				asset->SetCount(asset->GetCount() + amount);
				player->DestroyAsset(moving);
			}
			OutError = TEXT("放不下(位置已被占用或空间不足)");
			NotifyTransfer(assetFramework, source, dest, asset, false);
			return false;
		}

		if (whole && sourceHasActor && assetFramework) assetFramework->DestroyWorldAsset(asset);
		if (destHasActor && assetFramework) assetFramework->SpawnWorldAsset(moving, pawnLocation);
		NotifyTransfer(assetFramework, source, dest, moving, true);
		return true;
	}

}
