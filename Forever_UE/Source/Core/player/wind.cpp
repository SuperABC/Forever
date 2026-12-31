#include "player/wind.h"

#include "common/random.h"
#include "common/utility.h"

#include <algorithm>

using namespace std;

namespace {
	// 游戏分钟。均值半天、标准差3小时(都是天气的一半)，下限1个游戏小时。
	constexpr float kWindIntervalMeanMinutes = 12.f * 60.f;
	constexpr float kWindIntervalStddevMinutes = 3.f * 60.f;
	constexpr float kWindIntervalMinMinutes = 60.f;

	// 风力的分布：天气强度0时均值0.15(微风)、标准差0.04；天气强度1时均值0.5(中等风)、标准差0.2。中间线性过渡。
	constexpr float kWindMeanCalm = 0.15f;
	constexpr float kWindMeanStorm = 0.5f;
	constexpr float kWindStddevCalm = 0.04f;
	constexpr float kWindStddevStorm = 0.2f;
}

Wind::Wind() {
	remainingMs = DrawIntervalMs();
}

long long Wind::DrawIntervalMs() {
	CORE_RANDOM_SCOPE("core.weather");
	float minutes = max(GetRandomNormal(kWindIntervalMeanMinutes, kWindIntervalStddevMinutes), kWindIntervalMinMinutes);
	return static_cast<long long>(minutes * 60.f * 1000.f);
}

float Wind::Draw(float weatherIntensity) {
	CORE_RANDOM_SCOPE("core.weather");
	const float t = clamp(weatherIntensity, 0.f, 1.f);
	const float mean = kWindMeanCalm + (kWindMeanStorm - kWindMeanCalm) * t;
	const float stddev = kWindStddevCalm + (kWindStddevStorm - kWindStddevCalm) * t;
	return clamp(GetRandomNormal(mean, stddev), 0.f, 1.f);
}

void Wind::Tick(long long deltaMs, float weatherIntensity) {
	remainingMs -= deltaMs;
	if (remainingMs > 0) return;
	// 一次Tick最多变一次，同Weather::Tick。
	Refresh(weatherIntensity);
}

void Wind::Refresh(float weatherIntensity) {
	intensity = Draw(weatherIntensity);
	remainingMs = DrawIntervalMs();
}

void Wind::Set(float newIntensity) {
	intensity = clamp(newIntensity, 0.f, 1.f);
	remainingMs = DrawIntervalMs();
}
