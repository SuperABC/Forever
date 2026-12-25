# ForeverAssetFrameworkComponent

## 职责

地上物品在场景里的实体(`AAssetElement`)：登记、按玩家距离流式生成/销毁、固定物品的选项实体管理，以及物品相关Change的执行(拾取/给予/扣除/丢下、伤害、特效、音效、销毁)。组件不持有`Asset`(Core层类型)的所有权；所有权在`Room::assets`(房间里的)或`Player::worldAssets`(室外的、扔出去的)。

## 登记和流式

- **登记表**：每件“在地上”的物品一条`FGroundEntry`(Asset*、room、名字、最后已知位置/朝向、`TWeakObjectPtr<AAssetElement>`、生成时间)。`groundEntries`数组加`entryIndexByAsset`/`assetByName`索引；`Asset*`是Core普通C++类型，不能标UPROPERTY。名字在登记时拷进entry，取消登记时不碰已可能失效的Asset。实体被引擎销毁(掉出世界等)后弱引用失效，下次进入范围按最后已知位置重新生成。
- `RegisterGroundAssets()`在场景物品都生成/恢复后调一次：遍历所有建筑的`Room::assets`和`Player::worldAssets`，只登记不生成；房间物品记`room`，室外的`room=nullptr`。读档后同样把恢复的室内外物品登记进来。登记后把`bRoomKnown=false`，下一次Tick按玩家当前房间重做一遍固定物品选项实体。
- **归属**：`SpawnWorldAsset`按“资产是不是玩家当前房间`Room::assets`里同名同一指针”判断`room`，否则算室外(`nullptr`)。所以房间里丢下/拖出来的物品归房，房间外的归`Player::worldAssets`。
- **`TickComponent`**：等`IsInitialGenerationDone()`(楼层地板碰撞已建好)且存在登记项、玩家Pawn后工作；玩家换房间或`bRoomKnown=false`时调`OnPlayerRoomChanged`。可移动物品按与玩家的**水平距离**流式：<加载距离且无实体→`SpawnElementFor`；>销毁距离、已有实体、且`now-spawnedAt>=minAssetLifetime`(2秒，Chaos物理代理安全要求)时`WriteBackToCore`实际位置/朝向再销毁Actor。加载/销毁距离来自`ASceneElement::GetRange(AAssetElement::StaticClass())`的类默认值(`AAssetElement`构造函数设4000/8000cm，即40/80m)。每帧最多`maxAssetOpsPerTick`(4，至少1)个生成+销毁操作，预算用完把`streamCursor`留在下一条，下一帧接着扫；循环按当前`groundEntries.Num()`取模，因为生成会运行物品脚本、脚本可能增删登记项。

## 固定物品、房间切换和选项

- **固定物品**(`Asset::IsFixture()`)不按距离流式。显示/阻挡由`ABuildingElement::BuildRoomFurniture`/`GatherFloorFurniture`建进房间家具的ISM/组合碰撞；没有脚本的固定物品从来没有`AAssetElement`。
- 有脚本的固定物品(`OnPlayerRoomChanged`)：玩家离开房间时销毁其实体；进入的房间里有脚本的固定物品才`SpawnElementFor`生成实体(第一次生成时补发`game_start`)，实体只有弹选项的触发盒(网格隐藏、无碰撞)。可移动物品在所有实体上重设`SetOptionsAllowed(CanShowOptions)`：室外的总能弹，房间里的只在`entry.room==optionRoom`时能弹，避免触发盒伸过墙在隔壁弹。
- `DetachFromRoom(asset, room)`：物品离开房间时由`ABuildingElement`调用(房间盒EndOverlap，或盒刚建好时`DetachAssetsOutside`发现物品已在盒外)。只处理可移动、当前确实在`room->GetAssets()`里、且室外还没有同名物品的资产；有实体先把实际位置/朝向写回Core，再把所有权从`Room::assets`转给`Player::worldAssets`，登记项`room=nullptr`，有实体则立刻允许弹选项。被推进隔壁房间也一样变成室外物品，不会转进那个房间。`GetCurrentLocation`供`DetachAssetsOutside`判断：有实体取实体位置，否则取Core地面摆位；`restOnBottom`且还没生成过的返回false(它没动过，不判断)。

## 生成和销毁

- **`SpawnElementFor(asset)`**：先`story->StartAssetScript(asset)`(脚本一般在这时`add_option`，且可能把物品捡起/弄走)，再按登记表重查；已有实体则返回。缩放：`assetPath`非空用`asset->GetMeshScale3`，空保持Cube缩放1。位置：固定物品Z加`ASSET_FIXTURE_HEIGHT_EPSILON=20cm`(地板面)；`restOnBottom`的可移动物品把原点按网格包围盒最低点抬到给定底面之上`ASSET_REST_HEIGHT_EPSILON=22cm`。用`LoadModel`取模型；非静态网格且非固定物品时用`MakeBodyTransform`算包围盒比例和中心：`restOnBottom`的布局物品把位置改成body中心，其它已有Actor摆位的物品保留`entry.location`、只取body的缩放。`SpawnActorDeferred`→`Init(asset)`→`SetOptionsAllowed`→`FinishSpawning`，让根网格/物理体按最终变换创建。登记实体和`spawnedAt`；`restOnBottom`时把抬过的实际位置写回entry和Core并清掉Core里的restOnBottom标记。
- **`SpawnWorldAsset(asset, location, rotation)`**：调用方已把资产放进Room或worldAssets；本组件确定/更新登记归属、把落点写回Core地面摆位、销毁旧实体(如有)、立即`SpawnElementFor`。丢弃、投掷和背包面板拖出来都走它。
- **`SpawnThrownAsset(asset, location, velocity, thrower)`**：先加入`Player::worldAssets`(同名已存在则整个失败，`asset`仍归调用方)，再`SpawnWorldAsset`并`Launch(velocity, thrower)`；若生成失败把worldAssets里的登记撤掉。扔出去以后不会自动消失。
- **`DestroyWorldAsset(asset)`**：物品离开地面(被捡走/销毁)时销毁Actor并移除登记，不delete Asset本身。**任何会delete一件在地上Asset的地方都要先调它**，否则登记表会留悬空指针。`DestroyWorldAsset`没有实体时只移除登记。
- **`SyncWorldAssetsToCore()`**：存档前把所有有实体的物品(室内室外)位置/朝向写回Core；没有实体的保留上一次写回的位置。
- **`WarmUpAssets()`**：加载界面“预热物品”阶段在`RegisterGroundAssets`之后调用。收集已启用物品mod的注册网格(`Asset::CollectRegisteredMeshes`)、房间里和室外的现有物品、房间家具和固定物品的模型；静态网格走`UModAssetSubsystem`/`BuildFramework::ResolveAsset`进缓存并保留在`warmedMeshes`，骨骼网格/Actor加载并量一次包围盒；编辑器里等网格编译；每种物品网格(含Cube占位)用`AAssetElement::SpawnWarmup`在z=500000cm临时生成再同帧销毁，把组件注册/物理体创建开销摊到加载界面。
- **`CollectNearby(center, radiusCm, out)`**：背包“附近”列表用。以`ECC_PhysicsBody`的球形重叠查引擎物理宽相位，只收当前有实体且归`Player::worldAssets`的资产(房间里的不收)，用实体实时位置按距离从近到远排序；去重。
- **`FindElementByName(name)`**：只找当前有实体的物品；`ResolvePosition`找不到实体时退回`groundEntries`的最后已知位置。

## 脚本驱动的Change

- **pick_asset**：目标名取`asset`表达式，缺省取脚本变量`name`；`DetachGroundAsset`只在`Player::worldAssets`和所有`Room::assets`里找，固定物品返回空(拿不走也销毁不了)。没找到只打Warning、不产生事件。摘到后`Player::StoreAsset`：成功则`DestroyWorldAsset`、发`get_asset(success)`；并入已有堆叠(`Merged`)则再`QueueDelete(asset)`延迟delete(执行脚本可能正是它本身)；失败则`ReattachGroundAsset`放回原容器并发`get_asset(fail)`。
- **grant_asset**：按`asset_type`(表达式)创建`Asset`，数量默认1(<=0取1)；若指定`slot`，只`Player::AddByPath`，成功则`StartAssetScript`+成功事件，失败事件后立即`DestroyAsset`，不自动改放其它位置；未指定则`StoreAsset`，`Merged`发成功并`QueueDelete`，其它成功`StartAssetScript`+成功，失败销毁并通知。
- **deduct_asset**：`player->DeductOwned(type, amount, taken)`；成功时先对每个已取出的资产发`lose_asset`，数量已置0但对象仍活到帧末，由`FlushPendingDestroy`里的`TakeZeroAssets`统一destroy，避免事件回调返回后调用方还拿着已删除指针。
- **drop_asset**：`TakeOwned`后把每件放到玩家面前(前方100cm、右侧按件数居中错开50cm)：玩家有当前房间就`room->AddAsset`，否则`player->AddWorldAsset`；再`SpawnWorldAsset`并逐件发`lose_asset(success)`。
- **single_damage**：目标市民按名字查；没有活动`ACitizenElement`就跳过；伤害表达式的值>0才调`FForeverDamage::DamageCitizen`。**area_damage**用`ResolvePosition`求中心，按半径/伤害/遮挡/威力调`FForeverDamage::DamageArea`，再通知窗口组件打碎范围内窗、通知`ForeverSplashFrameworkComponent`爆炸入水效果。
- **satisfy_service**：目标为空取玩家当前操控的市民，否则按名字查；`Society::SatisfyService(citizen, category, count)`，无可用服务只Warning。
- **spawn_effect**：`effect`为空直接返回(没有默认特效)；位置取`position`表达式，否则取`asset`字段(缺省脚本所属资产)的实体位置或最后已知地面位置；`normal`可选(默认Up)、`scale`默认1(<=0取1)；经`AForeverExplosionEffect::Spawn`生成，并把生成Actor登记给执行Change的脚本(`RegisterActorOwner`)。
- **sound_effect**：`sound`经表达式求值，包路径用`UForeverVoiceSubsystem::ToObjectPath`补对象名，再`LoadObject<USoundBase>`；位置规则同上；`volume`取max(0)、`pitch`非正时取1；`UGameplayStatics::PlaySoundAtLocation`。没有sound、没有位置或加载失败只打Warning。
- **destroy_asset**：目标名同上；把名字去重加入`pendingDestroy`，若当前有实体会先`SetActorHiddenInGame(true)`+关碰撞，真正销毁延迟到`AForeverFrameworkActor::Tick`里的`FlushPendingDestroy`(在`FireExpiredTimers`之后、本帧无脚本执行时)。Flush先处理`TakeZeroAssets`和`pendingDelete`，再按名字重新`DetachGroundAsset`→`DestroyWorldAsset`→`Player::DestroyAsset`；固定物品在`DetachGroundAsset`里返回空，打Warning跳过。延迟原因：同一里程碑后面的Change还要用这件资产的脚本(`context.self`)。

## 依赖关系

- 依赖：`Element/AssetElement.h`、`Framework/ForeverBuildingFrameworkComponent.h`、`ForeverStoryFrameworkComponent`(补发`game_start`/资产事件)、`Player/ForeverDamage`/`ForeverExplosionEffect`/`ForeverVoiceSubsystem`/`ForeverWindowFrameworkComponent`/`ForeverSplashFrameworkComponent`、Core `player/{player,asset}.h`、`map/{map,room,building}.h`、`story/{change,expression,script}.h`、`Framework/CoreGuard.h`、`Kismet/GameplayStatics.h`、`Sound/SoundBase.h`。
- 被谁依赖：`AForeverFrameworkActor`(`ApplyChange`转发资产/伤害/特效/音效Change、Tick里`FlushPendingDestroy`、生成/预热/存档流程)、`ABuildingElement`(房间盒判断后调`DetachFromRoom`、调`GetCurrentLocation`)、`UI/InventoryWidget`(Pick/Drop交互)和背包/投掷相关代码(`CollectNearby`、`SpawnThrownAsset`)。
