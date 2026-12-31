# Water（水面的形状：波浪 + 水面场）

水面高度只有一个定义，三处各算各的、结果一致：

```
水面高度(x, y, t) = 基准水位(x, y) + 浪幅系数(x, y) × 浪幅 × Wave(x, y, t)
```

| 部分 | 在哪 | 说明 |
|---|---|---|
| `Wave` | `WaterWave.inc`(函数体)、`WaterWave.h` | 没有单位，最高的浪尖约 1、浪谷约 -0.7、零均值；浪幅默认 100 厘米(`waveAmplitude`) |
| 基准水位、浪幅系数 | `WaterQuery.h/.cpp` 的"水面场" | 定义在地形格的角点上，格内双线性插值，开局由地图算一次 |
| 浪幅(厘米) | `UForeverWaterFrameworkComponent::waveAmplitude` | 每帧写进 `ForeverWater::SetWaveAmplitude` 和 `MPC_Water.WaveAmplitude` |

三处使用者：水面网格的顶点着色器(`MF_WaterSurface`)、水下后处理(`PP_Underwater`)、C++ 的 `ForeverWater::QuerySurface`(游泳、船的浮力、载具水体受力)。

## 波浪(`WaterWave.inc`)

Shadertoy MdXyzX(afl_ext，MIT)的 `getwaves` 移植：12 层浪，每层 `exp(sin(x)-1)`，前一层的导数拖拽后一层的位置(`DRAG_MULT` 0.38)，
每层频率 ×1.18、时间 ×1.07、权重 ×0.8，方向每层转 `1232.399963 mod 2π`。
波浪比例照原版：原版高度范围 1 个单位对应基础波长 2π 个单位，这里高度范围是 2.26×浪幅，所以 `WAVE_SCALE` = 1/(2.26×100cm) = 0.0044248，
第 0 层波长 2π×226cm ≈ 14.2 米(`kBaseWavelengthCm` = 1419.99)。只有浪幅为 100 时和原版比例完全一致。

- 一份源码两处用：C++ 的 `ForeverWater::WaveHeight(x, y, t, iterations)` 直接 `#include` 它当函数体；
  `Tools/Internal/WaterMaterial/build_water_assets.py` 把同一份文本贴进材质的 Custom 节点。**改波型只改 `.inc`，然后重跑脚本、重编 C++。**
- `.inc` 只能用 C++/HLSL 公共子集：标量 float、`sin/cos/exp/sqrt/ceil`、`for/if/break`，注释不要非 ASCII。
- **层数分两档**：决定水面形状的是前 12 层(网格顶点、C++ `QuerySurface`、水下后处理，对应原版 `ITERATIONS_RAYMARCH`)；
  `.inc` 现在最多算 36 层，多出来的第 12~35 层只给水面材质的逐像素法线用(对应原版 `ITERATIONS_NORMAL`=36)，只有几毫米高。C++ 的 `WaveHeight` 把层数夹在 12 以内。
- `iterations` 是小数(0~12，材质逐像素法线可到 36)：最高那层按小数部分渐入。归一化固定按前 12 层的总权重(`FULL_WEIGHT`)，少画几层只是少了细节，剩下的浪不会变高；0 层就是平的。
- `OUTPUT_GAIN` 把结果缩放成"最高浪尖约 1"(2026-12-20 用 40 万个采样点标定：范围约 -0.71~+1.0，九成时间在 -0.38~+0.42，即浪幅 100 时平时起伏约 ±40 厘米；平均周期约 2.4 秒)。
- `WaterWave.h` 的 `kBaseWavelengthCm`/`kOctaveFrequencyStep` 是 `.inc` 里常数的副本(C++ 取不到函数体里的局部常数)，改 `.inc` 要同步。
- `OctavesForSpacing(网格间距)`：这个间距的网格画到第几层浪(一层浪的波长至少跨 3 段网格才画：明暗由材质逐像素法线负责，网格只管轮廓)。水面网格按 LOD 级数减淡浪用它。

实测(2026-12-20，开阔水面直接生成拖网船，浪幅 100)：停着俯仰 0~0.9 度、侧倾 -4.4~3.2 度、离基准水位 -35~41 厘米；
全速(约 15 米/秒)开时俯仰 0.2~1.6 度、侧倾 -5.6~4.9 度。平水面对照开动时俯仰不超过 1.4 度、侧倾 0。

## 水面场(`WaterQuery.h`)

`BuildField(map)` 由水面组件开局调一次(没建时 `QuerySurface` 会现建)，之后不变：

- **角点水位**=相邻有水格里最高的水位，所以河流水面是连续的斜面。四周都没水的角点取最近有水角点的水位(只有远处很粗的网格用到)。
- **浪幅系数**(0~1)=离岸系数×水深系数：离最近的陆地格不到 8 格(`kOpenCells`)、水深不到 3 米(`kDeepMeters`)都会压小，贴着岸的角点是 0，
  浪不会从沙滩里穿出来；河道窄，自然就小。只看地图上的水和地形，不区分是哪种地形 mod。
- `SampleField(mapX, mapY)`：所在格 4 个角的双线性插值。**这个插值的写法(先沿 x 两次、再沿 y 一次)在材质里有一份一样的**(`build_water_assets.py` 的 `surface_block`)。
- `QuerySurface`：格子有水才返回 true；水面=基准水位+浪幅系数×浪幅×`WaveHeight`(全部 12 层)。离相机远的地方水面网格画的层数少，
  和这里差几厘米以内的细浪。`IsBelowTerrain` 把海底隧道里的位置排除出水体。
- 函数都带 `FOREVER_API`(测试模块要调)。实现里的内部名字放在 `ForeverWaterFieldDetail` 命名空间并带前缀，不用 `using namespace`：合并编译时别的文件也看得到。

## 测试

`Source/Test/UE` 的 components 套件：贴着陆地的角点浪幅为 0、水面在相邻有水格的公共边两侧连续、波浪的值有界、0 层是平的。
