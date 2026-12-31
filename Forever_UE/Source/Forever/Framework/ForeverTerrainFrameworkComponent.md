# ForeverTerrainFrameworkComponent

## 职责

`UForeverTerrainFrameworkComponent`负责地形：动态LOD(clipmap式)显示网格、与显示分离的静态碰撞网格、隧道口侧壁和端墙，以及生成唯一的地形材质实例。LOD网格只画不碰，碰撞由开局一次建好的分块三角网负责。

## 关键设计

### LOD网格

- LOD级数为`max(1, floor(log2(地图最长边))-1)`，第i级边长`4·2^i`个element；每级都用`TERRAIN_LOD_GRID_SUBDIV`(64，65×65顶点)个网格段，级与级之间只有`size`不同。`ComputeLevel`里的顶点数组、行跨度、父子边界拼接偏移、sub-quad循环都由这个常量推导；`childPos`是固定的4×4子级覆盖位掩码，和细分数无关。
- **长方形地图裁剪**：LOD格子本身还是正方形，`ComputeLevel`把每个顶点的XY夹到`[0,宽]×[0,高]`后再采高度、算法线/水深和做hatch/对角线判断；超出地图的顶点塌在边界上，夹成零面积的三角形丢弃。只改最终几何，不改`currentPivots`和层级判定；否则512×128这类地图的512方形粗级会画到短边以外。水面LOD共用pivot，同样按地图矩形夹取。
- **地形投影**(2026-12-26)：可见的LOD网格`SetCastShadow(true)`，参与方向光的阴影图；隐藏的级仍然不进渲染/阴影通道，碰撞块继续`SetCastShadow(false)`。原先显示网格只画不投影，裸山时没问题；山上种树后，山脊背光面不暗、树却各自受光，从楼上往下看会像树悬在空中贴上去。地形投影会增加阴影通道里约`(64×64×2)`三角形/可见级，如真机发现开销过大，可先只对靠近相机的LOD级开，或加开关而不是退回完全不投影。
- 顶点高度统一走`Map::SampleHeight`(含细化高度数组)。L0的64段覆盖4个element，正好每个element 16段，所以各级顶点落在17×17细化网格点上；施工/hatch裁剪新增的交点也由原三角形平面插值。采样与自适应对角线的规则见`Source/Core/map/map.md`的“细化高度”。
- 法线是顶点法线：`SampleHeight`在左右/前后各`NORMAL_SAMPLE_STEP`(0.25 element)处做中心差分。法线只由位置决定，所以同一位置在不同LOD、对角线选择或hatch裁剪产生的独立顶点上法线一致，GPU插值后不出现三角形棱角；代价是陡坎被抹开约0.25 element。水面和隧道墙不走这套法线。
- 世界还在分阶段生成(`IsInitialGenerationDone()`为假)时不更新LOD环，避免围着过渡用的DefaultPawn建网格。
- **显示网格的重建**：
  - `PlanBuild`在游戏线程运行。每级pivot带`lodPivotHysteresis`(默认0.1个半边长)的迟滞：玩家离当前中心不超过`0.5+滞后`个半边长时不动；这个上限保证细一级落在粗一级允许的3×3位置内，洞的位置合法。要重建的级包括：没画过/从隐藏恢复、pivot变了、细一级挪了(洞变了)、“是不是最细的那级”变了(挖洞↔填满)、粗一级边界变了且本级有边和它重合。只有不画的级挪了时不重建，只记下pivot。
  - 最细画到第几级(`committedFinest`)按**相机离地高度**定：超过`lodSkipBaseHeight`(默认2000cm=20m)×2^i就不画第i级，最多到`lodMaxFinestLevel`(4)。往下降要低于门槛×(1-`lodSkipHysteresis`)才恢复细一级。最细的那级`childPos=0`填满中间，更细的级`SetVisibility(false)`，pivot照常更新。
  - `RunBuild`/`ComputeLevel`可在后台线程(`Async(ThreadPool)`)运行：按从粗到细把要重建的级算完(高度、接缝修正、hatch裁剪、法线、切线、水深)，粗一级的新边界直接传给细一级。洞里(给细一级留的块)没有三角形用到，不算法线和水深。后台计算只读`map`和`waterLevelField`，不碰UObject。
  - `CommitBuild`在游戏线程下一帧把一批所有网格段同一帧换上、隐藏不画的级、记下pivot/边界/最细级。必须同帧提交：粗一级的洞是按细一级的新位置挖的，分帧会露缝或重叠。后台批次还没算完时不开新批次；`WaitForPendingBuild()`等它算完并丢弃结果(删`map`之前和将来运行时改地图之前必须调)。
  - 开局第一批、以及一帧里Pawn的水平位移超过`lodSyncJumpDistance`(默认20000cm=200m，传送/跳时间/读档)时同步算完立刻提交，免得脚下暂时没有细网格。
  - **前提是运行时地图不变**：后台线程会读`Map`高度、细化高度、hatch和对角线，而`AddHatch`/`RemoveHatch`/`ForwardBuildingHatches`/`ApplyTerrainFits`/`DemolishAlongStrips`/`CreateBuildingAt`/`SetHeight`/`SetFineHeights`只在地形生成阶段调用，LOD重建等生成结束才开始。以后若要在运行中改地图，必须先`WaitForPendingBuild()`，改完再让受影响的级重建。
- 材质在所有级别共用`terrainMaterial`(一个MID)。初始材质在`GenerateTerrain`里建好并设到每个LOD组件上一次；之后`CreateMeshSection`不会清掉它，不随重建重复创建。基础材质`/Game/Asset/Core/Terrain/M_Terrain`也在`GenerateTerrain`里运行时`LoadObject`，不在构造函数里持有：这样编辑器运行`Tools/TerrainMaterial/build_terrain_material.py`重建材质时，CDO不引用旧资产。侧壁/端墙用`PureColor`单色材质(构造函数里加载)，地形材质按世界XY投影，竖直面上会是拉伸的竖条纹。
- `UActorComponent`不是Actor：运行时创建的子组件挂在`GetOwner()`上(`NewObject`、`SetupAttachment(owner->GetRootComponent())`、`owner->AddInstanceComponent`)。
- `Map`的生命周期由`AForeverFrameworkActor`持有；本组件只存非拥有指针。地形不依赖其它concept的生成，玩家位置取`GetPlayerPawn(0)`(项目无分屏)。
- `FForeverLodBoundary`是普通C++结构体，不是`USTRUCT`(没有Blueprint消费方)。

### 挖洞(hatch)

挖洞在网格生成时用精确凸多边形裁剪完成，不用ISM小方块。`Map::AddHatch`登记的hatch是旋转矩形(`Quad`+`rotation`)；条件是“这个element有hatch”，**不论地形类型**。隧道口所在格多半是`mountain`/`plain`，不一定标成construction；只认construction会漏掉隧道口hatch。`RoadnetMod::AddHatch`记hatch，`Map::InitRoadnet()`转发进`Map::AddHatch`。

`ComputeLevel`对`levelIdx <= TERRAIN_HATCH_MAX_LEVEL`(4)的网格小格裁剪。L0~L4的小格边长(1/16、1/8、1/4、1/2、1 element)都不跨element；L5起一格跨多个element，不能直接逐格处理，所以不裁。裁剪时取该element的全部hatch，对这个小格的两个三角形做四边半平面裁剪(`FClipPoint`/`SplitClipPolygonByLine`是Sutherland–Hodgman单边裁剪的双输出版本，保持绕序，顶点带世界坐标和网格顶点下标)：落在某条边外侧的部分收进`survivingPieces`；四条边都在内侧的是洞，丢弃。每个小格独立裁剪，不要求hatch完全落在一个格内。

- 没被切到的小格仍是共享网格顶点的两个三角形；完全在洞里的丢弃；被切到的保留洞外部分。角点复用网格顶点，只有矩形边上的交点追加新顶点，高度沿原三角形做3D线性插值(落在原渲染表面，含LOD接缝修正)。绕序与主网格一致。
- **退化碎片过滤**：顶点正好落在hatch边上或相邻hatch共边时会切出重复点/共线点的零面积碎片；把它们当三角形送入Chaos会报`Input trimesh contains N bad triangles`。收下外侧碎片前按`PolygonAreaAbs`过滤：世界坐标下整块小于`kMinWorldPieceArea`(10cm²)丢掉；扇形三角化时再逐个三角形判面积(`kMinWorldTriArea`=1cm²)，太小的跳过，交点顶点只在真正用到时追加。
- **construction格子也走同一套稠密网格和裁剪**，不做“一格一个正方形面片”的简化：简化面片的四角高度对不上邻格细分顶点，会露缝。代价是近处construction区域的三角形多一些。
- 起伏地形上的道路不靠挖洞：路网通过`RoadnetMod::AddTerrainFit`让地形高度贴到路面(`Map::ApplyTerrainFits`改`fineHeights`，见`Core/map/map.md`的“地形贴合”)，UE照常读`SampleHeight`。hatch只用于挖洞。

### 隧道口侧壁与端墙(`BuildTunnelWalls`)

地形是单层面片，洞沿没有东西，从侧面或低角度能看到背面(被剔除)。`TerrainHatch::wall=true`的hatch(只有`RoadnetMod::AddTunnelHatch`产出的隧道口)在`GenerateTerrain`末尾一次性生成`tunnelWallMesh`(和LOD无关)，数据来自`Map::GetTunnelWallHatches()`(取自`Roadnet::hatches`，读档后也在)：

- 洞的两条长边(沿`rotation`，横向±sizeY/2)各一条竖直侧墙；沿长度每`TUNNEL_WALL_SEGMENT`(0.25 element)一个断面。墙顶不低于所在地形：取前后各半个断面间距内、墙内外两侧`SampleHeight`的最大值，再加`TUNNEL_WALL_TOP_MARGIN`(0.005 element=5cm)；墙底=洞底(`floorStart`→`floorEnd`的smoothstep，和S形下坡曲线两端水平一致) − `TUNNEL_WALL_BOTTOM_EXTRA`(0.1 element，埋在路面下)。地形不比洞底高的断面跳过。其它hatch没有墙。
- 侧墙是有厚度的板(`TUNNEL_WALL_THICKNESS`=0.1 element)：内面、外面、顶面，三角形绕序按期望法线校正，内面可见、可碰撞；侧壁自己的碰撞由`CreateMeshSection`开，和地形分块碰撞无关。
- 端墙：`startWall`/`endWall`为真的端头各一块，横向盖满洞宽并向两端各多一个墙厚(和侧壁外面接上)，沿长度从端头线向洞外厚`TUNNEL_WALL_THICKNESS`。墙顶=端头线段(含外侧)范围内的`SampleHeight`最大值+`TUNNEL_WALL_TOP_MARGIN`，墙底=`startWallBottom`/`endWallBottom`；墙顶不高于墙底时不造。端墙是完整长方体(内面、外面、顶面、两个侧面、底面)，墙顶突出地面时各面都能看到；内面朝洞内、可碰撞。
- 材质是单色`Pure`(`tunnelWallBaseMaterial`的MID，`Color`设成灰褐色)，因为地形材质按世界XY投影会在竖直面上变成拉伸的竖条纹。

### 碰撞

**显示和碰撞分开**：LOD网格(`gridMeshes`)只画不碰(`NoCollision`，`CreateMeshSection`不建碰撞)；碰撞由`BuildCollisionChunks`在`GenerateTerrain`末尾一次建好，之后玩家怎么动都不再重建，也就不会在火车/飞机上逐帧烘焙碰撞。

- 全图按`TERRAIN_COLLISION_CHUNK`(32 element)见方分块，每块一个只碰不画的`UProceduralMeshComponent`(`TerrainCollision_x_y`)：不可见、不投影、不影响导航、`bUseComplexAsSimpleCollision`、`bUseAsyncCooking`后台线程烘焙(多块并行)，只当碰撞体用。
- **精度按地形数据本身，没有LOD**：自己或8邻域都没有细化高度的element正好2个三角形(和`Map::SampleHeight`在这种格子里的两片平面、L0显示完全一致)；自己或8邻域有细化高度的element按每element 16段建(`TERRAIN_LOD_GRID_SUBDIV/4`，和L0显示网格顶点一一对应)，相邻的细/粗格在整element角点共用顶点，所以没有裂缝。对角线规则和`ComputeLevel`一致；有hatch的三角形用和显示网格相同的`ClipTriangleByHatches`裁剪，洞完全一样。顶点按细网格坐标去重，高度同样加`HEIGHT_EPSILON`。
- 远处也是精确地面：显示网格在远处会变粗，但碰撞不随显示LOD退化。
- 开局在`AForeverFrameworkActor::RunGenerationStep`的“加载场景外壳”一步等`IsCollisionReady()`(轮询每块的`BodySetup::TriMeshGeometries`，此时世界冻结)。超过`kCollisionWaitSeconds`(60秒)还有块没烘焙完就打Error放行。日志`Terrain collision: N chunks, ... triangles (... fine-height elements ...)`和`Terrain collision: cooked in ... ms`。
- 地形开局后不变(没有运行时改地形的Change)，所以碰撞不重建；以后支持运行时改地形则要改受影响的块。

## 地形材质

所有LOD、所有地形共用一张`M_Terrain`的MID。材质**不读网格UV**，全部用世界坐标(`AbsoluteWorldPosition/1000`=element坐标)，`CreateMeshSection`不传UV。数据侧在`TerrainMaterialBuilder.h/.cpp`(配对文档`TerrainMaterialBuilder.md`)，材质图是`Tools/TerrainMaterial/terrain_material.hlsl`(单个Custom节点)，生成脚本和参数说明见`Tools/TerrainMaterial/README.md`。

**材质声明来自地形mod**：`TerrainMod::SetupTexture()`调`SetMaterial(...)`声明1~2层(UE贴图路径、平铺米数、是否三向投影)和选择器(`None`/`Slope`/`WaterDepth`)及范围。默认地形`plain`没有mod，在`Map::GetTerrainAppearances()`里只占一个条目、不声明材质；**没声明材质的地形(`plain`、没调`SetMaterial`的mod地形)统一用兜底**：`TerrainMaterialBuilder.cpp`的`FallbackTerrainMaterial()`，贴图是`/Game/Asset/Core/Terrain/Plain`下的三张，路径只在UE层写。声明不合法(层数不对)或贴图读不到/格式不符的地形渲染成纯灰并打`UE_LOG(Error)`(`LogTerrainMaterial`)；没声明的走兜底，只打一条Log。新增一个地形mod只需在自己的`SetupTexture`里写`SetMaterial`，不用改中央配置。

`FTerrainMaterialBuilder::Build`在`GenerateTerrain`里运行一次，运行中不重建。流程和参数细节见`TerrainMaterialBuilder.md`；材质侧的主要输出是：

- 层贴图数组`TerrainDiffuseArray`/`TerrainNormalArray`/`TerrainMaskArray`、覆盖图`TerrainCoverageArray`、类型表/层表`TerrainTypeTable`/`TerrainLayerTable`和`TerrainNoise`；
- MID参数`TerrainMapInfo`和`TerrainWaterEncoding`；调参向量`TerrainTuning0..3`的默认值在材质里(见Tools README)。

**顶点色R=水深**：`GenerateTerrain`用`BuildWaterLevelField(map, 6, waterLevelField)`算每格最近水面高度：有水的格取自己的水位，其余按4邻域向外扩散最多6格取最近水位，更远无水。`ComputeLevel`按顶点位置取场，把`(水位-地面高度)*10`米编码到[-4,20]米范围的8 bit(约0.09米精度，`EncodeWaterDepth`四舍五入)，写进顶点色R，无水=最小值(干)。位置决定值，与LOD/三角形怎么拆无关；hatch裁剪新增的交点也一样。`SetMaterial`的水深范围不能超过编码上下限。

**着色器(`terrain_material.hlsl`)**的当前行为：

- 覆盖图用噪声扭曲采样位置，再对每种地形叠噪声并“锐化”(只留离最大权重一个带宽以内的种类)，格内大多数像素只剩1~2种；每种地形的两层按选择器混合(坡度=`1-顶点法线z`，水深=顶点色解码)；只采样权重非0的层；陡峭层用三向投影(Golus whiteout)。材质输出世界空间法线(`tangent_space_normal=False`)。
- 距离分档连续过渡：远到`TerrainTuning1.x..y`米渐变到平均色(采样数组最低mip=1×1，不做细节采样；压缩贴图CPU读不出像素，所以不预先算平均色)，细节法线`z..w`米淡出，中距离起丢次要地形。
- 中距离防平铺重复：`TerrainTuning3.y..z`米内把同一张层贴图按`x`倍tile、旋转约37°再采样一次(只采漫反射和遮罩，投影方式和细节一致)，按保方差混合(围绕平均色加权，再乘`1/sqrt(a²+b²)`拉回对比度)，最多占`w`；再用噪声A通道(周期为噪声周期)做`TerrainTuning2.z/w`幅度的明暗/粗糙度斑块。近处(<`y`米)不受影响；代价是中距离每层多2次采样(三向投影区6次)。
- 所有`SampleGrad`的导数在分支外算好，方可放进动态分支。

**打包版与编辑器**：

- 打包版从cook后的平台数据拷贝压缩块，所以层贴图必须是`prepare_terrain_textures.py`处理后的1024、非流送、BC7/BC5。主工程的`Forever_UE/pak.bat`预处理`/Game/Asset/Basic/Terrain/Mods`和`/Game/Asset/Core/Terrain/Plain`；带地形层贴图的mod工程(`Sample`/`Yuanshen`)的pak.bat预处理各自的`<插件>/TerrainLayers`目录。
- 编辑器/PIE不经过pak.bat：`PrepareTextureInEditor`在加载层贴图时按同样规则在内存里修正属性(不存盘、不标脏，打Warning带改前属性；首次重新压缩要几秒)，规则和脚本各一份，改一边要同步另一边。mod工程是它自己的迷你UE工程，没有Forever的C++，这一步只用引擎Python设置贴图属性；运行时合并由主程序完成。

## 水面

水面网格、波浪和水下后处理在`ForeverWaterFrameworkComponent`(见其.md)，本组件不生成水面mesh，只通过`GetLodPivots()`/`IsLodBuilt()`向它提供各级LOD的中心：水面网格的级数、大小、中心和地形一致，“最细画到第几级”由水面按相机离水面的高度自己定。顶点色R里的水深只供地形材质分层，不是水面高度场。

## 依赖关系

- 依赖：`Source/Core/map/map.h`(`Map`，非拥有指针)、`Source/Core/map/terrain.h`(覆盖图烘焙、mip，纯标准库)、UE的`ProceduralMeshComponent`/`Water`插件模块(`Forever.Build.cs`)、`Content/Asset/Terrain/M_Terrain.uasset`(脚本生成)、各地形mod声明的贴图。
- 被谁依赖：`AForeverFrameworkActor`(创建组件、`GenerateTerrainMesh()`里调用`GenerateTerrain`、`RunGenerationStep`里等`IsCollisionReady`、`EndPlay`里调`WaitForPendingBuild`)、`UForeverWaterFrameworkComponent`(`GetLodPivots`/`IsLodBuilt`)、`AForeverPlayerGameMode`(`GetMapCenterWorldLocation`算出生点)。
