#include "player/weather.h"

#include "common/daylight.h"
#include "common/random.h"
#include "common/utility.h"

#include <algorithm>
#include <cmath>

using namespace std;

namespace {
	// 游戏分钟。均值1天、标准差6小时，下限2个游戏小时防止抽到负数或过密。
	// 默认流速下现实1440秒(24分钟)是游戏里一天，睡一觉起来天气常常就变了。
	constexpr float kIntervalMeanMinutes = 24.f * 60.f;
	constexpr float kIntervalStddevMinutes = 6.f * 60.f;
	constexpr float kIntervalMinMinutes = 2.f * 60.f;

	// 自动换天气：八成是cloudy，两成是雨雪(下雪还是下雨见IsSnowSeason)。
	constexpr int kPrecipitationPercent = 20;
	// cloudy的强度=均匀随机数的这个次方：一半时候云量不到0.15(晴)，八成时候不到0.5(没铺满)，剩下两成是阴天。
	constexpr float kCloudyExponent = 2.7f;
	// 雨雪的强度=下限+(1-下限)×均匀随机数的这个次方：小的多、大的少，约六成不到0.5。
	constexpr float kPrecipitationMin = 0.1f;
	constexpr float kPrecipitationExponent = 1.5f;

	// 降雪的气候带：南北回归线以内是热带(永不下雪)，极圈以内是寒带(永远下雪)，中间是温带。
	constexpr double kTropicLatitude = 23.44;
	constexpr double kPolarCircleLatitude = 66.56;
	// 温带：正午太阳高度低于这个角度时，降水按雪算；纬度越高，低于它的时段越长，下雪季节越长。
	// 这个阈值让默认北纬30度仍大约在冬季12~2月下雪，而回归线上正午最低也有43.12度、不会下雪。
	constexpr double kSnowNoonAltitudeDegrees = 43.0;
	constexpr double kRadToDeg = 57.2957795130823208768;

	bool IsSnowSeason(const Time& time, double latitudeDegrees) {
		const double latitude = clamp(latitudeDegrees, -90.0, 90.0);
		const double absLatitude = fabs(latitude);
		if (absLatitude < kTropicLatitude) return false; // 热带：永不下雪
		if (absLatitude >= kPolarCircleLatitude) return true; // 寒带：永远下雪
		// 太阳赤纬随季节变；正午高度=90-|纬度-赤纬|(纬度、赤纬南负)。
		// 不用月份边界的二值冬季，连续太阳高度随纬度改变下雪季节长短，南北半球自然对称。
		const double declination = Daylight::Compute(time, latitudeDegrees).declination;
		const double noonAltitude = 90.0 - fabs(latitude - declination * kRadToDeg);
		return noonAltitude < kSnowNoonAltitudeDegrees;
	}
}

Weather::Weather() {
	remainingMs = DrawIntervalMs();
}

const char* Weather::ToName(Type type) {
	switch (type) {
	case Type::Cloudy: return "cloudy";
	case Type::Rain: return "rain";
	case Type::Snow: return "snow";
	}
	return "cloudy";
}

bool Weather::FromName(const string& name, Type& out) {
	static const Type all[] = { Type::Cloudy, Type::Rain, Type::Snow };
	for (Type type : all) {
		if (name == ToName(type)) {
			out = type;
			return true;
		}
	}
	return false;
}

float Weather::GetCloudiness() const {
	return type == Type::Cloudy ? intensity : 0.5f + 0.5f * intensity;
}

long long Weather::DrawIntervalMs() {
	CORE_RANDOM_SCOPE("core.weather");
	float minutes = max(GetRandomNormal(kIntervalMeanMinutes, kIntervalStddevMinutes), kIntervalMinMinutes);
	return static_cast<long long>(minutes * 60.f * 1000.f);
}

void Weather::PickRandom(const Time& time, double latitudeDegrees, Type& outType, float& outIntensity) {
	CORE_RANDOM_SCOPE("core.weather");
	const bool precipitation = GetRandom(100) < kPrecipitationPercent;
	// 0~1的均匀随机数，取到千分之一。
	const float uniform = static_cast<float>(GetRandom(1001)) / 1000.f;
	if (precipitation) {
		outType = IsSnowSeason(time, latitudeDegrees) ? Type::Snow : Type::Rain;
		outIntensity = kPrecipitationMin + (1.f - kPrecipitationMin) * pow(uniform, kPrecipitationExponent);
	}
	else {
		outType = Type::Cloudy;
		outIntensity = pow(uniform, kCloudyExponent);
	}
}

void Weather::Apply(Type newType, float newIntensity) {
	newIntensity = clamp(newIntensity, 0.f, 1.f);
	if (newType == type && fabs(newIntensity - intensity) < 1.0e-4f) return;
	type = newType;
	intensity = newIntensity;
	changed = true;
	revision++;
}

void Weather::Tick(long long deltaMs, const Time& currentTime, double latitudeDegrees) {
	remainingMs -= deltaMs;
	if (remainingMs > 0) return;

	// 一次Tick最多换一次：即使时间跳得很大，也只是换到下一个天气并重抽间隔。
	Type nextType = type;
	float nextIntensity = intensity;
	PickRandom(currentTime, latitudeDegrees, nextType, nextIntensity);
	Apply(nextType, nextIntensity);
	remainingMs = DrawIntervalMs();
}

bool Weather::Set(const string& name, float newIntensity) {
	Type next;
	if (!FromName(name, next)) {
		debugf(DebugLevel::Warning, "unknown weather \"%s\" in change_weather (expected cloudy, rain or snow), ignored.\n", name.c_str());
		return false;
	}
	Apply(next, newIntensity);
	remainingMs = DrawIntervalMs();
	return true;
}

bool Weather::ConsumeChanged() {
	bool result = changed;
	changed = false;
	return result;
}
