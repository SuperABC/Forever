# InventoryTransfer

背包拖拽的搬运逻辑（不含控件）。`InventoryTransfer::Transfer(player, assetFramework, pawnLocation, source, dest, all, error)` 只在松手之后调用；拖拽过程中不校验，也不修改 Core 状态。

## 区域和寻址

`EInvZone` 分肩、手、后背、容器列表、房间列表、附近列表。`FInvSource`/`FInvDest` 只保存区域和资产名/容器名，不保存 `Asset*`。源在松手时按名字和原位置重新解析（槽位、容器内容、当前房间根或其中的子容器、`worldAssets`）；已消失、数量为 0 或已离开原位置就失败。目标容器也重新解析，必须仍是活着的容器。进入子容器后，`parentName`/`containerName` 记录该容器。

## 目标规则

- 肩：只能放武器，且只能有一个。槽位已有另一件武器时两件互换，见下；已有非武器则拒绝。
- 手：`mobility == Object` 或 `Fixture`，且只能放 1 件；已有物品则拒绝。`AssetMod::twoHanded`的物品还要左右手都空，
  放入时两个手槽写同一个Asset指针；从任一手槽拿走会一起清空两槽。
- 后背：`mobility == Object` 且有 `GetBackpack()`，只能放 1 件；已有物品则拒绝。
- 容器：目标仍是活容器；不能把容器放进它自己或它的后代（防环）；容量由 `AddContent`（或合并时的剩余空间检查）决定。
- 房间：放当前房间根，或进入的房间子容器；不在房间且目标是根时拒绝。
- 附近：放 `Player::worldAssets` 根，或进入的子容器。
- 槽位目标已被占用时拒绝。Fixture**不能作为 Room/Nearby 的目标**（给“只能摆放”留口），和旧固定物不同，
  它可以收进容器、在背包/手之间拖、也可以从房间根拖回手（E的独立拿回另见`Forever/Player/ForeverPlacementComponent.md`）。
- 同区域拖到同一位置是无操作，返回 false 且 `OutError` 为空。

## 数量、合并和回滚

`all=true` 移动整个堆叠，否则只移 1 个。堆叠大于 1 且只移 1 个时用 `Player::SplitAsset` 拆出一个新实例，名称由资产 mod 保证唯一。手只收数量为 1 的物品，在移动前单独检查。

目标里已有同 type、非容器、非固定、**可堆叠**的物品时合并到该堆叠：数量累加到目标；移整个堆叠时源实例被销毁，移部分时只减源堆叠的数量。`AssetMod::stackable=false` 的类型(带单件弹匣/使用状态的武器等)不合并、不能拆堆叠(count固定为1)。"附近"的合并目标用面板同一个 `CollectNearby(玩家位置, 1000cm)`，不会并到10米外。容器内合并会先检查 `asset->GetSize() * amount` 是否超过容器剩余空间。可堆叠物品合并和拆堆叠不搬运或核验单件实例状态(脚本变量等)。

不合并时先拆分（如有），再从源位置摘下并放入目标；整个移动放不进去就放回源位置，拆分件放不进去就把数量加回源堆叠并销毁拆分件。成功后按源/目标是否在房间根或附近根维护世界 Actor：离开根时 `DestroyWorldAsset`，放进根时 `SpawnWorldAsset`（位置取玩家位置）；子容器里的物品没有独立 Actor。

## 肩膀武器互换

把武器拖到已有武器的肩膀上（包括左右肩之间互拖）时走 `SwapShoulderWeapon`：两件武器的 `count` 都必须为 1；先摘下新武器和肩上武器，再按普通目标规则校验肩上武器能放到新武器原来的位置（槽位、容器、房间根/子容器或附近根），两件各自放好。任一步失败整体回滚，返回失败原因。成功后同样维护世界 Actor，并为两次移动分别发送资产事件。

## `get_asset`/`lose_asset` 事件

`Transfer` 从地面区（`Room`/`Nearby` 根或子容器）移到身上区（肩/手/背/容器）时发 `get_asset`，规则失败也发 `fail`；从身上区移到地面区成功时发 `lose_asset`，同一类区域之间不发。事件发给资产自己的脚本（`sender` 传空）；容器会连同里面的物品逐个发事件。`NotifyAssetEvent` 先把整棵树摊平成快照再发，事件处理可以改动容器。
