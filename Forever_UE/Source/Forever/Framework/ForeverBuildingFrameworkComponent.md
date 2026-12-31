# ForeverBuildingFrameworkComponent.h / .cpp

## 职责

`UForeverBuildingFrameworkComponent`不给每栋楼保存渲染状态。`GenerateBuildings(Map*)`遍历`map->GetBuildings()`，给每栋楼各`SpawnActor<ABuildingElement>()`并`Init(building, this)`；楼体的LOD状态、组件、碰撞盒和电梯表现都在`ABuildingElement`(见`Source/Forever/Element/BuildingElement.md`)自己的`Tick`里。独立建筑和园区内部建筑一视同仁，不按`GetParentZone()`分流。

组件保留的是全城共用的部分：

- 默认资产和软路径缓存：`cubeMesh`、默认楼梯/坡道/轿厢网格、默认墙/地/顶材质，以及`ResolveMaterial`/`ResolveSurface`/`ResolveMesh`/`ResolveAsset`的缓存。同一软路径只`LoadObject`一次；Element通过组件的公开方法拿。
- 全城共享的每帧LOD操作预算(`TryConsumeLodOpBudget`)和单独的外壳预算(`TryConsumeShellBudget`)。
- 全城合并的外壳/窗/露天家具ISM池、按距离开关投影、按建筑生成组合碰撞体(`BuildShellCollision`)。
- 预热(`PrewarmMeshes`、`WarmUpDecorations`)和“等近处LOD建完再解冻”的冻结协调。

构造函数用`ConstructorHelpers`加载少量固定资产：`PureColor`、`Building/Material/White`、`Common/Mesh/Cube`。默认楼梯/坡道/轿厢网格不在构造函数里加载，第一次用到才`LoadObject`，避免编辑器启动时把可重导的网格钉成常驻对象。

## 两级LOD

- **Far = 外壳**：整栋楼的墙、地板、天花板(包括楼梯/坡道/电梯井道的墙和一楼空隙条带)。世界里没有“整栋一个灰box”的远景替身；Far的墙/地板/天花板就是真实结构，只是没有室内细节。外壳还包括常驻的露天房间静态网格家具、室外静态装饰和窗，它们走同一套外壳ISM池(见下面“外壳”)。外壳在世界生成完后每栋`BuildShell`一次建完，之后不再随LOD增删。
- **Near = 外壳 + 室内细节**：楼梯/坡道3D网格、每层房间的进出检测盒、自定义装饰模型、室内家具/固定物品/房间灯、电梯轿厢和门口触发盒、整栋楼的进出检测盒。门不在建筑LOD里，由`ForeverDoorFrameworkComponent`独立流式加载；门洞始终在墙里。
- **切换距离与迟滞**：`lodNearEnterDistance`(默认8地图单位)是远→近阈值，`lodFarExitDistance`(默认16)是近→远阈值；两者都是`EditDefaultsOnly`。距离由`ABuildingElement::GetLodDistance`算：到旋转后楼体(body)最近边界的水平距离(在楼体轮廓内为0)，再加上玩家在建筑高度范围(最低层底～最高层顶)以外的高度差×`kLodHeightWeight`(5)。高度差为0(人在楼里或同一高度)时就是到楼体边界的距离；飞得很高时脚下的楼不会无谓进Near。
- **家具碰撞是独立的更近距离**：`furnitureCollisionEnterDistance`/`ExitDistance`(默认4/8地图单位)。室内家具的可见性随Near外壳一起，但只有在家具碰撞距离内才建每层的组合碰撞体；在Near状态下进出该距离只排家具碰撞的增删(`EnqueueFurnitureCollision`)，不改`currentLod`。凸包/三角网等放不进组合体的网格由家具自己的ISM带碰撞；细节见`BuildingElement.md`和`FurnitureCollision.md`。
- 家具碰撞距离判定也用`GetLodDistance`；如果远→近时已经在家具碰撞距离内，`EnqueueNearBuild`会顺带排家具碰撞，避免先Near再下一帧才切。
- **0层且没有自定义模型的建筑不生成Element**；0层但有自定义模型的仍生成Element，它没有外壳和进出检测盒，只在Near中加载装饰。0层Element见`BuildingElement.md`。

## 外壳：全城合并的ISM

- `ABuildingElement::AddCubeInstance`/`AddBoxInstance`不建自己的组件，只调`QueueShellCube`/`QueueShellBox`，把世界变换、`FShellFrame`(建筑朝向cos/sin、楼体原点世界坐标，共5个float)、材质(或六面材质`FBoxMaterialKey`)排进对应`FShellPool`。池的key是`(格子X,格子Y,材质/六面材质)`；格子=`ShellCellOf(building center)`，边长`shellCellSize`(默认64地图单位，<=0表示全城一个格子)。Cube池、Box池、Prop池(`QueueShellProp`，key=格子+meshPath)分开。
- 六面材质只有朝向不同(如东墙和西墙)时归为同一组：`QueueShellBox`在4种90°转法中取排序最靠前的当组名，实例跟着转；奇数次旋转交换X/Y缩放。六面同材质时折叠为单材质Cube。`FBoxMaterialKey`的6个槽按`SURFACE_SIDE`顺序(西、东、北、南、上、下)，贴图按世界坐标/建筑朝向铺，转网格不改变花纹。
- `QueueShellCube`/`QueueShellBox`把调用方传入的`FShellFrame`写进实例的自定义数据[0..4]：建筑旋转的cos、sin，和楼体角点的世界坐标xyz。`ShellFrame`的原点取`ComputeWorldPosition(0,0)`、Z=`BUILDING_HEIGHT_EPSILON+GetGroundZ()*1000`，所以贴图从楼角和地坪起连续。`QueueShellProp`没有frame参数，它的池写5个0再追加2个float：房间灯亮度初值0和`UForeverRoomLightFrameworkComponent::WindowSeed(lightRoom)`；窗玻璃材质按索引5/6读。
- `GenerateBuildings`对每个有楼层的建筑调`RegisterShellBuilding()`；每栋`BuildShell`完成后`NotifyShellBuilt()`。当已建数达到登记数，`FlushShellInstances()`对每个池一次建ISM、`AddInstances`并整批写入`PerInstanceSMCustomData`，之后不再增删。提交后记录窗(给`UForeverWindowFrameworkComponent::RegisterWindow`)和房间窗材质(给`UForeverRoomLightFrameworkComponent::AddWindow`)，再建碰撞。`bShellFlushed`后不再接受提交。
- 投影：外壳ISM创建时先`SetCastShadow(false)`。`TickComponent`每帧推进`shellShadowTimer`，满0.25秒调`UpdateShellShadows()`：以玩家Pawn的水平位置到池格子矩形的距离，开关该池的投影；进`shellShadowDistance`(默认64地图单位)开，出则关，`shellCellSize<=0`时总是开。这个距离独立于近处LOD阈值。
- 整组件距离剔除`shellCullDistance`(默认0=不剔除)在有正数时通过`SetCullDistance(值×1000)`设到外壳ISM；引擎的图元最大绘制距离对Nanite无效，所以用非0值需要Cube/Box关Nanite；提交时若发现Cube仍开Nanite会打Warning。默认保持0。
- 外壳ISM只画不碰(`NoCollision`)，碰撞在提交时由`BuildShellCollision`按每栋建筑生成`UCompoundCollisionComponent`组合体，挂在各`ABuildingElement`的根组件上：墙/楼板一组`BlockAll`；露天摆件一组`FurnitureCollision::ApplyBlockingResponse`；窗单独一组，同样家具响应并额外挡`ECC_WorldDynamic`，每个形状带“这栋楼的第几扇窗”的编号，供打碎时只删对应形状。`UCompoundCollisionComponent::BuildPacked`负责形状数/分层/打包；细节见`Element/CompoundCollisionComponent.md`。`Classify`判断为`Fallback`(有凸包/三角网等，不能放进组合体)的网格保留ISM自己的碰撞：Cube/Box设`BlockAll`，露天摆件/窗用`FurnitureCollision::Apply`；`None`没有碰撞。提交日志`Building shell merged: ...`、`Building shell collision: ...`。

## 预算与Tick

- `TickComponent`每帧`frameShellBudgetRemaining=maxShellOpsPerTick`(8)，并推进外壳阴影计时、生成后/开局后的帧计数、必要时解冻。`TryConsumeLodOpBudget()`按`GFrameCounter`重置，不依赖组件和Element的Tick顺序：这一帧第一条一定给，之后累计时间超过`lodOpBudgetMs`(2ms)就不再给；全局冻结时用`lodOpBudgetFrozenMs`(8ms)；每帧最多`maxLodOpsPerTick`(16)条。`TryConsumeShellBudget`只看每个`TickComponent`重置的计数。
- 开局全城外壳走独立的外壳预算；所有Near操作(含装饰/家具/电梯)走LOD预算。`BuildShell`也计入`transitionPending`和`pendingLodTransitionCount`，所以外壳在冻结期间必须全部排空才会解冻。外壳建完后Near操作才在game_start后按玩家距离开始排，避免围着过渡Pawn建一圈Near细节。
- `pendingLodTransitionCount`由`NotifyLodTransitionStarted/Finished`维护。Element在排一串切换时加1，最后的操作(外壳`BuildShell`完成、`FinishNear`、`DeleteNearRest`或`FinishTransition`)结束后减1；取消未完成的Near构建转拆除时不新增计数，仍由拆除最后一条结束已有的那次。
- `IsShellSettled()`=`world generation done`之后`postGenerationFrames>2`、没有LOD冻结、没有待处理转场。`IsLodSettled()`=`IsShellSettled()`且game_start后`postGameStartFrames>2`。`AForeverFrameworkActor`在“加载场景外壳”阶段等`IsShellSettled`，黑屏渐隐等`IsLodSettled`。

## 冻结世界直到近处LOD稳定

`RequestFreezeUntilLodSettled()`设`bFrozenForLod=true`并向`UForeverTimeDilationSubsystem`登记`FForeverTimeReason::LodFreeze`暂停请求，使全局时间倍率归零；`TickComponent`检查到世界生成完过2帧、若已game_start再过2帧、且`pendingLodTransitionCount<=0`时撤销该暂停请求。要求开局帧门槛是因为Element的Tick可能排在本组件Tick之后，同样的帧里刚排队还不宜立刻判定“稳定”。世界冻结期间组件/Element的Tick仍按正常帧率调用，只是DeltaTime缩放为0，LOD队列处理不读DeltaTime，所以仍能排空。占用/切换控制权、开局和读档后的黑屏流程会调用该请求；修改这些流程时保持“先等队列排空再解冻”。

## 预热

- `PrewarmMeshes()`：世界生成完后第一次`TickComponent`调用一次。收集`/Game/Asset/Core/Building/Mesh/Box`和所有建筑楼层spec/电梯spec里的楼梯、坡道、轿厢网格路径，经`ResolveMesh`载入(进`UModAssetSubsystem`缓存)；编辑器里用`FStaticMeshCompilingManager::FinishCompilation`等编译完。
- `WarmUpDecorations()`：加载界面“预热建筑”阶段调用(`AForeverFrameworkActor::RunGenerationStep`在“构建载具”之后、“预热物品”之前)。遍历全城建筑的`Building::GetDecorations()`，`ResolveAsset`载入；静态网格去重收集，Actor用`UModAssetSubsystem::GetLocalBounds`构造/量一次包围盒；编辑器里等编译完；每种静态网格在高空(z=500000cm)临时注册一个`StaticMeshComponent`再同帧销毁，把模型自带碰撞体的创建开销也摊到加载界面。骨骼网格加载完即可，不做临时注册。只覆盖建筑的自定义模型，不覆盖Zone的装饰。
- 楼梯/坡道/轿厢/墙等网格的预热是`PrewarmMeshes`，和自定义模型预热分开。

## EndPlay

`EndPlay`只把`map=nullptr`并调Super。组件的`TickComponent`只重置预算、推进阴影和冻结状态，不通过`map`读Core；真正持有`Building*`的是各`ABuildingElement`，它们在自身`EndPlay`里清空`building`并注销装饰Actor。不要依赖不同Actor的`EndPlay`顺序。

## 依赖关系

- 依赖：`Element/BuildingElement.h`、`Element/ModProp.h`、`Element/FurnitureCollision.h`、`Element/CompoundCollisionComponent.h`、`Framework/ForeverRoomLightFrameworkComponent.h`、`Framework/ForeverWindowFrameworkComponent.h`、`map/map.h`、`map/building.h`、`Engine/StaticMesh.h`、`Components/InstancedStaticMeshComponent.h`、`Materials/MaterialInstanceDynamic.h`、`UObject/ConstructorHelpers.h`、`Kismet/GameplayStatics.h`、`Framework/ForeverTimeDilationSubsystem.h`；编辑器下还包含`StaticMeshCompiler.h`/`StaticMeshResources.h`。
- 被谁依赖：`AForeverFrameworkActor`(生成建筑、调预热、请求冻结)、`ABuildingElement`(通过组件公开的资产/配置/预算方法反向调用)、`ForeverStoryFrameworkComponent`(控制权切换时请求冻结)。
