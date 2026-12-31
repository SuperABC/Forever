# AssetElement.h / AssetElement.cpp

## 职责
`AAssetElement`：物品/资产在世界里的可视化与物理表示，父类`ASceneElement`。由`UForeverAssetFrameworkComponent::SpawnElementFor()`延后生成：`SpawnActorDeferred`之后在`FinishSpawning`前调用`Init(asset)`；也可由`DestroyWorldAsset`销毁实体，或由流式逻辑在玩家走远后销毁/走近再生成。**不持有`Asset`所有权**：`asset`是非owning裸指针，所有权在`Room::assets`或`Player::worldAssets`，`EndPlay`时清空。所有Fixture也由这个Actor自己显示和碰撞，不再由建筑家具ISM代画。

## 关键设计
- **模型**：`Init`用`LoadModel(assetPath, animPath)`取`FModAsset`(静态网格/骨骼网格/Actor)；`assetPath`为空=默认`/Game/Asset/Core/Common/Mesh/Cube`占位；路径非空但`UModAssetSubsystem::Load`失败时回退引擎球体`/Engine/BasicShapes/Sphere`，保证返回有效模型。投掷预览也调用`LoadModel`，和掉落物用同一模型。缩放不在`Init`里设：由生成方经`SpawnActorDeferred`的Transform传入，物理体在`FinishSpawning`时按最终缩放创建。
- **骨骼网格和Actor的物品**：`SetupModel`把根网格换成看不见、不投影的Cube(大小=模型包围盒×缩放，只管物理、碰撞和捡起)，看得见的模型由`ModProp::Place`建好、`ModProp::MakeVisualOnly`或关碰撞、`AttachToComponent(mesh, KeepWorldTransform)`挂到Cube上跟着动；`EndPlay`调`visual.Destroy()`。这种物品的Actor原点在包围盒中心而非模型原点：生成方用`MakeBodyTransform`按`GetLocalBounds`算Cube缩放/中心；房间布局第一次摆放时生成方把位置从模型原点换算到Actor原点，写回Core后以后存的都是Actor原点。
- **物理**：普通物品根网格`Movable`、`PhysicsActor`碰撞预设、`SetSimulatePhysics(true)`、开重力；`SetGenerateOverlapEvents(true)`(被推出房间时靠房间盒EndOverlap转室外)。`SetAngularDamping(3)`防止球体落地后无限滚，不加线性阻尼以免投掷弧线偏离预览。玩家角色可直接推动。
- **`Launch(velocity, thrower)`**：给物理体初速度；`thrower`非空时`IgnoreActorWhenMoving`，避免起点在投掷者胶囊里被顶开；开CCD防止小而快的物品穿过薄墙/地面；同时打开`NotifyRigidBodyCollision`并登记`OnComponentHit`，把`bThrownArmed`置真。`OnThrownHit`第一次触发时解除武装(解绑回调、关碰撞通知、清标志)，再调用`UForeverWindowFrameworkComponent::BreakWindowAt(OtherComp, Hit.ImpactPoint, -NormalImpulse)`：一碰到窗就打碎，不看速度；打到其它组件时`BreakWindowAt`不做任何事。**一次投掷只在第一次物理接触时检查窗**，之后落地/被推动再轻碰不再碎窗。
- **Fixture**(`Asset::IsFixture()`，有`AssetMod`、`mobility=Fixture`)：`SetupFixture`加载同一个模型，关物理/重力。静态网格用网格资产自己的碰撞；骨骼网格/Actor蓝图保留它们自己指定组件的碰撞，不再由根Cube兜底。非静态模型的隐藏Cube只用于包围盒/放置位姿：调用`SetupModel(false)`时不再关闭模型自身碰撞，但把Cube自己设为无碰撞。它按普通地面物品的距离流式生成/销毁，不再由`ABuildingElement`的家具ISM/组合碰撞体画。
- **流式**：所有地面物品(含Fixture)的实体由`UForeverAssetFrameworkComponent`按玩家水平距离生成/销毁；距离是`AAssetElement`构造函数写的`loadDistance=4000`、`unloadDistance=8000`cm(40/80m，来自`ASceneElement`字段)。
- **选项触发盒**：只在`asset->GetScript()`非空时由`Init`里的`BuildProximityBox`建一次，`proximityBox`是`UBoxComponent`：
  - 普通物品：`SetBoxExtent(FVector(120,120,80)/ActorScale)`，即世界**半尺寸**120×120×80cm(全尺寸240×240×160cm)；Actor原点为中心。
  - Fixture：取`UModAssetSubsystem::GetLocalBounds`的包围盒，半尺寸=`bounds.Extent + FVector(80,80,20)/scale`(水平各外扩80cm、上下各20cm，按Actor缩放反算)，相对位置=`bounds.Center`；触发盒Movable以挂到Movable根网格上。
  - 碰撞Profile `Trigger`，先忽略所有通道，只对`ECC_Pawn`重叠。`BeginPlay`里`UpdateOverlaps()`一次，玩家已经在盒内时也能立刻弹选项。
- `OnOverlapBegin/End`只认玩家当前操控的`AForeverCharacter`(人物)，开车经过不算；用`bPlayerInBox`和`bOptionsAllowed`控制显示。`ShowOptions`通过玩家控制器的`MeetOptionWidget`先`RemoveName(assetNameOnly)`再逐个`AddOption(frameworkActor, cachedOptions[idx], assetNameOnly, idx)`；`HideOptions`调`RemoveName`。`RefreshOptions`在脚本增删选项后重新烘焙`cachedOptions`并调`SyncOptionsForPlayer()`；后者按当前玩家Pawn重新查`proximityBox->IsOverlappingActor`更新`bPlayerInBox`，在盒里且允许时立即重弹、否则收起(换人/上下车后也由PlayerController::OnPossess遍历调用，2026-12-27)。`SetOptionsAllowed(false)`在玩家仍在盒里时立刻收起，之后进盒不弹。`EndPlay`时若玩家还在盒里主动`HideOptions`(引擎不保证补发End)，再`visual.Destroy()`并清空`asset`。
- **Overlap回调不读`asset`**：只用`assetNameOnly`和`cachedOptions`快照；`RefreshOptions`/`SetOptionsAllowed`由物品组件在脚本变化或换房间时调用。`asset`指针只在`Init`/`BuildProximityBox`/`BakeOptions`/`RefreshOptions`等游戏线程正常路径里使用。

## 依赖关系
- 依赖：`Element/SceneElement.h`(父类)、`Element/ModProp.h`与`Element/ModAssetSubsystem.h`(模型/可视模型)、`Player/ForeverWindowFrameworkComponent`(打碎窗)、`Player/ForeverPlayerController`、`Player/ForeverCharacter`、`UI/MeetOptionWidget`、`AForeverFrameworkActor`、Core `player/asset.h`(Asset/AssetGround)、`UGameplayStatics`、`UBoxComponent`/`UStaticMeshComponent`。
- 被谁依赖：`UForeverAssetFrameworkComponent`(生成、预热、销毁、Launch、选项实体管理)、`UForeverThrowableComponent`(投掷预览用`LoadModel`)、`ABuildingElement`(房间盒把离开房间的物品转交`UForeverAssetFrameworkComponent`)。
