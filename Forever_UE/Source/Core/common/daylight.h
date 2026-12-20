#pragma once

#include "common/utility.h"


// 太阳的日期和昼夜时刻，由游戏日期和纬度算出。天空(UE)、路灯、车灯、室内灯都用这一份，所以日出日落处处一致。见daylight.md。
namespace Daylight {
	// 灯比日落早开、比日出晚关这么久(游戏分钟)。
	inline constexpr float kLampMarginMinutes = 20.f;

	// 某一天(某一刻)太阳的位置参数，弧度。
	struct Sun {
		double longitude = 0.0;   // 黄经，从春分起
		double declination = 0.0; // 赤纬
		float sunrise = 6.f, sunset = 18.f; // 钟点，极昼极夜时没意义
		bool polarDay = false, polarNight = false;

		// hour(0~24)这一刻该不该亮灯：日落前kLampMarginMinutes到日出后kLampMarginMinutes。极昼恒不亮，极夜恒亮。
		bool IsNight(float hour) const;
	};

	float HourOf(const Time& time); // 钟点，带小数
	// latitudeDegrees北正南负。日期不合法按1月1日。
	Sun Compute(const Time& time, double latitudeDegrees);
}
