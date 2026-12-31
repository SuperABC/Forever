# TerrainMaterialBuilder.h / .cpp

## 职责

地形材质的数据侧：从`Map::GetTerrainAppearances()`取各地形mod声明的材质，生成`M_Terrain`这个材质实例需要的全部贴图、表和覆盖图，创建并填好`UMaterialInstanceDynamic`。也负责生成顶点水深用的最近水位场和把水深编码为顶点色字节。材质图本身由`Tools/TerrainMaterial/`的脚本生成，见该目录的`README.md`。

## 关键设计

- **入口**：`Build(outer, map, baseMaterial)`由`UForeverTerrainFrameworkComponent::GenerateTerrain`调用一次。基础材质`M_Terrain`由组件在运行时加载后传入(不在CDO/构造函数里加载，便于编辑器重建资产)。没有基础材质或必要的动态纹理、表创建失败时返回`nullptr`并打Error；单层贴图的问题不会让整个`Build`失败。
- **地形种类和层**：扫描地图里实际出现的地形id，按id排序；最多`MaxTerrainTypes`(8)种，超出的种类按最后一种已支持的id使用并打Error。层只加载被用到的，按首次出现顺序编号，按`name`去重。
- **材质声明来自地形mod**：`TerrainMod::SetupTexture()`里的`SetMaterial`声明1~2层(漫反射、法线、ORMs或单独粗糙度、平铺米数、是否三向投影等)和选择器(`None`/`Slope`/`WaterDepth`)及范围。没有声明材质的地形(`plain`以及没调`SetMaterial`的mod地形)使用`FallbackTerrainMaterial()`：`/Game/Asset/Core/Terrain/Plain`下的PlainDiffuse、PlainNormal、PlainRoughness，平铺10米。材料的层数和选择器不匹配时，该地形渲染成灰并打Error。
- **层贴图数组**：`TerrainDiffuseArray`(BC7 sRGB)、`TerrainNormalArray`(BC5，RG=法线xy，DirectX约定)、`TerrainMaskArray`(BC7线性，R=AO、G=粗糙度)。1024²、完整mip链。数据是cook后平台数据里的压缩块，按mip原样拷进数组切片(`ReadCompressedMips`经`GetMipData`，不读像素)，所以编辑器(DDC)和打包版(内联的NeverStream数据)同一条路径。必需的格式/尺寸/mip数不符或读不到时，该层打Error，所有引用它的地形渲染成灰；不会退回别的贴图。
- **贴图的作者侧约束**在`Tools/TerrainMaterial/prepare_terrain_textures.py`：层贴图最大尺寸设为1024、非流送，漫反射/遮罩BC7、法线BC5(源图可以是更大的方形2的幂，限制后首级mip是1024)。pak.bat会先跑该脚本。编辑器/PIE不经过pak.bat时，`PrepareTextureInEditor`在内存里按同一套规则改贴图属性并重新生成平台数据(不存盘、不标脏)，规则和脚本各有一份，改动要同步。源图不是方形、2的幂或小于1024时直接报错。
- **覆盖图**`TerrainCoverageArray`：用`Core/map/terrain`的`BuildTerrainCoverage`把每格的one-hot地形展开成2 texel/element，σ=1 element高斯模糊，4种地形一个RGBA8切片，带mip、clamp；数组格式是BGRA8，上传前交换R/B。地形覆盖图的分辨率/切片数写进`TerrainMapInfo`。
- **类型表和层表**：`TerrainTypeTable`为2×8 RGBA32F，每地形两行：`(layerA, layerB, selector, 0)`、`(range0, range1, 0, 0)`；没有用到的种类首行是`(-1,-1,0,0)`。`TerrainLayerTable`为1×层数 RGBA32F：`(tile cm, triplanar, 有AO, 0)`；单独粗糙度图的层`有AO=0`。
- **噪声**`TerrainNoise`：256² BGRA8、四通道可平铺值噪声(每通道四个倍频8/16/32/64格)，固定哈希，不依赖游戏随机数。表/噪声都是Transient、NeverStream，表用Nearest、Clamp。
- **写进MID的参数**：纹理参数`TerrainDiffuseArray`、`TerrainNormalArray`、`TerrainMaskArray`、`TerrainCoverageArray`、`TerrainTypeTable`、`TerrainLayerTable`、`TerrainNoise`；向量`TerrainMapInfo=(mapWidth,mapHeight,typeCount,coverageSliceCount)`、`TerrainWaterEncoding=(WaterDepthMinMeters, Max-Min,0,0)`。着色器调参向量`TerrainTuning0..3`的默认值在材质里，见`Tools/TerrainMaterial/README.md`。
- **顶点水深**：`BuildWaterLevelField(map, radius, outField)`先记有水的格自己的水位，再从所有有水格按4邻域BFS向外扩最多`radius`格，写入最近水位；更远的是`NoWater`。地形组件用`radius=6`，`ComputeLevel`按每个顶点的位置取该场，算`(水位-地面高度)*MetersPerElement`，用`EncodeWaterDepth`编码到顶点色R：`WaterDepthMinMeters=-4`、`Max=20`，范围24米映射到8 bit，精度约0.09米；无水编码为最小值。`TerrainWaterEncoding`让材质用同一组常量解码，C++是这两个常量的唯一来源。
- **依赖贴图/表的线程**：`Build`、`BuildWaterLevelField`在地形生成阶段(GameThread)调用；后台地形网格重建只读已经建好的`waterLevelField`，不调用这里。

## 依赖关系

- 依赖：Core的`Map`(`GetSize`/`GetTerrainRef`/`GetWater`/`GetTerrainAppearances`)、`Core/map/terrain`(覆盖图烘焙/mip)、UE的`UTexture2D`/`UTexture2DArray`/`UMaterialInstanceDynamic`。
- 被谁依赖：`UForeverTerrainFrameworkComponent`(`GenerateTerrain`里调用`Build`和`BuildWaterLevelField`，`SampleWaterDepthMeters`用`MetersPerElement`/`WaterDepthMinMeters`/`NoWater`，写顶点色用`EncodeWaterDepth`)。
- 资产侧：`Forever_UE/Tools/TerrainMaterial/build_terrain_material.py`(生成基础材质)、`prepare_terrain_textures.py`(层贴图预处理)、`terrain_material.hlsl`(材质图里的单个Custom节点)；`Forever_UE/pak.bat`和mod的pak.bat会在打包前跑贴图预处理。
