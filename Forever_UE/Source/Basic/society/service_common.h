#pragma once

#include <cstdint>


// 各service mod共用的每日需求曲线，见service_common.md。
// S形饱和曲线：x = wealth / midpoint，需求 = low + (high − low) × x^k / (1 + x^k)；wealth <= 0 时取 low。
// low是没钱时的需求，high是钱再多也只会接近的上限，midpoint处正好在两者中间，k越大S越陡。
float SaturatingDemand(int64_t wealth, float low, float high, int64_t midpoint, int exponent);

// 需求口径的空窗上限(days天的daily需求)：每天有需求的人至少1份，否则上限不足1份时永远凑不到整数购买门槛。
float EmptyDemandCap(float emptyDays, float dailyDemand);
// 一天扣多少百分点要按有效需求上限(EmptyDemandCap)算：上限没被抬时就是100/emptyDays，
// 被抬到1份时是100*dailyDemand，保证扣一天后需求仍正好增加dailyDemand。
float DecayDemandPercent(float percent, double seconds, float dailyDemand, float emptyDays);
