# terrain_ocean.h / terrain_ocean.cpp

## 职责

`OceanTerrain`(`terrain_ocean`)：海洋地形：从1-4条随机地图边界向内啃出摆动的海岸线，再从海岸线BFS向内陆传播深度。执行顺序由`GetPriority()`决定：Mountain `0.95` -> Ocean `0.9` -> River `0.5`。

## OceanTerrain

地表材质`SetMaterial`两层按水深选择：湿沙(`wet_sand`)→海底波纹沙(`Rippled_Sand`)，水深10~15米渐变(10米以浅纯湿沙，15米以深纯海底沙，范围写在`SetupTexture()`里；水深编码上限20米，所以范围不能超过它)；水体本身的视觉来自独立的水面mesh/材质。

**为什么海排在山之后**：海岸线雕刻时**已经是`terrain_mountain`的格子跳过**(`isOcean`保持false，对后面的海岸线BFS种子判定等同普通陆地，不需要特判)，让海绕开山体。如果海先跑，山体边缘自己的侧向衰减曲线和紧贴山脚雕出的海岸地势是两套独立算的数字，接缝处会出现台阶状硬悬崖。注意这不是严丝合缝的高度拼接：海岸线BFS种子高度固定0，不读相邻山体边缘高度，剩下的只是山体衰减到近0和海岸0之间很小的自然差值。

`DistributeTerrain`两步：
1. **海岸线**：随机选1-4条地图边(`coastMask`，至少一面)，每条边带随机游走的深度轮廓(`coastDepth`基准+`coastSlope`每行小幅摆动，限制在`size/64`~`size/8`之间回弹)，范围内格子标记为`terrain_ocean`。
2. **深度**：以与陆地相邻的海洋格为海岸线种子(高度0)做BFS向内陆扩散，下降方向沿"离开地图中心"；第0/1圈强制0，从第2圈起才变深，上限`OCEAN_MAX_DEPTH`。写回高度时同循环调`setWater(x,y,true,SEA_LEVEL)`(per-cell水面机制见`terrain_mod.md`"水面")。

常量：`OCEAN_DEPTH_RATE=0.05`、`OCEAN_SLOPE_JITTER=0.01`、`OCEAN_MAX_DEPTH=60`。

## 地图尺寸适配

海岸深度按边长比例(1/16~1/8，摆动回弹在1/64~1/8)；海岸线摆动的每步抖动乘`sqrt(1024/边长)`，弯曲形状在256/512/1024上一致。边长小于`OCEAN_MIN_MAP_SIZE`(256)不生成。参考边长`OCEAN_REFERENCE_SIZE`=1024。

## 依赖关系

- 被谁依赖：`Source/Basic/basic.cpp`(`GetModTerrains`/`RegisterModTerrains`)；路网(`roadnet_*`)读地形分类；`ForeverWaterFrameworkComponent`按"有没有水"铺水面。

## 参数

`--skip`(flag，不带值；`--skip=false`/`0`/`no`/`off`等于没写)：跳过`DistributeTerrain`，只提供贴图(`SetupTexture`)。配合`terrain_file`用——地图由文件给定，这几个mod只负责让文件里的`terrain_ocean`字符串有材质。解析用统一的`ModArgs`(`Dependence/common/mod.h`)。
