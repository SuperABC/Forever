#include "daylight.h"

#include <algorithm>
#include <cmath>

using namespace std;

namespace {
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kObliquity = 23.44 * kPi / 180.0; // 黄赤交角
	constexpr double kTropicalYearDays = 365.2422;
}

bool Daylight::Sun::IsNight(float hour) const {
	if (polarDay) return false;
	if (polarNight) return true;
	const float margin = kLampMarginMinutes / 60.f;
	return hour < sunrise + margin || hour >= sunset - margin;
}

float Daylight::HourOf(const Time& time) {
	return static_cast<float>(time.GetHour() + time.GetMinute() / 60.0 + time.GetSecond() / 3600.0 + time.GetMillisecond() / 3600000.0);
}

Daylight::Sun Daylight::Compute(const Time& time, double latitudeDegrees) {
	Sun sun;
	const int dayOfYear = time.IsValid() ? Time::DaysBetween(Time(time.GetYear(), 1, 1), time) + 1 : 1;
	// 黄经按春分(约第81天)起算均匀走一年，赤纬=asin(sin黄赤交角·sin黄经)，一年在±23.44度之间变(四季)。
	sun.longitude = 2.0 * kPi * (dayOfYear - 81 + HourOf(time) / 24.0) / kTropicalYearDays;
	sun.declination = asin(sin(kObliquity) * sin(sun.longitude));
	// 日出日落：cos(半昼弧)=-tan纬度·tan赤纬，超出[-1,1]是极昼/极夜。
	const double latitude = min(90.0, max(-90.0, latitudeDegrees)) * kPi / 180.0;
	const double cosHalfDay = -tan(latitude) * tan(sun.declination);
	if (cosHalfDay <= -1.0) sun.polarDay = true;
	else if (cosHalfDay >= 1.0) sun.polarNight = true;
	else {
		const float halfDayHours = static_cast<float>(acos(cosHalfDay) * 12.0 / kPi);
		sun.sunrise = 12.f - halfDayHours;
		sun.sunset = 12.f + halfDayHours;
	}
	return sun;
}
