#include "service_common.h"

#include <cmath>

float SaturatingDemand(int64_t wealth, float low, float high, int64_t midpoint, int exponent) {
	if (wealth <= 0 || midpoint <= 0) return low;
	const double p = std::pow(static_cast<double>(wealth) / static_cast<double>(midpoint), exponent);
	return low + (high - low) * static_cast<float>(p / (1.0 + p));
}
