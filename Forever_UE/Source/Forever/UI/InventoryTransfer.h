#pragma once

#include "CoreMinimal.h"

class Asset;
class Player;
class UForeverAssetFrameworkComponent;

// 背包的六类区域(肩/手/后背按槽位拆开，容器列表/房间列表/附近列表各算一个)。
enum class EInvZone : uint8 {
	LeftShoulder,
	RightShoulder,
	LeftHand,
	RightHand,
	Back,
	Container, // 容器列表：显示选中容器的内容
	Room,      // 房间列表：当前房间(parent==nullptr)或房间里进入的子容器
	Nearby,    // 附近列表：Player::worldAssets(parent==nullptr)或其中进入的子容器
};

// 拖拽的源：asset当前所在的位置。这里只存资产名，不能长期保存Asset*(可能被脚本销毁)。
// parentName是它所在的容器——槽位、房间根、附近根为空，容器列表必填，房间/附近进入了子容器时为该子容器。
struct FInvSource {
	EInvZone zone = EInvZone::Container;
	FString assetName;
	FString parentName;
};

// 拖拽的目标：containerName只对Container(必填)和Room/Nearby(进入了子容器时填，否则放根)有意义。
struct FInvDest {
	EInvZone zone = EInvZone::Container;
	FString containerName;
};

namespace InventoryTransfer {

	// "附近"列表的范围：玩家周围10米(Unreal单位是厘米)。面板列表和合并目标都用它。
	constexpr float NearbyRadiusCm = 1000.f;

	// 槽位区域对应的Player路径("left"等)，非槽位区域返回空。
	FString SlotPath(EInvZone zone);
	bool IsSlot(EInvZone zone);

	// 按名字找当前活着的资产：玩家身上/背包/容器、worldAssets、当前房间根及房间内子容器。
	// 找不到或数量<=0返回nullptr。只供立即使用，不能把返回值长期存进控件或拖拽状态。
	Asset* FindLiveAsset(Player* player, const FString& name);

	// 按名字和原位置重新解析拖拽源；物品已消失、数量<=0或不在原位置/原容器时返回false。
	bool ResolveSource(Player* player, const FInvSource& source, Asset*& outAsset, Asset*& outParent);

	// 松手后才调用：重新校验源与目标规则，通过后再真正移动(带回滚)；固定物品(Fixture)拒绝移动。返回true=已移动；
	// false且OutError为空=无操作(同区域拖拽)，OutError非空=规则不允许/放不下的原因。
	// all=true移动整个堆叠，false只移1个(堆叠>1时拆出一个新实例)；目标里有同type的非容器、
	// 非固定物品时合并进去。
	bool Transfer(Player* player, UForeverAssetFrameworkComponent* assetFramework, FVector pawnLocation,
		const FInvSource& source, const FInvDest& dest, bool all, FString& OutError);

}
