# ForeverVegetationFrameworkComponent

## 职责

全图植被的统一渲染。Core的`Map::GetVegetation()`里存着已经展开好的每一棵树（见
`Source/Core/map/vegetation.md`），所有树都是`UInstancedStaticMeshComponent`的实例：灌木每个StaticMesh一个ISM，
树按"网格×空间格子"分ISM(见"树的阴影和远处")。ISM不产生重叠事件(同路面ISM，见`ForeverRoadnetFrameworkComponent.md`)。

## 关键设计

- **加载放在最开始，运行时只增删实例**——`GenerateVegetation(map)`先对`GetTreeAssets()`逐个
  加载(`UModAssetSubsystem`，失败打Warning，那种树全部跳过)，再按组件(`GetOrCreateComponent`：灌木一个网格一个，树按格子)分组，
  每个ISM只调一次`AddInstances`批量添加(只触发一次渲染数据更新)。之后`AddTree`/`RemoveTree`只增删
  实例(落到新格子时会新建那个格子的组件)；`AddTree`遇到没加载过的资产会现场加载一次。
- **骨骼网格和Actor的树(2026-12-20)**——不能合并成ISM，`AddPropTree`交给`ForeverPropFrameworkComponent`按相机距离逐个生成，`RemoveTree`一样能删。没有统一的风摆、按格投影和远处显示，只适合零星几棵。
- **树id和实例下标的映射**——ISM开了`SetRemoveSwap()`(基类ISM支持)，删除时最后一个实例会被挪到被删的位置；
  `treeSlots`(treeId→组件+实例下标)和`instanceTreeIds`(每个ISM的实例下标→treeId)两张表在
  `RemoveTree`里一起修正。初始树沿用Core的`TreeInstance::id`，运行时新增的id接着往后数。
- **Transform**——位置=地图element坐标×1000，Z=`Map::SampleHeight`(含细化高度)×1000，
  `FRotator(0, yaw°, 0)`，等比缩放直接用Core算好的最终scale(随机已经在Core里叠加过)。
- **剔除距离**——灌木按下面"按网格大小的渲染设置"剔除，上限`cullDistanceEnd`(UU，默认60000)；树不剔除(见"树的阴影和远处")。
  ISM没有HISM那种层次树/逐实例LOD(2026-11-18由HISM改成ISM：树初始化后不再增删，不需要层次树)。mobility设成Static，和FrameworkActor的sceneRoot一致。
- **按网格大小的渲染设置**(2026-12-08，农场灌木用)——建ISM时看网格包围盒高度(cm，不含实例缩放)，不看mesh路径(组件不认识具体mod)：
  矮于`shrubHeight`(默认300)的当灌木：剔除距离=`max(shrubCullDistanceMin=12000, 高度×shrubCullDistancePerHeight=160)`(2026-12-08用户嫌近，从6000/80翻倍)(不超过`cullDistanceEnd`)、
  `NoCollision`、不影响导航、不进距离场、超过`shrubWpoDisableDistance`(4000)不算WPO；再矮于`noShadowHeight`(100)的关投影。
  不矮于`shrubHeight`的(各种树)算树，见下一条。都是`EditDefaultsOnly`，按观感调。灌木网格本身已开Nanite，减面见`Source/Basic/map/building_farm.md`。
- **树的阴影和远处**(2026-12-19，用户定：远处可以不要阴影、不要摆动，但模型必须在)：
  - 不剔除(`treeCullDistance`=0，原来600米外硬剔除，飞机上看会成片消失)，树网格都开了Nanite，远处靠Nanite减面。
  - `treeWpoDisableDistance`(8000，80米)外不算风摆WPO：不晃，也不再每帧让它盖住的虚拟阴影页作废。
  - 投影只能整个组件开关，所以树按`treeCellSize`(25600，256米)的水平格子分组件(key="网格路径|格子X,格子Y")，建出来时不投影；
    `UpdateTreeShadows`(`AForeverFrameworkActor::Tick`每帧调，内部`treeShadowUpdateInterval`=0.25秒算一次)按相机到格子矩形的水平距离开关：
    进`treeShadowDistance`(30000)开，出`treeShadowExitDistance`(35000)关，中间保持。相机取`PlayerCameraManager`，取不到用pawn。
    每次翻转会重建那个组件的渲染代理并让那片阴影作废一次，只在跨格子时发生。
- 调用时机：`AForeverFrameworkActor::GenerateVegetationMesh`阶段，排在`GenerateBuildingMesh`之后(顺序见`BuildGenerationStages`)。

## 风(树随风摇摆)

树的摇摆是材质里的World Position Offset：整棵树同一个相位(`WindPhase`+`PerInstanceRandom`)，位移=风向×正弦×`WindStrength`×(离根高度/`SwayHeight`)²，
树根不动、越高摆得越大，整株一起弯。离根高度=顶点世界Z−逐实例自定义数据0(树根Z，见下面"补充说明")。参数来自`/Game/Asset/Vegetation/Material/MPC_Wind`
(`VEGETATION_WIND_COLLECTION_PATH`)：标量`WindPhase`、`WindStrength`，向量`WindDirection`(RG水平分量)。
植物材质读这张表：作物和草用`/Game/Asset/Vegetation/Material/M_Foliage`(整株按离根高度的平方摆)，树用`M_Tree`(2026-12-19，三层风摆：整树弯 + 每根大枝各自摆 + 叶片抖，再乘一个沿风向扫过去的阵风；每个顶点属于哪根大枝等数据是建模时写进顶点色和第二套UV的，见`Tools/Internal/Props/README.md`"树")。清单见`Source/Basic/map/plant_style.md`。下面`SwayHeight`说的是`M_Foliage`：
`SwayHeight`是材质参数(默认800厘米：8米高的树梢摆幅正好是`WindStrength`，一两米的作物和草几乎不动)。相位里不能混进顶点坐标，否则同一棵树上下各处相位不同，看起来在扭(2026-12-18修过)。
`UpdateWind(deltaTime)`由`AForeverFrameworkActor::Tick`每帧调用(在`UpdateSky`之后)，
- **相位在C++里累加**(`windPhase += dt*windSpeed`，对2000π取模)，材质只读相位；取模周期是2000π不是2π(2026-12-19改)：材质里除了基频还叠了别的频率(`M_Foliage`的1.7倍、`M_Tree`的十来个)，在2π处折回时非整数倍的会跳一下(原来大约每4秒树抽一下)。**材质里乘在相位上的倍数只能写到三位小数**，乘1000是整数，在2000π处折回才连续。不让材质用`Time*速度`，
  是因为运行时改风速会让相位跳变、树突然抽一下。
- `windSpeed`(默认1.5)/`windStrength`(cm，默认60)/`windDirection`(默认(1,0.4,0)，Z忽略、归一化)是
  `EditAnywhere`基准值；天气再乘上倍数(见下)，阵风以后可在这里叠噪声。
- MPC加载失败/缺参数各只打一次Warning，不会每帧刷。

## 依赖关系

- 依赖：`map/map.h`(`Map::GetVegetation`/`Map::SampleHeight`)、UE `HierarchicalInstancedStaticMeshComponent`。
- 被谁依赖：`AForeverFrameworkActor`(`GenerateVegetation`、每帧`UpdateWind`/`UpdateTreeShadows`)。

## 补充说明
**摇摆权重用每棵树的根高度（2026-11-25）**：原来的苔藓树材质里权重是`saturate((顶点世界Z-树根Z)/TreeHeight)^p`。原来树根Z用的`Object Position`，在ISM上是整个组件包围盒的中心而不是每棵树的根，所以高海拔处(如贴合路面抬高的地形)的树根权重不为0、树根也跟着摇。现在每个树ISM设`NumCustomDataFloats=1`，`GenerateVegetation`/`AddTree`把树根世界Z(cm)写进自定义数据0，材质的Subtract的B改接`PerInstanceCustomData[0]`(脚本改的，原材质备份过)。苔藓树已经换成自制植物，现在的`M_Foliage`用顶点色B通道当摆动权重；`NumCustomDataFloats=1`和写树根Z的代码还在，材质是否还读它没核对。

## 风力
`SetWindScale(strengthScale, speedScale)`由`UForeverWeatherFrameworkComponent`每帧写入(它把Core的风力`Player::GetWind()`换算成这两个倍数，见`ForeverWeatherFrameworkComponent.md`)：`WindStrength`写MPC时乘`strengthScale`，相位累加乘`speedScale`。`GetWindDirection()`给雨雪粒子借用风向。倍数1是上面那些`EditAnywhere`基准值。
