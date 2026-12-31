# ForeverVegetationFrameworkComponent

## 职责

全图植被的统一渲染。Core的`Map::GetVegetation()`保存已经展开好的每棵树(见`Source/Core/map/vegetation.md`)，所有静态网格的树和灌木在这里变成`UInstancedStaticMeshComponent`实例；非静态网格的树交给`ForeverPropFrameworkComponent`按相机距离生成。组件也累加风相位、更新风参数，并按相机距离开关树格子的投影。

## 关键设计

- **加载和批量添加**：`GenerateVegetation(map)`先对`GetTreeAssets()`逐个调用`UModAssetSubsystem::Load`(失败打Warning，那种树全部跳过)，再把树按组件分组：灌木每个网格一个ISM，树按网格×空间格子分ISM。每个ISM用一次`AddInstances`批量添加初始实例，再写逐实例数据并`MarkRenderStateDirty()`。之后`AddTree`/`RemoveTree`只增删实例；`AddTree`遇到未加载过的资产会现场再加载一次。
- **树的种类和距离**：非静态网格的树通过`AddPropTree`交给`ForeverPropFrameworkComponent`，`RemoveTree`按`propTrees`里的id删除；它们没有统一风摆、按格投影和树级剔除。静态网格树在初始时按用的网格高度(包围盒高度×2，不含实例缩放)分档，不按mesh路径判断mod类型：
  - 矮于`shrubHeight`(默认300cm)的算灌木：剔除距离=`max(shrubCullDistanceMin=12000, 高度×shrubCullDistancePerHeight=160)`，再受`cullDistanceEnd=60000`限制；`NoCollision`、不影响导航、不进距离场、超过`shrubWpoDisableDistance=4000`不算WPO；矮于`noShadowHeight=100`的关投影。这些都是`EditDefaultsOnly`。
  - 不矮于`shrubHeight`的算树：`treeCullDistance`(默认0=不剔除；Nanite负责远处减面)、`treeWpoDisableDistance`(默认8000cm=80m；之外不算风摆WPO，也不再每帧作废其覆盖的虚拟阴影页)。
- **树按格子合并和投影**：树ISM的key是`网格路径|格子X,格子Y`，格子边长`treeCellSize`(默认25600cm=256m)，位置取树的XY。建出来时先关投影；`UpdateTreeShadows`按相机到格子矩形的**水平距离**开关：进`treeShadowDistance`(30000)开，出`treeShadowExitDistance`(35000)关，中间保持。开关用`SetCastShadow`，每次跨阈值只影响该格子的ISM。内部计时`treeShadowUpdateInterval`(0.25秒)，由`AForeverFrameworkActor::Tick`每帧调；相机取`PlayerCameraManager`，取不到退用Pawn。
- **树的阴影 LOD 代理**：静态网格树的原始`UStaticMesh`可以自带3级 LOD：LOD0 高模用于主画面，LOD1 中模(原树约15%面数，使用原材质，保留 WPO)用于近处投影，LOD2 粗模(从真实枝叶减面到约400～870面；每个叶片三角形以自身中心放大2.4倍，补足远处叶影密度)用于远处投影。`GetNumLODs()>=3`即启用，不靠资产名字查找别的网格；当前15种内置树(主工程10种、Sample 5种)都带这三级。中模投影的逐实例`RootZ`照旧写入；粗模代理组件把材质覆盖成无 WPO 的`DefaultMaterial`。
- 启用时，高模 ISM 仍画主画面但关闭投影；初始树按`treeShadowProxyCellSize`=80m网格分组，每个树种类×格子建一个隐藏的代理 ISM(同一`UStaticMesh`，`SetForceDisableNanite(true)`)，只在阴影通道绘制(`SetHiddenInGame`/`SetCastHiddenShadow`，主通道不画)，不参与碰撞、导航、Lumen、距离场。`UpdateTreeShadows`在相机到格子矩形≤`treeShadowProxyEnterDistance`(0m，即进入格子内)时把代理切到LOD1中模并恢复原材质(WPO)，已开中模的保持到 >`treeShadowProxyExitDistance`(40m)才切到LOD2粗模并把组件材质覆盖成无WPO的`DefaultMaterial`，0～40m为回差带。少于3级LOD的树继续走原来的高模按格投影；运行时`AddTree`新增的树也走高模投影，`RemoveTree`不维护初始树的代理实例。
- **id和实例下标**：ISM设`SetRemoveSwap()`，删除实例时最后一个实例会挪到被删位置。`treeSlots`(treeId→组件+下标)和`instanceTreeIds`(每个ISM的下标→treeId)在`RemoveTree`里一起修正。初始树沿用Core的`TreeInstance::id`，运行时新增id从当前最大值往后分配。`RegisterInstance`登记初始/新增实例。
- **Transform**：位置=地图element坐标×1000，Z=`Map::SampleHeight`(含细化高度)×1000；朝向`FRotator(0,yaw°,0)`；缩放直接用Core算好的最终scale(随机已在Core叠加，`AddTree`的scale也不再叠加)。
- **逐实例数据**：每个ISM设`NumCustomDataFloats=1`，索引0写树根的世界Z(cm)。`M_Foliage`和`M_Tree`都用`PerInstanceCustomData[0]`作`RootZ`计算离根高度；不能用ISM的`Object Position`代替，那是整个组件包围盒中心，不是每棵树的根。
- 调用时机：`AForeverFrameworkActor`的“生成植被模型”阶段(`GenerateVegetationMesh`)，在建筑模型之后、路灯之前；`AddTree`/`RemoveTree`可从运行时调用。ISM都`Static`，和FrameworkActor的`sceneRoot`一致。
- **天气遮挡图**：`AddSceneCaptureExclusions`把全部可见植被 ISM、阴影代理 ISM 和已生成的非静态树 Prop 加进`HiddenComponents`/`HiddenActors`，天气遮挡图不拍任何植被(见`ForeverWeatherFrameworkComponent.md`“遮挡图”)。

## 风(树随风摇摆)

树的摇摆是材质里的World Position Offset，参数来自`/Game/Asset/Core/Vegetation/Material/MPC_Wind`(`VEGETATION_WIND_COLLECTION_PATH`)：标量`WindPhase`、`WindStrength`，向量`WindDirection`(RG水平分量)。植被组件每帧写这三项；材质读它们。

- `windSpeed`(默认1.5弧度/秒)/`windStrength`(默认60cm)/`windDirection`(默认(1,0.4,0)，Z分量忽略、使用前归一化)是`EditAnywhere`基准值。`SetWindScale(strengthScale,speedScale)`由天气组件每帧写入：写MPC的`WindStrength=windStrength×strengthScale`，相位累加用`windSpeed×speedScale`。`GetWindDirection()`给雨雪粒子借用。
- **相位在C++里累加**(`windPhase=Fmod(windPhase+deltaTime*windSpeed*windSpeedScale,2000π)`)，材质只读相位；不让材质用`Time×速度`，因为运行时改风速会让相位跳变。折回周期用2000π而不是2π：材质在基频外叠加了非整数倍频率(如`M_Foliage`的1.7倍、`M_Tree`的多个摆动层)，2π折回会让这些频率不稳定。材质里的频率系数写成不超过三位的十进制小数，乘1000为整数，在2000π处折回才连续；改这些系数时要保持该约束。
- 植物材质：作物和草用`/Game/Asset/Basic/Vegetation/Material/M_Foliage`(整株按离根高度的平方和`SwayHeight`摆动，`SwayHeight`默认800cm)；树用`M_Tree`(多层风摆：整树弯、大枝摆、垂条摆、叶片抖，叠一个沿风向扫过去的阵风)。`M_Tree`的枝/叶权重来自建模写入的顶点色(G=枝权重、B=垂条权重、A=枝相位)和第二套UV(叶权重、叶相位)，见`Tools/Internal/Props/README.md`。两套材质的共同参数名和默认值见`Tools/Internal/Props/import_props.py`；清单见`Source/Basic/map/plant_style.md`。
- MPC加载失败或缺少参数各只打一次Warning，不会每帧刷。

## 依赖关系

- 依赖：`map/map.h`(`Map::GetVegetation`/`Map::SampleHeight`)、`Mod/ModAssetSubsystem`、`Framework/ForeverPropFrameworkComponent`(非静态网格的树)、UE的`UInstancedStaticMeshComponent`/`USceneCaptureComponent2D`、`UMaterialParameterCollection`/`UMaterialParameterCollectionInstance`、`APlayerCameraManager`/`UGameplayStatics`。
- 被谁依赖：`AForeverFrameworkActor`(生成阶段调`GenerateVegetation`，Tick里调`UpdateWind`/`UpdateTreeShadows`)；`UForeverWeatherFrameworkComponent`调`SetWindScale`；雨雪粒子读`GetWindDirection`。
