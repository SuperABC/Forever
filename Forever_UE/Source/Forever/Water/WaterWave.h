#pragma once

#include <cmath>

// 水面波浪：只有垂直位移，是世界xy(厘米)和时间t(秒)的显函数，结果没有单位(最高的浪尖约为1，零均值)，乘浪幅(厘米)才是高度。
// 表达式只有一份：WaterWave.inc(函数体)，这里直接#include进来，材质里的Custom节点由Tools/Internal/WaterMaterial脚本
// 把同一份文本贴进去，所以C++(浮力/相机)和shader(水面顶点偏移/水下后处理)各自实时算出来的结果一致。详见WaterWave.md。
namespace ForeverWater {
	// 决定水面形状的浪一共多少层(octave)，对应原版的ITERATIONS_RAYMARCH。浮力/相机判断一律用这个层数，水面网格最多也画到这一层。
	// 水面材质的逐像素法线会要到36层(原版的ITERATIONS_NORMAL)，多出来的层只有几毫米高，只影响明暗，不算进水面形状。
	constexpr float kFullIterations = 12.f;
	// 第0层浪的波长(厘米)=2π/WAVE_SCALE，以后每层除以kOctaveFrequencyStep。和WaterWave.inc里的常数保持一致。
	constexpr float kBaseWavelengthCm = 1419.99f;
	constexpr float kOctaveFrequencyStep = 1.18f;

	inline float WaveHeight(float x, float y, float t, float iterations = kFullIterations) {
		if (iterations > kFullIterations) iterations = kFullIterations;
#include "Water/WaterWave.inc"
	}

	// 网格间距为spacingCm的水面网格画到第几层浪(小数)：一层浪的波长至少跨kMinSegmentsPerWave段网格才画。
	// 间距越大层数越少，到0就是没有几何浪(只剩平的基准水位)。水面网格按LOD级数减淡浪就靠它，见ForeverWaterFrameworkComponent.md。
	inline float OctavesForSpacing(float spacingCm) {
		constexpr float kMinSegmentsPerWave = 3.f; // 明暗由逐像素法线负责，网格只管轮廓，3段够了
		const float ratio = kBaseWavelengthCm / (kMinSegmentsPerWave * spacingCm);
		if (ratio <= 0.f) return 0.f;
		const float n = std::log(ratio) / std::log(kOctaveFrequencyStep) + 1.f;
		return n < 0.f ? 0.f : (n > kFullIterations ? kFullIterations : n);
	}
}
