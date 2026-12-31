# terrain_mountain.h / terrain_mountain.cpp

## 职责

`MountainTerrain`(`terrain_mountain`)：山区地形：随机游走生成若干条山脊多段线，沿脊线衰减+侧向BFS扩散生成高度。执行顺序由`GetPriority()`决定：Mountain `0.95` -> Ocean `0.9` -> River `0.5`。

## MountainTerrain

地表材质`SetMaterial`两层按坡度选择：平缓处`Wild_Grass`、陡处`Rough_Rock_Cliff`(陡峭层近处三向投影)，过渡区约37°~52°。

- 山脊数：按地图尺寸适配(见下"地图尺寸适配")，256见方一块、每块0.25~0.70座，小于256不生成；地图尺寸同时必须保持2的整数次幂(LOD覆盖范围计算依赖，见`ForeverFrameworkActor.cpp`的`kDefaultMapWidth`注释)。
- 重试预算全局共享：`Counter counter(200)`在循环外只创建一次，候选点不合格(不在plain上或离地图中心太近，`min(w,h)/4`)时`attempt--`重试，直到200次耗尽。中心避让不只看种子点：山脊扩散和平滑后的最终轮廓只要有一个非零高度格中心落在 `min(w,h)/4` 保留圆内，就整座放弃并重试，否则会盖住井字路网固定铺在地图中心的四条路。
- 每条山脊：①从随机中心点向两端随机游走成多段线；②沿脊线从随机峰值格(1024上20-49，按边长比例缩放)向两端衰减，递减速率是有界随机游走(允许偶尔变负)，**某一端高度递减到0就在该端停止**，更远的脊格不再生成也不作BFS种子(否则速率走到负数会从0重新爬起，在主山外长出孤立小山包)；③侧向BFS扩散(带9宫格连续性修正抑制突变)+5x5均值平滑；④只写回`plain`/`terrain_mountain`格子，高度取现有值和新值的较大者(多山脊叠加不互相压低)。
- 常量：`ALONG_*`(沿脊线衰减)、`LATERAL_*`(侧向坡度)、`RIDGE_*`(游走)，见文件顶部宏。

## 地图尺寸适配

以1024为基准，按边长比例`scale=min(宽,高)/1024`适配256/512/1024，比256更小的地图不生成：
- 山：数量按地图能放下几个256见方的块(`(宽/256)*(高/256)`，整数除法)算，每块随机0.25~0.70座(随机取整)；山脊长度(1024上50~350格)和山高(1024上20~50)乘`scale`；侧向扩散速率不变，所以山的占地也按`scale`缩放。

## 依赖关系

- 依赖：`map/terrain_mod.h`、`common/utility.h`。
- 被谁依赖：`Source/Basic/basic.cpp`(`GetModTerrains`/`RegisterModTerrains`)；`terrain_river`依赖本mod先跑完；路网(`roadnet_*`)读地形分类。

## 参数

`--skip`(flag，不带值；`--skip=false`/`0`/`no`/`off`等于没写)：跳过`DistributeTerrain`，只提供贴图(`SetupTexture`)。配合`terrain_file`用——地图由文件给定，这几个mod只负责让文件里的`terrain_mountain`字符串有材质。解析用统一的`ModArgs`(`Dependence/common/mod.h`)。
