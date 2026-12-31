#include "service_common.h"

#include <algorithm>
#include <cmath>

float SaturatingDemand(int64_t wealth, float low, float high, int64_t midpoint, int exponent) {
	if (wealth <= 0 || midpoint <= 0) return low;
	const double p = std::pow(static_cast<double>(wealth) / static_cast<double>(midpoint), exponent);
	return low + (high - low) * static_cast<float>(p / (1.0 + p));
}

float EmptyDemandCap(float emptyDays, float dailyDemand) {
	if (dailyDemand <= 0.f) return 0.f;
	const float cap = emptyDays * dailyDemand;
	return cap < 1.f ? 1.f : cap;
}

float DecayDemandPercent(float percent, double seconds, float dailyDemand, float emptyDays) {
	if (dailyDemand <= 0.f) return percent;
	const float cap = EmptyDemandCap(emptyDays, dailyDemand);
	return std::max(0.f, percent - static_cast<float>(seconds / 86400.0 * 100.0 * dailyDemand / cap));
}
