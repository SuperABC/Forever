#pragma once

#include <cstdint>


// 各service mod共用的每日需求曲线，见service_common.md。
// S形饱和曲线：x = wealth / midpoint，需求 = low + (high − low) × x^k / (1 + x^k)；wealth <= 0 时取 low。
// low是没钱时的需求，high是钱再多也只会接近的上限，midpoint处正好在两者中间，k越大S越陡。
float SaturatingDemand(int64_t wealth, float low, float high, int64_t midpoint, int exponent);
